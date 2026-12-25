#include <random>
#include <charconv>
#include "world-picker.hpp"
#include "scale-version.hpp"
#include "menu-hit-test.hpp"
#include "atmosphere.hpp"
#include "god-identity.hpp"
#include "lantern-art.hpp"
#include "platform.hpp"
#include "world.hpp"
#include <charconv>
#include <cstdlib>
#include <chrono>
#include <ctime>
#include <cstring>

#include <fstream>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#undef near
#undef far
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif
#include <cerrno>
#include <utility>
#include <memory>

namespace fs=std::filesystem;
namespace {
constexpr int MaxSlots=999;
constexpr std::size_t MaxName=24,MaxSeedInput=32,VisibleRows=5;
enum PickerKey { Home=74,ForwardDelete=76,End=77 };
struct SeedInputIssue:std::runtime_error{using std::runtime_error::runtime_error;};
struct NameInputIssue:std::runtime_error{using std::runtime_error::runtime_error;};
bool printableAscii(std::string_view text){
    return std::all_of(text.begin(),text.end(),[](unsigned char c){return c>=32&&c<=126;});
}

std::string cleanName(std::string_view input){
    std::string result;
    for(char c:input){
        if(result.size()>=MaxName)break;
        if(c>=32 && c<=126)result+=c;
    }
    return result;
}
std::string trimName(std::string name){
    const auto first=name.find_first_not_of(' ');
    if(first==std::string::npos)return {};
    return name.substr(first,name.find_last_not_of(' ')-first+1);
}
int indexOf(std::string_view name){
    int index=0;
    const auto result=std::from_chars(name.data(),name.data()+name.size(),index);
    if(result.ec!=std::errc{} || result.ptr!=name.data()+name.size() ||
        index<=0 || index>MaxSlots || std::to_string(index)!=name)return 0;
    return index;
}
std::string readName(const fs::path& path,int index){
    std::ifstream input(path);
    std::array<char,MaxName+1> line{};
    input.getline(line.data(),line.size());
    auto name=trimName(cleanName(line.data()));
    return name.empty()?"World "+std::to_string(index):name;
}
std::optional<WorldFileStamp> fileStamp(const fs::path& file){
    std::error_code problem;
    if(!fs::is_regular_file(fs::symlink_status(file,problem)))return {};
    const auto size=fs::file_size(file,problem);
    if(problem)return {};
    const auto time=fs::last_write_time(file,problem);
    if(problem)return {};
    return WorldFileStamp{size,time};
}
std::unique_ptr<SaveLock> lockLibrary(const fs::path& original){
    try{return std::make_unique<SaveLock>(original.parent_path()/".world-catalog");}
    catch(const std::runtime_error&){
        throw std::runtime_error("Could not reserve the world list. Close other pickers or check storage.");
    }
}
std::string playedDate(const fs::path& save){
    std::error_code problem;
    const auto when=fs::last_write_time(save,problem);
    if(problem)return {};
#ifdef _WIN32
    const auto timestamp=std::chrono::system_clock::to_time_t(std::chrono::clock_cast<std::chrono::system_clock>(when));
#else
    const auto timestamp=std::chrono::system_clock::to_time_t(std::chrono::file_clock::to_sys(when));
#endif
    std::tm local{};
#ifdef _WIN32
    if(::localtime_s(&local,&timestamp)!=0)return {};
#else
    if(!::localtime_r(&timestamp,&local))return {};
#endif
    std::array<char,32> text{};
    if(!std::strftime(text.data(),text.size(),"%b %d, %Y",&local))return {};
    return text.data();
}
bool explicitSeedValid(const fs::path& path){
    std::error_code issue;
    const auto status=fs::symlink_status(path,issue);
    if(issue==std::errc::no_such_file_or_directory||status.type()==fs::file_type::not_found)
        return true; // Older name-only registrations used the default.
    if(issue||!fs::is_regular_file(status))return false;
    std::ifstream in(path,std::ios::binary);
    std::array<char,64> bytes{};
    in.read(bytes.data(),bytes.size());
    if(in.bad()||!in.eof())return false;
    std::string_view token(bytes.data(),std::size_t(in.gcount()));
    constexpr std::string_view whitespace=" \t\r\n";
    const auto begin=token.find_first_not_of(whitespace);
    if(begin==std::string_view::npos)return false;
    token=token.substr(begin,token.find_last_not_of(whitespace)-begin+1);
    std::uint64_t seed{};
    const auto end=token.data()+token.size();
    const auto parsed=std::from_chars(token.data(),end,seed);
    return parsed.ec==std::errc{}&&parsed.ptr==end;
}
WorldEntry inspectEntry(const fs::path& save,const fs::path& meta,std::string name,bool saved){
    const auto seed=save.parent_path()/"seed.txt";
    auto pending=save;pending+=".tmp";
    auto backup=save;backup+=".pre-0.6.0";
    WorldEntry entry{save,std::move(name),saved,saved?playedDate(save):std::string{},
                     fileStamp(save),meta.empty()?std::nullopt:fileStamp(meta),
                     fileStamp(seed),fileStamp(pending),fileStamp(backup),
                     meta.empty()?std::nullopt:fileStamp(save.parent_path()/"name.part")};
    if(!entry.saved||entry.emptySave()){
        // Never turn the sole copy of retained progress into a new campaign.
        if(entry.pendingStamp&&entry.pendingStamp->size!=0)entry.launchIssue=WorldLaunchIssue::Pending;
        else if(entry.backupStamp&&entry.backupStamp->size!=0)entry.launchIssue=WorldLaunchIssue::Backup;
        else if(entry.emptySave())entry.launchIssue=WorldLaunchIssue::Empty;
        // Published name.txt is the commit point for a new numbered world.
        // An interrupted registration must be visible, not waste a slot or
        // silently start a campaign with uncommitted metadata.
        else if(!meta.empty()&&!entry.nameStamp&&(entry.registrationStamp||entry.seedStamp))
            entry.launchIssue=WorldLaunchIssue::Registration;
        else if(!explicitSeedValid(seed))entry.launchIssue=WorldLaunchIssue::Seed;
    }
    return entry;
}
std::string_view launchNotice(WorldLaunchIssue issue){
    switch(issue){
        case WorldLaunchIssue::Empty:return "This save is empty. The file has been left intact.";
        case WorldLaunchIssue::Pending:return "An unfinished save is retained. No new campaign was started.";
        case WorldLaunchIssue::Backup:return "The main save is missing or empty. Its backup was left intact.";
        case WorldLaunchIssue::Seed:return "The saved seed is unreadable or invalid. No world was started.";
        case WorldLaunchIssue::Registration:return "World creation was interrupted. Its files were kept. Clear the slot only if you no longer need it.";
        case WorldLaunchIssue::None:return {};
    }
    return {};
}
std::string_view launchBadge(WorldLaunchIssue issue){
    switch(issue){
        case WorldLaunchIssue::Empty:return "EMPTY SAVE FILE";
        case WorldLaunchIssue::Pending:return "UNFINISHED SAVE RETAINED";
        case WorldLaunchIssue::Backup:return "OLDER BACKUP RETAINED";
        case WorldLaunchIssue::Seed:return "UNREADABLE SEED";
        case WorldLaunchIssue::Registration:return "INTERRUPTED CREATION";
        case WorldLaunchIssue::None:return {};
    }
    return {};
}
struct Layout {
    float s,x,y,w,h,buttonY,rowY,rowH,baseX,baseY;
    explicit Layout(int width,int height){
        // All hitboxes and pixels share one aspect-preserving logical canvas.
        s=std::max(.35f,std::min(width/1280.f,height/720.f));
        baseX=(width-1280*s)*.5f;
        baseY=(height-720*s)*.5f;
        x=baseX+48*s;y=baseY+100*s;
        w=474*s;h=545*s;
        rowY=y+105*s;rowH=58*s;
        buttonY=y+412*s;
    }
};
struct Area {
    float x,y,w,h;
    bool contains(float px,float py) const {return px>=x && py>=y && px<x+w && py<y+h;}
};

std::size_t firstRow(std::size_t cursor,std::size_t total){
    return cursor<VisibleRows || total<=VisibleRows?0:std::min(cursor-VisibleRows+1,total-VisibleRows);
}
constexpr Color gold{0.91f,0.75f,0.50f},pale{0.93f,0.92f,0.83f},
    subtle{0.47f,0.48f,0.48f},rule{0.22f,0.27f,0.29f},
    lightRule{0.41f,0.35f,0.29f},rust{0.79f,0.27f,0.23f};
void frame(Renderer& r,const Area& box,float s){
    const auto [x,y,w,h]=box;
    r.rect(x,y,w,h,{.020f,.027f,.032f,.94f});
    r.rect(x,y,3*s,h,{.51f,.19f,.16f,.95f});
    r.line(x,y,w,1.2f*s,rule);
    r.line(x,y+h-1.2f*s,w,1.2f*s,rule);
    r.line(x+w-1.2f*s,y,1.2f*s,h,rule);
    r.line(x+15*s,y+15*s,23*s,1.1f*s,gold);
    r.line(x+15*s,y+15*s,1.1f*s,23*s,gold);
    r.line(x+w-38*s,y+h-15*s,23*s,1.1f*s,lightRule);
}
void button(Renderer& r,Area a,float s,std::string_view title,bool primary){
    const Color dark{.063f,.083f,.091f,.96f},active{.23f,.16f,.31f,.98f};
    const float lift=primary?-3*s:0.f;
    r.rect(a.x+3*s,a.y+5*s,a.w,a.h,{.012f,.012f,.028f,.69f});
    r.rect(a.x,a.y+lift,a.w,a.h,primary?active:dark);
    r.rect(a.x,a.y+lift,4*s,a.h,primary?gold:rule);
    r.line(a.x+3*s,a.y+lift,a.w-6*s,2*s,primary?gold:lightRule);
    r.line(a.x+3*s,a.y+a.h-2*s+lift,a.w-6*s,1.5f*s,primary?rust:rule);
    r.rect(a.x+a.w-18*s,a.y+lift+14*s,7*s,7*s,primary?gold:rule);
    const float font=.81f*s;
    r.text(a.x+(a.w-r.textWidth(title,font))*.5f,a.y+8*s+lift,
           title,primary?pale:gold,font);
}
double pickerGroundHeight(double x,double z){
    const double ridge=.12+.065*std::sin(x*1.16-z*.28)+.07*std::cos(z*.80+x*.33);
    const double bowl=std::max(0.,1.-std::hypot(x*.45,z*.48)/3.45);
    const double path=.055*std::exp(-x*x*.7)*std::exp(-(z+.4)*(z+.4)*.18);
    return ridge+.17*bowl-path;
}
struct MenuHaunt {
    Vec location{};
    double heading{},gait{},pitch{},alert{};
    bool still{};
};
// This is a scene-director spline, not the full expedition AI or a game world.
// Every position stays inside the fixed 9x7-meter stage.
MenuHaunt pickerHaunt(double time,double attention){
    const double t=std::fmod(time,44.0);
    constexpr std::array<std::array<double,2>,4> stops{{
        {{1.57,1.08}},{{-1.40,.64}},{{-.35,-1.23}},{{1.54,-.70}}
    }};
    const auto stage=[&](int a,int b,double begin,double finish){
        const double r=std::clamp((t-begin)/(finish-begin),0.,1.);
        const double smooth=r*r*(3.-2.*r);
        return Vec{std::lerp(stops[a][0],stops[b][0],smooth),0.,
                   std::lerp(stops[a][1],stops[b][1],smooth)};
    };
    MenuHaunt h;
    Vec position{},tangent{};
    if(t<10){position=stage(0,1,0,10);tangent=Vec{stops[1][0]-stops[0][0],0,stops[1][1]-stops[0][1]};}
    else if(t<14){position=stage(0,1,0,10);h.still=true;}
    else if(t<22){position=stage(1,2,14,22);tangent=Vec{stops[2][0]-stops[1][0],0,stops[2][1]-stops[1][1]};}
    else if(t<26){position=stage(1,2,14,22);h.still=true;}
    else if(t<35){position=stage(2,3,26,35);tangent=Vec{stops[3][0]-stops[2][0],0,stops[3][1]-stops[2][1]};}
    else if(t<41){position=stage(3,0,35,41);tangent=Vec{stops[0][0]-stops[3][0],0,stops[0][1]-stops[3][1]};}
    else {position=stage(3,0,35,41);h.still=true;}
    position.y=pickerGroundHeight(position.x,position.z);
    // Face the actual walking tangent. The previous authored yaw table made
    // the creature slide sideways along the ground during some patrol beats.
    // Listening beats face along the trail, never directly into the camera.
    const auto yaw=[&](int a,int b){return std::atan2(stops[b][0]-stops[a][0],stops[b][1]-stops[a][1]);};
    const auto turn=[&](double from,double to,double fraction){
        const double t=std::clamp(fraction,0.,1.);
        return from+std::remainder(to-from,2*Pi)*t*t*(3.-2.*t);
    };
    double direction=h.still?0.:std::atan2(tangent.x,tangent.z);
    // Each listening beat turns inward and back to the next path before
    // locomotion resumes. No 90-degree yaw snap at the segment boundaries.
    if(t>=10 && t<14)direction=t<12?turn(yaw(0,1),yaw(0,1)+.30,(t-10.)/2.):
        turn(yaw(0,1)+.30,yaw(1,2),(t-12.)/2.);
    if(t>=22 && t<26)direction=t<24?turn(yaw(1,2),yaw(1,2)-.29,(t-22.)/2.):
        turn(yaw(1,2)-.29,yaw(2,3),(t-24.)/2.);
    if(t>=34.0 && t<36.0)direction=turn(yaw(2,3),yaw(3,0),(t-34.)/2.);
    if(t>=41)direction=turn(yaw(3,0),yaw(0,1),(t-41.)/3.);
    h.location=position;
    // Exactly one two-second stare opportunity every six minutes (0.56% of
    // menu time). Clicking a world cannot force eye contact with the player.
    const double rare=std::fmod(std::max(0.,time),360.0);
    const auto ease=[](double t){t=std::clamp(t,0.,1.);return t*t*(3.-2.*t);};
    h.alert=ease((rare-301.5)/.50)*ease((304.0-rare)/.50);
    (void)attention; // clicks are activity, not a command for eye contact
    h.heading=std::remainder(direction,2*Pi);
    h.gait=h.still?0.:.05*std::sin(time*5.25);
    h.pitch=.025*std::sin(time*.77)-h.alert*.030;
    return h;
}
contact::Queries pickerGroundQueries(){
    contact::Queries queries;
    queries.cast=[](Vec from,Vec direction,double reach)->std::optional<contact::Surface>{
        if(direction.y>=-.001 || reach<=0)return {};
        // Only downward contacts exist in this miniature. No world physics.
        const double distance=(pickerGroundHeight(from.x,from.z)-from.y)/direction.y;
        if(distance<0 || distance>reach)return {};
        Vec hit=from+direction*distance;
        hit.y=pickerGroundHeight(hit.x,hit.z);
        return contact::Surface{hit,{0,1,0},{}};
    };
    queries.follow=[](contact::Surface& point){
        point.point.y=pickerGroundHeight(point.point.x,point.point.z);
        return true;
    };
    return queries;
}
// The gameplay contact solver may jump to a different legal contact when the
// creature turns. Blend in WORLD space (not body local space), then re-solve
// the knees and elbows so their bone lengths remain anatomically valid. This
// is menu-only presentation filtering: expedition collision/AI is unchanged.
contact::Pose smoothMenuPose(const contact::Pose& previous,const contact::Frame& before,
                            const contact::Pose& requested,const contact::Frame& after,
                            const contact::Anatomy& anatomy,double dt){
    const double k=1.-std::exp(-13.5*std::clamp(dt,0.,.10));
    const auto point=[&](Vec a,Vec b){
        return after.local(before.point(a)*(1-k)+after.point(b)*k);
    };
    contact::Pose out=requested;
    out.pelvis=point(previous.pelvis,requested.pelvis);
    out.chest=point(previous.chest,requested.chest);
    out.neck=point(previous.neck,requested.neck);
    for(int group=0;group<2;++group){
        for(int i=0;i<2;++i){
            const auto& old=group?previous.arms[i]:previous.legs[i];
            const auto& fresh=group?requested.arms[i]:requested.legs[i];
            auto& c=group?out.arms[i]:out.legs[i];
            const Vec root=point(old.root,fresh.root);
            const Vec tip=point(old.tip,fresh.tip);
            const Vec knee=point(old.joint,fresh.joint);
            const auto solved=contact::solveChain(root,tip,knee-root,group?anatomy.arm:anatomy.leg);
            c.root=root;c.joint=solved.joint;c.tip=solved.tip;
            c.pad=fresh.pad;c.grip=old.grip*(1-k)+fresh.grip*k;
        }
    }
    return out;
}
Vec pickerTurn(Vec v,double heading){
    const double c=std::cos(heading),s=std::sin(heading);
    return {v.x*c+v.z*s,v.y,-v.x*s+v.z*c};
}
Vec pickerLook(Vec v,double heading,double pitch){
    const double c=std::cos(pitch),s=std::sin(pitch);
    return pickerTurn({v.x,v.y*c-v.z*s,v.y*s+v.z*c},heading);
}
}
std::vector<WorldEntry> WorldLibrary::list() const {
    std::vector<WorldEntry> result;
    if(original.empty())return result;
    std::error_code problem;
    const bool originalSaved=fs::is_regular_file(fs::symlink_status(original,problem));
    auto originalEntry=inspectEntry(original,{},"Original World",originalSaved);
    if(originalSaved||originalEntry.launchIssue==WorldLaunchIssue::Pending||
       originalEntry.launchIssue==WorldLaunchIssue::Backup)
        result.push_back(std::move(originalEntry));
    const auto folder=original.parent_path()/"worlds";
    std::vector<std::pair<int,WorldEntry>> found;
    problem.clear();
    if(!fs::is_directory(fs::symlink_status(folder,problem)))return result;
    for(fs::directory_iterator it(folder,fs::directory_options::skip_permission_denied,problem),end;it!=end;it.increment(problem)){
        if(problem)break;
        const auto& item=*it;
        const int index=indexOf(item.path().filename().string());
        std::error_code access;
        if(!index || !fs::is_directory(item.symlink_status(access)))continue;
        const auto save=item.path()/"world.save";
        const auto meta=item.path()/"name.txt";
        const bool saved=fs::is_regular_file(fs::symlink_status(save,access));
        const bool named=fs::is_regular_file(fs::symlink_status(meta,access));
        auto entry=inspectEntry(save,meta,named?readName(meta,index):"World "+std::to_string(index),saved);
        if(!saved&&!named&&entry.launchIssue!=WorldLaunchIssue::Pending&&
           entry.launchIssue!=WorldLaunchIssue::Backup&&entry.launchIssue!=WorldLaunchIssue::Registration)continue;
        if(entry.launchIssue==WorldLaunchIssue::Registration&&entry.registrationStamp)
            entry.name=readName(item.path()/"name.part",index);
        found.push_back({index,std::move(entry)});
    }
    std::sort(found.begin(),found.end(),[](const auto& a,const auto& b){return a.first<b.first;});
    for(auto& row:found)result.push_back(std::move(row.second));
    return result;
}

WorldEntry WorldLibrary::create(std::string_view proposed,std::string_view seedText) const{
    if(original.empty())throw std::runtime_error("No writable save directory is configured.");
    std::uint64_t seedValue;
    if(seedText.empty()){
        std::random_device random;
        seedValue=(std::uint64_t(random())<<32)^random();
    }else{
        const auto parsed=std::from_chars(seedText.data(),seedText.data()+seedText.size(),seedValue);
        if(parsed.ec!=std::errc{} || parsed.ptr!=seedText.data()+seedText.size())
            throw SeedInputIssue("Enter a seed from 0 to 18446744073709551615.");
    }
    if(proposed.size()>MaxName||!printableAscii(proposed))
        throw NameInputIssue("Use at most 24 letters, numbers, spaces or punctuation from the basic alphabet.");
    // Slot locks only reserve individual directories. Hold the catalogue
    // lock across the duplicate-name check and final metadata publication.
    const auto catalog=lockLibrary(original);
    const auto entries=list();
    auto name=trimName(std::string(proposed));
    if(name.empty()){
        int n=int(entries.size())+1;
        do{name="World "+std::to_string(n++);}
        while(std::any_of(entries.begin(),entries.end(),[&](const auto& e){return e.name==name;}));
    }
    if(std::any_of(entries.begin(),entries.end(),[&](const auto& row){return row.name==name;}))
        throw NameInputIssue("A world already uses that name.");
    const auto folder=original.parent_path()/"worlds";
    fs::create_directories(folder);
    if(!fs::is_directory(fs::symlink_status(folder)))throw std::runtime_error("Invalid worlds directory.");
    for(int index=1;index<=MaxSlots;index++){
        const auto destination=folder/std::to_string(index);
        std::error_code error;
        if(!fs::create_directory(destination,error)){
            if(error && error!=std::errc::file_exists)throw fs::filesystem_error("Create world",destination,error);
            if(!fs::is_directory(fs::symlink_status(destination)))continue;
            // Cleared slots retain their lock file so they can be reused safely.
            bool vacant=true;
            for(const auto& entry:fs::directory_iterator(destination))
                if(entry.path().filename()!="world.save.lock"){vacant=false;break;}
            if(!vacant)continue;
        }
        std::unique_ptr<SaveLock> guard;
        try{guard=std::make_unique<SaveLock>(destination/"world.save");}
        catch(const std::runtime_error&){continue;}
        // Recheck under the lock in case another picker created a world.
        bool vacant=true;
        for(const auto& entry:fs::directory_iterator(destination))
            if(entry.path().filename()!="world.save.lock"){vacant=false;break;}
        if(!vacant)continue;
        const auto pending=destination/"name.part";
        const auto meta=destination/"name.txt";
        try{
            std::ofstream out(pending);
            out.exceptions(std::ios::badbit|std::ios::failbit);
            out<<name<<'\n';
            out.close();
            std::ofstream seedFile(destination/"seed.txt");
            seedFile.exceptions(std::ios::badbit|std::ios::failbit);
            seedFile<<seedValue<<'\n';
            seedFile.close();
            fs::rename(pending,meta);
        }catch(...){
            fs::remove(destination/"seed.txt",error);
            fs::remove(pending,error);
            // Keep the lock inode for future slot reuse.
            throw;
        }
        return inspectEntry(destination/"world.save",meta,name,false);
    }
    throw std::runtime_error("The world library is full.");
}

void WorldLibrary::erase(const std::vector<fs::path>& saves) const{
    const auto entries=list();
    std::vector<WorldEntry> expected;
    for(const auto& save:saves){
        const auto match=std::find_if(entries.begin(),entries.end(),[&](const auto& e){return e.save==save;});
        if(match==entries.end())throw std::runtime_error("World list changed. Review it and confirm again.");
        if(std::none_of(expected.begin(),expected.end(),[&](const auto& e){return e.save==save;}))
            expected.push_back(*match);
    }
    eraseListed(expected,false);
}

void WorldLibrary::eraseListed(const std::vector<WorldEntry>& expected,bool all) const{
    if(expected.empty())return;
    if(original.empty())throw std::runtime_error("No writable save directory is configured.");
    const auto catalog=lockLibrary(original);
    const auto matches=[&]{
        const auto current=list();
        return (!all||current.size()==expected.size())&&
            std::all_of(expected.begin(),expected.end(),[&](const auto& old){
                return std::any_of(current.begin(),current.end(),[&](const auto& now){return now.sameRevision(old);});
            });
    };
    if(!matches())throw std::runtime_error("World list changed. Review it and confirm again.");
    // Acquire all selected slots before touching any data. Revalidate after
    // locking because the game may have saved just before releasing a slot.
    std::vector<fs::path> selected;
    std::vector<std::unique_ptr<SaveLock>> locks;
    for(const auto& entry:expected){
        const auto& save=entry.save;
        if(std::find(selected.begin(),selected.end(),save)!=selected.end())continue;
        if(!fs::is_directory(fs::symlink_status(save.parent_path())))
            throw std::runtime_error("World directory is not available.");
        locks.push_back(std::make_unique<SaveLock>(save));
        selected.push_back(save);
    }
    if(!matches())throw std::runtime_error("World list changed. Review it and confirm again.");
    for(const auto& save:selected){
        std::vector<fs::path> files{save,fs::path(save.string()+".tmp"),fs::path(save.string()+".pre-0.6.0")};
        // Original-world metadata may only be the seed. Never remove settings,
        // other campaigns, arbitrary files, or an entire directory recursively.
        files.push_back(save.parent_path()/"seed.txt");
        if(save!=original){files.push_back(save.parent_path()/"name.txt");files.push_back(save.parent_path()/"name.part");}
        for(const auto& path:files){
            std::error_code statusError;
            const auto status=fs::symlink_status(path,statusError);
            if(statusError==std::errc::no_such_file_or_directory)continue;
            if(statusError)throw fs::filesystem_error("Inspect world file",path,statusError);
            if(!fs::exists(status))continue;
            if(!fs::is_regular_file(status))throw std::runtime_error("Unsafe world file; nothing followed.");
        }
    }
    for(const auto& save:selected){
        std::vector<fs::path> files{save,fs::path(save.string()+".tmp"),fs::path(save.string()+".pre-0.6.0"),save.parent_path()/"seed.txt"};
        if(save!=original){files.push_back(save.parent_path()/"name.txt");files.push_back(save.parent_path()/"name.part");}
        for(const auto& path:files)fs::remove(path);
    }
}

SaveLock::SaveLock(const fs::path& save){
    if(save.empty())return;
    if(!save.parent_path().empty())fs::create_directories(save.parent_path());
    auto path=save;
    path+=".lock";
#ifdef _WIN32
    const auto handle=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(handle==INVALID_HANDLE_VALUE){
        if(GetLastError()==ERROR_SHARING_VIOLATION)
            throw std::runtime_error("This world is open in another !Scale window.");
        throw std::runtime_error("Could not open the world lock file.");
    }
    lockHandle=handle;
#else
    descriptor=::open(path.c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600);
    if(descriptor<0)throw std::runtime_error(std::string("Could not lock the save: ")+std::strerror(errno));
    if(::flock(descriptor,LOCK_EX|LOCK_NB)<0){
        const int failure=errno;
        ::close(descriptor);
        descriptor=-1;
        if(failure==EWOULDBLOCK)throw std::runtime_error("This world is open in another !Scale window.");
        throw std::runtime_error(std::string("Could not lock the save: ")+std::strerror(failure));
    }
#endif
}
SaveLock::~SaveLock(){
#ifdef _WIN32
    if(lockHandle)CloseHandle(lockHandle);
#else
    if(descriptor>=0)::close(descriptor);
#endif
}

WorldPicker::WorldPicker(Renderer& draw,const fs::path& original,const fs::path& recent)
    :renderer(draw),library(original),entries(library.list()){
    for(std::size_t i=0;i<entries.size();i++)if(entries[i].save==recent)cursor=i;
    Geometry land,lamps,skull,jaw;
    const auto ground=[](double x,double z){return pickerGroundHeight(x,z);};
    // Fixed-size diorama: all geometry is generated once when the menu opens.
    // No chunks, gameplay structures, enemies or saved-world data are loaded.
    for(int z=-10;z<=10;z++)for(int x=-12;x<=12;x++){
        const double px=x*.36,pz=z*.36;
        const double radius=std::hypot(px*.84,pz*1.04);
        if(radius>3.58+.12*std::sin(x*.63+z*.87))continue;
        const double y=ground(px,pz);
        const Vec cell{px,y,pz};
        const double thick=.32+.55*std::max(0.,1.-radius/3.8);
        land.box(cell+Vec{-.18,-thick,-.18},cell+Vec{.18,-.048,.18},Stone,{.25f,.28f,.29f});
        const double worn=std::exp(-px*px*1.8)*std::exp(-(pz+.21)*(pz+.21)*.22);
        const bool ash=(x*37+z*19)%7<2;
        land.box(cell+Vec{-.18,-.05,-.18},cell+Vec{.18,-.008,.18},
            worn>.35?CampTile:Stone,
            worn>.35?Color{.31f,.28f,.25f}:ash?Color{.21f,.23f,.22f}:Color{.22f,.24f,.24f});
        if(radius>1.5 && (x*17+z*13)%23==0){
            land.stone(cell+Vec{0,.045,0},.10+.045*std::abs(std::sin(x*3.1-z)),
                       Stone,{.42f,.39f,.33f},4,6);
        }
    }
    // A collapsed outpost: two towers, an arch, a broken retaining wall.
    for(double x:{-2.35,-.77}){
        const double y=ground(x,-1.86);
        land.box({x-.18,y-.1,-2.06},{x+.18,y+1.75,-1.68},Stone,{.42f,.43f,.41f});
        land.box({x-.29,y+1.42,-2.13},{x+.29,y+1.73,-1.62},Stone,{.47f,.46f,.43f});
    }
    land.box({-2.42,1.63,-2.06},{-.70,1.92,-1.60},RoofingTexture,{.31f,.34f,.32f});
    for(int i=0;i<5;i++){
        const double x=-2.8+i*.65,z=-2.25+std::sin(double(i)*2.2)*.16;
        const double y=ground(x,z);
        land.box({x-.29,y-.02,z-.11},{x+.13,y+.24+.14*(i%3),z+.17},Stone,{.33f,.35f,.34f});
    }
    // Burned forest outlines and tangled branches frame the animal.
    for(int i=0;i<23;i++){
        const double a=2.*Pi*(i+.23)/23.;
        const double radius=2.85+.22*std::sin(i*5.31);
        const double x=radius*std::cos(a)*1.18,z=radius*std::sin(a)*.98;
        if(z>.10 && std::abs(x)<2.30)continue;
        if(x>2.0 && z>0.3)continue;
        const double y=ground(x,z);
        const Vec root{x,y,z};
        const double height=1.35+.52*(.5+.5*std::sin(i*8.4));
        const Vec tip=root+Vec{.20*std::sin(i*2.9),height,.19*std::cos(i*1.1)};
        land.tube(root,tip,.056+.017*(i%3),Timber,{.34f,.29f,.27f},6);
        for(int branch=0;branch<3;branch++){
            const double theta=i*.77+branch*2.5;
            const Vec junction=root+(tip-root)*(.53+branch*.11);
            const Vec end=junction+Vec{std::cos(theta)*(.30+.12*branch),.36+.18*branch,std::sin(theta)*(.30+.11*branch)};
            land.tube(junction,end,.025,Timber,{.29f,.25f,.23f},5);
        }
    }
    // Splintered fencing and scattered tools anchor the vignette to a camp.
    for(int i=0;i<6;i++){
        const double x=-2.55+i*.60,z=2.20+std::sin(double(i)*1.3)*.23;
        const Vec p{x,ground(x,z),z};
        land.tube(p,p+Vec{-.05,.55,0},.043,Timber,{.45f,.33f,.28f},5);
        if(i<5){
            const double xx=x+.57,zz=2.20+std::sin(double(i+1)*1.3)*.23;
            land.tube(p+Vec{0,.36,0},{xx,ground(xx,zz)+.29,zz},.027,Timber,{.40f,.30f,.26f},5);
        }
    }
    // Subtle blue-cold stone markers contrast the warm lanterns.
    for(double x:{-2.15,1.90,2.67}){
        const double z=x>0?-1.84:.58,y=ground(x,z);
        land.stone({x,y+.02,z},.22,Quartz,{.43f,.48f,.52f},5,8);
    }
    // Ornate timber-and-bronze posts with curved brackets, individually framed
    // amber glass panes and suspended eight-sided lanterns. The miniature
    // holds only three lamps, so their geometry is built just once.
    const auto lamp=[&](double x,double z,double h,int direction){
        lanternart::post(land,lamps,{x,ground(x,z),z},h,direction);
    };
    lamp(-2.0,.86,1.03,1);
    lamp(1.79,-1.35,1.18,-1);
    lamp(2.82,.63,.93,-1);
    // Small illuminated fissures in the stone, never full-screen VFX.
    for(int i=0;i<8;i++){
        const double x=-1.82+i*.46,z=-.62+std::sin(i*1.26)*.24;
        const double y=ground(x,z);
        land.tube({x,y+.012,z},{x+.21,y+.013,z+.10},.014,FluxTexture,{.43f,.62f,.56f},4);
    }
    // The same articulated body used in gameplay is posed by the menu-only
    // contact rig. Do not substitute cylinders or a low-detail proxy puppet.
    menuSkin.build(false);
    const auto initial=pickerHaunt(0,0);
    menuRig.update({initial.location,1.0,initial.heading},true,false,false,{},5.1,0,pickerGroundQueries());
    menuVisualPose=menuRig.pose;
    menuVisualFrame=menuRig.frame;
    menuVisualReady=true;
    // Keep skull and jaw as independent parts for eye movement and breathing.
    witnessHead(skull,&jaw);
    // Preserve the same cranial color palette and proportions as gameplay;
    // exaggerated brightness made the old head read like a plastic mask.
    for(auto* geo:{&skull,&jaw})for(auto& vertex:geo->points){
        vertex.r=std::min(1.f,vertex.r*1.01f);
        vertex.g=std::min(1.f,vertex.g*1.00f);
        vertex.b=std::min(1.f,vertex.b*1.01f);
    }
    scene.upload(land);
    sceneGlow.upload(lamps);
    predatorHead.upload(skull);
    predatorJaw.upload(jaw);
    for(int i=0;i<2;i++){
        Geometry eye;
        witnessEye(eye,i==0);
        predatorEyes[i].upload(eye);
    }
    // The first body upload happens in draw() once the renderer is ready.
    poseDirty=true;

}
WorldPicker::~WorldPicker(){if(editing)SDL_StopTextInput();}
std::string_view WorldPicker::creationUnavailable() const{
    if(!library.hasSaveLocation())return "Save storage is not configured.";
    // WorldLibrary lists the optional original save before all numbered slots.
    const std::size_t originalCount=!entries.empty()&&library.isOriginal(entries.front().save)?1u:0u;
    if(entries.size()-originalCount>=MaxSlots)return "All expedition slots are occupied.";
    return {};
}
void WorldPicker::setEditing(bool value){
    if(value){
        const auto unavailable=creationUnavailable();
        if(!unavailable.empty()){notice=unavailable;return;}
    }
    editing=value;
    notice.clear();
    wheelSteps=0.;
    if(editing){
        name.clear();seed.clear();nameAt=seedAt=0;
        editingSeed=nameRejected=seedRejected=false;
        attention=2.6;SDL_StartTextInput();
    }
    else SDL_StopTextInput();
}
void WorldPicker::requestDelete(bool all){
    if(editing || entries.empty() || (!all && cursor>=entries.size()))return;
    deleteMode=all?2:1;notice.clear();wheelSteps=0.;
}
void WorldPicker::confirmDelete(){
    if(!deleteMode)return;
    std::vector<WorldEntry> expected;
    if(deleteMode==2)expected=entries;
    else if(cursor<entries.size())expected.push_back(entries[cursor]);
    try{library.eraseListed(expected,deleteMode==2);notice=deleteMode==2?"All worlds cleared":"World deleted";}
    catch(const std::exception& problem){notice=problem.what();}
    deleteMode=0;chosen.reset();entries=library.list();cursor=std::min(cursor,entries.size());
}
void WorldPicker::activate(){
    chosen.reset();
    if(editing){
        if(nameRejected){editingSeed=false;notice="Name input was not accepted. Edit the name before creating.";return;}
        if(seedRejected){editingSeed=true;notice="Seed input was not accepted. Edit the seed before creating.";return;}
        try{
            const auto result=library.create(name,seed);
            setEditing(false);
            entries=library.list();
            const auto selected=std::find_if(entries.begin(),entries.end(),[&](const auto& entry){
                return entry.save==result.save;
            });
            cursor=selected==entries.end()?entries.size():std::size_t(selected-entries.begin());
            if(selected!=entries.end()&&selected->sameRevision(result)&&selected->canLaunch())chosen=*selected;
            else notice="New expedition changed on disk. Review the world list before entering.";
        }catch(const SeedInputIssue& issue){editingSeed=true;notice=issue.what();}
        catch(const NameInputIssue& issue){editingSeed=false;notice=issue.what();}
        catch(const std::exception& issue){notice=issue.what();}
    }else if(cursor<entries.size()){
        const auto expected=entries[cursor];
        auto current=library.list();
        const auto selected=std::find_if(current.begin(),current.end(),[&](const auto& entry){
            return entry.save==expected.save;
        });
        const bool found=selected!=current.end();
        const bool same=found&&selected->sameRevision(expected);
        const auto newCursor=found?std::size_t(selected-current.begin()):std::min(cursor,current.size());
        entries=std::move(current);cursor=newCursor;
        if(!same){
            notice="This expedition changed on disk. Review the world list and choose again.";
            return;
        }
        const auto& entry=entries[cursor];
        if(!entry.canLaunch()){notice=launchNotice(entry.launchIssue);return;}
        chosen=entry;
    }else setEditing(true);
}
void WorldPicker::move(int delta){
    if(editing || deleteMode)return;
    const auto previous=cursor;
    cursor=std::size_t(std::clamp(int(cursor)+delta,0,int(entries.size())));
    if(cursor!=previous)attention=2.6;
    notice.clear();
}
void WorldPicker::key(int code){
    using namespace platform;
    if(deleteMode){
        if(code==platform::Escape){deleteMode=0;notice.clear();}
        else if(code==Enter)confirmDelete();
        return;
    }
    if(code==platform::Escape){
        if(editing)setEditing(false);
        else leave=true;
        return;
    }
    // SDL scancode 76 is Delete. Keep deletion behind the confirmation view,
    // even for the keyboard shortcut, and never act on the New World row.
    if(!editing && code==ForwardDelete){requestDelete(false);return;}
    if(!editing&&code==C){coopRequested=true;return;}
    if(!editing&&code==Right){coopFocus=true;return;}
    if(!editing&&code==Left){coopFocus=false;return;}
    if(code==Enter){if(!editing&&coopFocus)coopRequested=true;else activate();return;}
    if(editing){
        if(code==Tab){editingSeed=!editingSeed;return;}
        if(code==Up){editingSeed=false;return;}
        if(code==Down){editingSeed=true;return;}
        auto& value=editingSeed?seed:name;
        auto& caret=editingSeed?seedAt:nameAt;
        auto& rejected=editingSeed?seedRejected:nameRejected;
        if(code==Home)caret=0;
        if(code==End)caret=value.size();
        if(code==Left&&caret>0)--caret;
        if(code==Right&&caret<value.size())++caret;
        if(code==Backspace || code==ForwardDelete){
            if(rejected)rejected=false;
            else if(code==Backspace&&caret>0)value.erase(--caret,1);
            else if(code==ForwardDelete&&caret<value.size())value.erase(caret,1);
            notice.clear();
        }
        return;
    }
    const int delta=code==Up||code==W?-1:code==Down||code==S?1:
        code==Home?-MaxSlots-1:code==End?MaxSlots+1:0;
    if(delta){coopFocus=false;wheelSteps=0.;move(delta);}
    if(code==N)setEditing(true);
}
void WorldPicker::text(std::string_view input){
    if(!editing)return;
    auto& value=editingSeed?seed:name;
    auto& caret=editingSeed?seedAt:nameAt;
    auto& rejected=editingSeed?seedRejected:nameRejected;
    const auto cap=editingSeed?MaxSeedInput:MaxName;
    if(input.size()>cap-value.size() || !printableAscii(input)){
        rejected=true;
        notice=editingSeed?"Seed text not accepted. Press Backspace and edit it.":
                            "Name text not accepted. Use up to 24 basic characters.";
        return;
    }
    value.insert(caret,input);  // Keep typed signs visible so invalid seeds don't change meaning.
    caret+=input.size();
    if(!rejected)notice.clear();
}
void WorldPicker::wheel(double amount){
    if(editing||deleteMode||!std::isfinite(amount)||amount==0.)return;
    if((amount>0.&&wheelSteps<0.)||(amount<0.&&wheelSteps>0.))wheelSteps=0.;
    wheelSteps+=std::clamp(amount,-double(MaxSlots+1),double(MaxSlots+1));
    const int whole=int(wheelSteps);
    if(whole){wheelSteps-=whole;move(-whole);}
}
void WorldPicker::click(float x,float y,int width,int height){
    const Layout l(width,height);
    const float s=l.s;
    // These rectangles must match the actual rendered button rectangles.
    // Previously the confirm/cancel hitboxes were subtly different, and the
    // normal delete actions were text-only, easy to mistake for disabled labels.
    const bool actionable=deleteMode||editing||(cursor<entries.size()?
        entries[cursor].canLaunch():creationUnavailable().empty());
    const Area primary{l.x+18*s,l.buttonY-(actionable?3*s:0.f),254*s,44*s};
    const Area secondary{l.x+281*s,l.buttonY,175*s,44*s};
    const Area deleteSelected{l.x+19*s,l.y+495*s,163*s,38*s};
    const Area deleteAll{l.x+194*s,l.y+495*s,235*s,38*s};
    // Available from the home page, outside world creation/deletion dialogs.
    const auto desktop=menuui::homeDesktop(width,height);
    if(!deleteMode && !editing && menuui::homeCoop(width,height).contains(x,y)){coopRequested=true;return;}
    if(!deleteMode && !editing && desktop.contains(x,y)){
        key(platform::Escape);return;
    }
    if(deleteMode){
        if(primary.contains(x,y))confirmDelete();
        else if(secondary.contains(x,y)){deleteMode=0;notice.clear();}
        return;
    }
    if(!editing && deleteSelected.contains(x,y)){
        requestDelete(false);return;
    }
    if(!editing && deleteAll.contains(x,y)){
        requestDelete(true);return;
    }
    if(primary.contains(x,y)){activate();return;}
    if(secondary.contains(x,y) && (editing || (cursor<entries.size() && creationUnavailable().empty()))){
        if(editing)setEditing(false);
        else setEditing(true);
        return;
    }
    if(editing){
        if(Area{l.x+21*s,l.y+148*s,l.w-42*s,50*s}.contains(x,y))editingSeed=false;
        if(Area{l.x+21*s,l.y+244*s,l.w-42*s,50*s}.contains(x,y))editingSeed=true;
        return;
    }
    const auto first=firstRow(cursor,entries.size()+1);
    for(std::size_t row=0;row<VisibleRows && first+row<=entries.size();row++){
        const auto index=first+row;
        const float lift=cursor==index?-3*s:0.f;
        const Area area{l.x+20*s,l.rowY+row*l.rowH+lift,l.w-40*s,l.rowH-5*s};
        if(!area.contains(x,y))continue;
        if(cursor==index)activate();
        else{cursor=index;wheelSteps=0.;notice.clear();attention=2.3;}
        return;
    }
}
void WorldPicker::update(double dt){
    if(!updaterStatusPath.empty()){
        updaterPoll-=dt;
        if(updaterPoll<=0){
            updaterPoll=1.0;
            std::ifstream in(updaterStatusPath);
            std::string result;
            if(in && std::getline(in,result) && result.size()<=80){
                if(result=="checking")updaterDisplay="UPDATE  /  CHECKING GITHUB";
                else if(result.starts_with("downloading v"))updaterDisplay="UPDATE  /  DOWNLOADING "+result.substr(12);
                else if(result.starts_with("verifying v"))updaterDisplay="UPDATE  /  VERIFYING "+result.substr(10);
                else if(result.starts_with("staged v"))updaterDisplay="UPDATE READY  /  RESTART VIA LAUNCHER "+result.substr(7);
                else if(result.starts_with("activated v"))updaterDisplay="UPDATE INSTALLED  /  "+result.substr(10);
                else if(result.starts_with("installed v"))updaterDisplay="UPDATE VERIFIED  /  "+result.substr(10);
                else if(result.starts_with("rolled-back v"))updaterDisplay="UPDATE ROLLED BACK  /  "+result.substr(12);
                else if(result=="up-to-date")updaterDisplay="UPDATE  /  CURRENT STABLE";
                else if(result=="up-to-date-preview")updaterDisplay="UPDATE  /  CURRENT PREVIEW";
                else if(result=="offline")updaterDisplay="UPDATE  /  GITHUB OFFLINE";
                else if(result=="update-failed" || result=="activation-failed")updaterDisplay="UPDATE  /  FAILED SAFELY";
                else if(result=="no-stable-release")updaterDisplay="UPDATE  /  NO STABLE RELEASE";
                else if(result=="no-compatible-asset")updaterDisplay="UPDATE  /  NO COMPATIBLE ASSET";
                else if(result=="blocked-release")updaterDisplay="UPDATE  /  BAD RELEASE BLOCKED";
                else if(result=="development-build-newer")updaterDisplay="UPDATE  /  DEVELOPMENT BUILD";
                else updaterDisplay.clear();
            }
        }
    }
    if(!(dt>0) || !std::isfinite(dt))return;
    const double step=std::min(dt,.1);
    angle=std::fmod(angle+step,4096.0);
    attention=std::max(0.,attention-step);
    const auto haunt=pickerHaunt(angle,attention);
    menuRig.update({haunt.location,1.0,haunt.heading},true,false,false,{},5.1,
                   step,pickerGroundQueries());
    if(menuVisualReady){
        menuVisualPose=smoothMenuPose(menuVisualPose,menuVisualFrame,menuRig.pose,
                                     menuRig.frame,menuRig.anatomy,step);
    }else{menuVisualPose=menuRig.pose;menuVisualReady=true;}
    menuVisualFrame=menuRig.frame;
    poseAge+=step;
    // 30 Hz maximum mesh refresh, with 60 Hz world-space contact filtering.
    // The old 20 Hz geometry upload amplified sudden rig contact corrections.
    constexpr double PosePeriod=1./30.;
    if(poseAge>=PosePeriod){poseAge=std::fmod(poseAge,PosePeriod);poseDirty=true;}
}
std::optional<LockedWorldSelection> WorldPicker::lockedSelection(){
    auto expected=std::exchange(chosen,std::nullopt);
    if(!expected)return {};
    try{
        auto lock=std::make_unique<SaveLock>(expected->save);
        auto current=library.list();
        const auto selected=std::find_if(current.begin(),current.end(),[&](const WorldEntry& world){
            return world.save==expected->save;
        });
        const bool found=selected!=current.end();
        const bool valid=found&&selected->sameRevision(*expected)&&selected->canLaunch();
        cursor=found?std::size_t(selected-current.begin()):std::min(cursor,current.size());
        entries=std::move(current);
        if(valid)return LockedWorldSelection{std::move(expected->save),std::move(lock)};
        notice="This expedition changed on disk. Review the world list and choose again.";
    }catch(const std::exception& failure){notice=failure.what();}
    return {};
}
std::optional<fs::path> WorldPicker::selection(){
    if(auto selected=lockedSelection())return std::move(selected->save);
    return {};
}

void WorldPicker::draw(int width,int height){
    const Layout l(width,height);
    const float s=l.s;
    const auto px=[&](float value){return l.baseX+value*s;};
    const auto py=[&](float value){return l.baseY+value*s;};
    // The camera never lunges at the player when the menu changes. A nearly
    // imperceptible push is reserved for the genuinely rare gaze event.
    const auto haunt=pickerHaunt(angle,attention);
    const double push=.035*haunt.alert;
    const Vec eye{7.4+std::sin(angle*.13)*.20-push*1.9,
                  4.0-push*.62,12.5+std::cos(angle*.12)*.18-push*3.4};
    const Vec focus{.25+.09*std::sin(angle*.19)+push*haunt.location.x*.54,
                    .72+push*.44,push*haunt.location.z*.24};
    const Vec dir=unit(focus-eye),right=unit(cross(dir,{0,1,0}));
    View view{eye,dir,right,cross(right,dir)};
    view.sky={.027f,.039f,.048f};view.ambient=.72f;
    view.near=.1;view.far=80;view.fog=42;view.fov=1.17;
    view.effectTime=angle;
    const auto stage=right*7.5+Vec{0,-.46,0};
    const double scale=2.42;
    std::array<Light,8> lights{};
    const float flicker=float(.93+.06*std::sin(angle*11.3)+.03*std::sin(angle*19.7));
    lights[0]={stage+lanternart::hangingCenter({-2.0,pickerGroundHeight(-2.0,.86),.86},1.03,1)*scale,
               2.6f*flicker,true};
    lights[1]={stage+lanternart::hangingCenter({1.79,pickerGroundHeight(1.79,-1.35),-1.35},1.18,-1)*scale,
               2.4f*flicker,true};
    lights[2]={stage+lanternart::hangingCenter({2.82,pickerGroundHeight(2.82,.63),.63},.93,-1)*scale,
               2.2f*flicker,true};
    renderer.start(view,width,height,lights);
    renderer.draw(scene,stage,scale,0);
    renderer.draw(sceneGlow,stage,scale,0,nullptr,1.4f+.12f*flicker);
    const Vec origin=stage+haunt.location*scale;
    // Own rig and meshes: world selection never spawns the gameplay entity.
    if(poseDirty){
        Geometry articulated;
        menuSkin.pose(articulated,menuVisualPose);
        predator.upload(articulated,true);
        poseDirty=false;
    }
    // Detail is visible from the world-list camera, without requiring a
    // second high-poly preview actor or building an entire background world.
    const double monsterScale=scale*.72;
    // No additive bob: IK pads already follow the terrain, and moving the
    // entire mesh vertically made supposedly planted hands and feet skate.
    const Vec root=origin;
    renderer.setNorthTexture();
    renderer.draw(predator,root,monsterScale,haunt.heading);
    const Vec skullCenter=root+pickerTurn(menuVisualPose.neck*monsterScale,haunt.heading);
    const double interestedTurn=std::remainder(-haunt.heading,2*Pi)*haunt.alert;
    const double gaze=haunt.heading+interestedTurn+.08*std::sin(angle*.36);
    const double pitch=haunt.pitch+.025*std::sin(angle*.9);
    const double headScale=monsterScale*1.17;
    renderer.draw(predatorHead,skullCenter,headScale,gaze,nullptr,0,0,0,false,pitch);
    // Keep the jaw hinged at the same cranial pivot rather than rotating
    // an entire merged head mesh through the neck.
    const double jawOpening=.055+.125*haunt.alert+.045*std::pow(.5+.5*std::sin(angle*.77),6.0);
    const Vec hinge{0,-.039,-.070};
    const Vec jawOrigin=skullCenter+(pickerLook(hinge,gaze,pitch)-
        pickerLook(hinge,gaze,pitch-jawOpening))*headScale;
    renderer.draw(predatorJaw,jawOrigin,headScale,gaze,nullptr,0,0,0,false,pitch-jawOpening);
    for(int i=0;i<2;i++){
        const Vec socket=witnessSocket(i?1:-1);
        const Vec eyeCenter=skullCenter+pickerLook(socket,gaze,pitch)*headScale;
        renderer.draw(predatorEyes[i],eyeCenter,headScale,gaze,nullptr,
                      float(.06+.08*haunt.alert),0,0,false,pitch);
    }
    // HUD: a restrained, modern panel over a real-time 3D miniature.
    // No animation or world generation occurs within the HUD renderer.
    renderer.rect(0,0,width,py(70),{.016f,.022f,.027f,.94f});
    renderer.line(0,py(69),width,1*s,{.38f,.18f,.16f,.85f});
    renderer.title(px(49),py(12),"!Scale",gold,1.76f*s);
    renderer.text(px(263),py(23),"THE WORLD IS LISTENING",subtle,.79f*s);
    renderer.text(px(1040),py(25),std::string("v")+scaleversion::Current,gold,.80f*s);
    renderer.text(px(1118),py(25),"REBLEBRO4200",subtle,.64f*s);
    frame(renderer,{l.x,l.y,l.w,l.h},s);
    renderer.text(l.x+21*s,l.y+22*s,"EXPEDITIONS  /  SELECT YOUR WORLD",subtle,.65f*s);
    renderer.title(l.x+21*s,l.y+47*s,deleteMode?"Erase a World":editing?"Create a World":"Choose a World",pale,1.22f*s);
    renderer.line(l.x+21*s,l.y+96*s,l.w-42*s,1*s,rule);
    if(deleteMode){
        renderer.rect(l.x+19*s,l.y+115*s,l.w-38*s,224*s,{.24f,.060f,.064f,.85f});
        renderer.text(l.x+34*s,l.y+135*s,deleteMode==2?"DELETE ALL SAVED WORLDS":"DELETE SELECTED WORLD",rust,.94f*s);
        renderer.text(l.x+34*s,l.y+191*s,
            deleteMode==2?std::to_string(entries.size())+" world(s) will be erased":entries[cursor].name,
            pale,.86f*s);
        renderer.text(l.x+34*s,l.y+243*s,"Your progress cannot be recovered here.",gold,.73f*s);
        renderer.text(l.x+34*s,l.y+276*s,"Game settings and assets remain safe.",subtle,.72f*s);
        renderer.text(l.x+20*s,l.y+372*s,"THIS ACTION CANNOT BE UNDONE",rust,.73f*s);
        button(renderer,{l.x+18*s,l.buttonY,254*s,44*s},s,"CONFIRM DELETE",true);
        button(renderer,{l.x+281*s,l.buttonY,175*s,44*s},s,"CANCEL",false);
        renderer.text(l.x+25*s,l.y+490*s,"ENTER  CONFIRM       ESC  BACK",subtle,.70f*s);
    }else if(editing){
        renderer.text(l.x+23*s,l.y+115*s,"WORLD NAME  /  OPTIONAL",gold,.76f*s);
        renderer.rect(l.x+21*s,l.y+148*s,l.w-42*s,50*s,{.075f,.092f,.10f,.96f});
        renderer.line(l.x+21*s,l.y+148*s,2*s,50*s,editingSeed?rule:rust);
        renderer.text(l.x+36*s,l.y+159*s,name.empty()?"Named automatically when blank":name,
            name.empty()?subtle:pale,.88f*s);
        if(!editingSeed && std::fmod(angle,1.)<.5)
            renderer.rect(l.x+36*s+renderer.textWidth(std::string_view(name).substr(0,nameAt),.88f*s),l.y+162*s,2*s,22*s,gold);
        renderer.text(l.x+23*s,l.y+213*s,"WORLD SEED  /  OPTIONAL",gold,.76f*s);
        renderer.rect(l.x+21*s,l.y+244*s,l.w-42*s,50*s,{.075f,.092f,.10f,.96f});
        renderer.line(l.x+21*s,l.y+244*s,2*s,50*s,editingSeed?rust:rule);
        renderer.text(l.x+36*s,l.y+255*s,seed.empty()?"Random when left blank":seed,
            seed.empty()?subtle:pale,.85f*s);
        if(editingSeed && std::fmod(angle,1.)<.5)
            renderer.rect(l.x+36*s+renderer.textWidth(std::string_view(seed).substr(0,seedAt),.85f*s),l.y+258*s,2*s,22*s,gold);
        renderer.text(l.x+24*s,l.y+337*s,"Each world has a separate campaign save.",subtle,.73f*s);
        renderer.text(l.x+24*s,l.y+373*s,"TAB / D-PAD SWITCHES FIELDS",gold,.68f*s);
        button(renderer,{l.x+18*s,l.buttonY,254*s,44*s},s,"CREATE WORLD",true);
        button(renderer,{l.x+281*s,l.buttonY,175*s,44*s},s,"CANCEL",false);
        renderer.text(l.x+25*s,l.y+491*s,"ENTER  CREATE       ESC  BACK",subtle,.69f*s);
    }else{
        const bool canCreate=creationUnavailable().empty();
        const auto first=firstRow(cursor,entries.size()+1);
        for(std::size_t row=0;row<VisibleRows && first+row<=entries.size();row++){
            const auto index=first+row;
            const bool chosen=index==cursor,isNew=index==entries.size();
            const float top=l.rowY+row*l.rowH;
            const float lift=chosen?-3*s:0.f;
            if(chosen)renderer.rect(l.x+23*s,top+5*s,l.w-40*s,l.rowH-5*s,
                                    {.016f,.014f,.040f,.78f});
            renderer.rect(l.x+20*s,top+lift,l.w-40*s,l.rowH-5*s,
                chosen?Color{.18f,.14f,.31f,.98f}:Color{.069f,.084f,.091f,.92f});
            if(chosen){
                renderer.rect(l.x+20*s,top+lift,4*s,l.rowH-5*s,gold);
                renderer.line(l.x+24*s,top+lift,l.w-44*s,2*s,{.77f,.62f,.98f,.87f});
                renderer.rect(l.x+l.w-23*s,top+lift+6*s,3*s,l.rowH-17*s,gold);
            }
            const std::string indexLabel=isNew?"+":(index<9?"0":"")+std::to_string(index+1);
            renderer.text(l.x+35*s,top+6*s+lift,indexLabel,chosen?gold:subtle,.70f*s);
            renderer.text(l.x+80*s,top+4*s+lift,isNew?"New World":entries[index].name,
                chosen?pale:Color{.72f,.74f,.73f},.84f*s);
            const std::string detail=isNew?(canCreate?"CREATE A NEW EXPEDITION":std::string(creationUnavailable())):
                !entries[index].canLaunch()?std::string(launchBadge(entries[index].launchIssue)):
                !entries[index].saved?"NOT YET EXPLORED":
                entries[index].played.empty()?"SAVED CAMPAIGN":"LAST SAVED  "+entries[index].played;
            renderer.text(l.x+80*s,top+27*s+lift,detail,chosen?gold:subtle,.63f*s);
            if(chosen)renderer.text(l.x+l.w-113*s,top+27*s+lift,"A / ENTER",gold,.58f*s);
        }
        if(entries.size()+1<=3){
            const bool newSlot=cursor>=entries.size();
            renderer.rect(l.x+20*s,l.y+302*s,l.w-40*s,92*s,{.048f,.064f,.070f,.95f});
            renderer.line(l.x+20*s,l.y+302*s,l.w-40*s,1*s,rule);
            renderer.text(l.x+34*s,l.y+310*s,"SELECTED EXPEDITION",gold,.64f*s);
            const auto nameLabel=newSlot?std::string("Uncharted World"):entries[cursor].name;
            renderer.text(l.x+34*s,l.y+336*s,nameLabel,pale,.85f*s);
            const std::string hint=newSlot?"A new story waits in the dark":
                !entries[cursor].canLaunch()?"Existing files left intact":
                entries[cursor].saved?"Progress preserved in a local save":"Ready for the first expedition";
            renderer.text(l.x+34*s,l.y+364*s,hint,subtle,.68f*s);
        }
        if(entries.size()+1>VisibleRows){
            const float span=VisibleRows*l.rowH-5*s;
            const float grip=span*VisibleRows/(entries.size()+1);
            const float top=l.rowY+(span-grip)*first/(entries.size()+1-VisibleRows);
            renderer.rect(l.x+l.w-13*s,l.rowY,2*s,span,rule);
            renderer.rect(l.x+l.w-14*s,top,4*s,grip,rust);
        }
        const bool picked=cursor<entries.size();
        const bool canLaunch=picked&&entries[cursor].canLaunch();
        const char* primary=picked?(canLaunch?(entries[cursor].saved?"RESUME WORLD":"BEGIN WORLD"):"SAVE UNAVAILABLE"):
            canCreate?"CREATE WORLD":"CREATE UNAVAILABLE";
        button(renderer,{l.x+18*s,l.buttonY,254*s,44*s},s,primary,picked?canLaunch:canCreate);
        if(picked&&canCreate)button(renderer,{l.x+281*s,l.buttonY,175*s,44*s},s,"NEW WORLD",false);
        renderer.line(l.x+20*s,l.y+487*s,l.w-40*s,1*s,rule);
        // Actual buttons with generous hit targets. Never delete a new-world
        // placeholder, but keep the clear-all action available when populated.
        if(cursor<entries.size()){
            renderer.rect(l.x+19*s,l.y+495*s,163*s,38*s,{.20f,.070f,.074f,.98f});
            renderer.line(l.x+19*s,l.y+495*s,3*s,38*s,rust);
            renderer.text(l.x+32*s,l.y+502*s,"DELETE SELECTED",pale,.67f*s);
        }else{
            renderer.rect(l.x+19*s,l.y+495*s,163*s,38*s,{.047f,.055f,.061f,.90f});
            renderer.text(l.x+32*s,l.y+502*s,"DELETE SELECTED",rule,.67f*s);
        }
        if(!entries.empty()){
            renderer.rect(l.x+194*s,l.y+495*s,235*s,38*s,{.10f,.071f,.070f,.97f});
            renderer.line(l.x+194*s,l.y+495*s,3*s,38*s,rust);
            renderer.text(l.x+212*s,l.y+502*s,"CLEAR ALL WORLDS",gold,.66f*s);
        }
    }
    if(!notice.empty()){
        // Put status in the gap below the action buttons, not over the
        // last world row, the selected-expedition card, or a dialog hint.
        renderer.rect(l.x+20*s,l.y+462*s,l.w-40*s,24*s,{.19f,.11f,.10f,.99f});
        const float font=.60f*s;
        const std::size_t maxChars=std::size_t(std::floor((l.w-54*s)/(13.f*font)));
        std::string_view first=notice;
        std::string second;
        if(first.size()>maxChars){
            auto split=first.rfind(' ',maxChars);
            if(split==std::string_view::npos||split<maxChars/2)split=maxChars;
            auto tail=first.substr(split);
            if(!tail.empty()&&tail.front()==' ')tail.remove_prefix(1);
            first=first.substr(0,split);
            second=tail.size()>maxChars?std::string(tail.substr(0,maxChars-3))+"...":std::string(tail);
        }
        renderer.text(l.x+26*s,l.y+462*s,first,pale,font);
        if(!second.empty())renderer.text(l.x+26*s,l.y+473*s,second,pale,font);
    }
    // Cinematic vignette captions never cover the world-list hitboxes.
    renderer.text(px(583),py(105),"THE LAST LIGHT  /  MENU SCENE",gold,.72f*s);
    renderer.title(px(1017),py(103),god::OfficialName,pale,.77f*s);
    renderer.line(px(583),py(143),540*s,1*s,{.32f,.33f,.32f,.40f});
    const std::string_view mood=haunt.alert>.6?"IT HEARD YOU":
       haunt.still?"SOMETHING IS WATCHING":"SOMETHING IS MOVING";
    renderer.text(px(790),py(602),mood,pale,.80f*s);
    renderer.text(px(759),py(636),"IT DOES NOT BELONG TO ANY WORLD",subtle,.68f*s);
    renderer.line(px(575),py(670),620*s,1*s,{.33f,.29f,.28f,.51f});
    // A real Desktop button on the home page, using exactly the same hitbox
    // as WorldPicker::click. Cancel/create/delete dialogs retain ESC Back.
    if(!editing && !deleteMode)
    {
        const auto desktop=menuui::homeDesktop(width,height);
        button(renderer,{desktop.x,desktop.y,desktop.w,desktop.h},s,"DESKTOP",false);
        const auto coop=menuui::homeCoop(width,height);
        button(renderer,{coop.x,coop.y,coop.w,coop.h},s,"C  CO-OP",coopFocus);
    }
    renderer.text(px(390),py(678),"A / ENTER CONFIRM",subtle,.64f*s);
    if(!updaterDisplay.empty())
        renderer.text(px(580),py(679),updaterDisplay,gold,.62f*s);
    renderer.text(px(1060),py(679),"BY REBLEBRO4200",subtle,.62f*s);
    renderer.finishHud();
}
void WorldPicker::setUpdaterRoot(fs::path base){
    if(base.parent_path().filename()=="versions" &&
       base.parent_path().parent_path().filename()==".scale-updates")
        base=base.parent_path().parent_path().parent_path();
    updaterStatusPath=base/".scale-updates"/"status.txt";
    updaterPoll=0;
}

void WorldPicker::verify(){
    using namespace platform;
    if(entries.size()!=1 || entries.front().name!="Original World")throw std::runtime_error("Picker legacy option missing");
    key(Down);key(Enter);
    text("   ");text("Second expedition");
    key(Backspace);text("n");
    key(Enter);
    const auto path=selection();
    if(!path || path==entries.front().save || entries.back().name!="Second expedition")
        throw std::runtime_error("Picker did not create the named independent world");
    key(Home);key(Enter);
    if(selection()!=std::optional(entries.front().save))throw std::runtime_error("Picker did not reopen the original world");
}
namespace {
struct TestFolder {
    fs::path folder;
    explicit TestFolder(const char* prefix){
        std::random_device random;
        for(int attempt=0;attempt<16;attempt++){
            folder=fs::temp_directory_path()/(std::string(prefix)+std::to_string(random()));
            if(fs::create_directory(folder))return;
        }
        throw std::runtime_error("Could not create a temporary test library.");
    }
    ~TestFolder(){std::error_code ignored;fs::remove_all(folder,ignored);}
};
}
void worldLibraryTests(){
    TestFolder cleanup("scale-worlds-");
    const auto original=cleanup.folder/"world.save";
    // A new profile has zero saved worlds until the player creates one.
    WorldLibrary fresh(original);
    if(!fresh.list().empty() || fs::exists(original) || fs::exists(cleanup.folder/"worlds"))
        throw std::runtime_error("Fresh install unexpectedly contains a world");
    std::ofstream(original)<<"legacy data\n";
    WorldLibrary library(original);
    const auto secondary=library.create("  Delbert's Second  ","18446744073709551615");
    if(secondary.save==original || secondary.name!="Delbert's Second")
        throw std::runtime_error("World creation did not isolate save paths");
    std::ofstream(secondary.save)<<"second data\n";
    const auto entries=library.list();
    if(entries.size()!=2 || entries[0].save!=original || entries[1].save!=secondary.save ||
        !entries[0].saved || !entries[1].saved)throw std::runtime_error("World library failed to discover existing saves");
    std::string before;
    std::ifstream legacy(original);
    std::getline(legacy,before);
    legacy.close();
    if(before!="legacy data")throw std::runtime_error("World library altered the legacy save");
    {
    SaveLock first(original),second(secondary.save);
    bool held=false;
    try{SaveLock duplicate(original);}catch(const std::runtime_error&){held=true;}
    if(!held)throw std::runtime_error("World library allowed concurrent writes to one save");
    bool refused=false;
    try{library.erase({original,secondary.save});}catch(const std::runtime_error&){refused=true;}
    if(!refused || !fs::exists(original) || !fs::exists(secondary.save))throw std::runtime_error("Locked world was deleted");
    }
    std::ifstream seed(secondary.save.parent_path()/"seed.txt");
    std::string recorded;
    if(!(seed>>recorded) || recorded!="18446744073709551615")throw std::runtime_error("World seed was not persisted");
    const auto unnamed=library.create("");
    if(unnamed.name!="World 3")throw std::runtime_error("Unnamed world was not given a unique default");
    seed.close();
    const auto settings=cleanup.folder/"controls.txt";
    std::ofstream(settings)<<"keep me";
    library.erase({secondary.save});
    if(library.list().size()!=2 || fs::exists(secondary.save) || !fs::exists(original))
        throw std::runtime_error("Single deletion did not isolate worlds");
    library.erase({original,unnamed.save});
    if(!library.list().empty() || !fs::exists(settings))throw std::runtime_error("Clear worlds damaged library settings");
    const auto reused=library.create("Reused");
    if(reused.save!=secondary.save)throw std::runtime_error("Cleared slots cannot be reused");
    // A second picker cannot make a name decision while the first picker is
    // still committing its registration.
    {
        SaveLock participatingPicker(original.parent_path()/".world-catalog");
        const auto count=library.list().size();
        bool refused=false;
        try{library.create("Concurrent");}catch(const std::runtime_error&){refused=true;}
        if(!refused||library.list().size()!=count)
            throw std::runtime_error("Creation bypassed the catalogue reservation");
    }
    const auto seen=library.list();
    const auto extra=library.create("Arrived after dialog","55");
    bool changed=false;
    try{library.eraseListed(seen,true);}catch(const std::runtime_error&){changed=true;}
    if(!changed||library.list().size()!=2)
        throw std::runtime_error("Stale clear-all dialog accepted a changed world catalogue");
    library.erase({extra.save});
    library.erase({reused.save});
    const auto replacement=library.create("Replacement world","981");
    if(replacement.save!=reused.save)throw std::runtime_error("Could not reproduce numbered slot reuse");
    changed=false;
    try{library.eraseListed(seen,false);}catch(const std::runtime_error&){changed=true;}
    if(!changed||library.list().size()!=1||library.list().front().name!="Replacement world")
        throw std::runtime_error("Stale selection erased a different expedition in a reused slot");
    std::ofstream(replacement.save)<<"FRONTIER 3\nend\n";
    const auto saved=library.list();
    std::ofstream(replacement.save,std::ios::app)<<"new progress\n";
    changed=false;
    try{library.eraseListed(saved,false);}catch(const std::runtime_error&){changed=true;}
    if(!changed||!fs::exists(replacement.save))
        throw std::runtime_error("Stale deletion ignored a new campaign save");

}

void worldPickerPlayTests(Renderer& renderer,const fs::path& preview){
    const auto firstPose=pickerHaunt(3.,0),secondPose=pickerHaunt(18.,0),
        watching=pickerHaunt(302.5,0),disturbed=pickerHaunt(18.,2.8);
    if(length(firstPose.location-secondPose.location)<.35 ||
       watching.alert<.95 || disturbed.alert>.001 || pickerHaunt(23.,0).alert>.001)
        throw std::runtime_error("Menu creature scene director stopped changing behaviors");
    for(int i=0;i<4400;i++){
        const double t=double(i)*.01;
        const auto pose=pickerHaunt(t,0),next=pickerHaunt(t+.01,0);
        if(!std::isfinite(pose.location.x) || !std::isfinite(pose.location.y) ||
           !std::isfinite(pose.location.z) ||
           std::abs(pose.location.x)>3.2 || std::abs(pose.location.z)>3.2)
            throw std::runtime_error("Menu \"god.\" left its self-contained scene");
        // Even at a segment boundary or the 44-second loop seam the body
        // must not snap to a new heading or teleport across the stage.
        if(std::abs(std::remainder(next.heading-pose.heading,2*Pi))>.14 ||
           length(next.location-pose.location)>.12)
            throw std::runtime_error("Menu \"god.\" patrol seam snapped");
    }
    // Every regular click is harmless: zero forced stares during ordinary
    // menu navigation, and the rare look cannot last more than 2.5 seconds.
    int gazeSamples=0;
    for(int i=0;i<3600;i++)if(pickerHaunt(i*.1,2.8).alert>.01)++gazeSamples;
    if(gazeSamples>26 || gazeSamples<8)
        throw std::runtime_error("Menu creature stared too often");
    // Regression: the raw contact solver can legally re-anchor a hand by
    // more than one metre in a single frame. The menu render layer must
    // conceal those discontinuities while keeping each joint finite.
    contact::Rig testRig;
    contact::Pose filtered{};
    contact::Frame previousFrame{};
    std::array<Vec,4> beforeRaw{},beforeSmooth{};
    double maxRaw=0.,maxSmooth=0.;
    for(int tick=0;tick<44*60;++tick){
        const auto haunt=pickerHaunt(double(tick)/60.,0);
        testRig.update({haunt.location,1.0,haunt.heading},true,false,false,{},5.1,
                       1./60.,pickerGroundQueries());
        if(tick)filtered=smoothMenuPose(filtered,previousFrame,testRig.pose,testRig.frame,
                                         testRig.anatomy,1./60.);
        else filtered=testRig.pose;
        const auto limb=[&](const contact::Pose& pose,int i)->const contact::Chain&{
            return i<2?pose.legs[i]:pose.arms[i-2];
        };
        for(int i=0;i<4;++i){
            const Vec raw=testRig.frame.point(limb(testRig.pose,i).tip);
            const Vec smooth=testRig.frame.point(limb(filtered,i).tip);
            if(!std::isfinite(smooth.x)||!std::isfinite(smooth.y)||!std::isfinite(smooth.z))
                throw std::runtime_error("Menu foot stabilization generated a non-finite pose");
            if(tick){
                maxRaw=std::max(maxRaw,length(raw-beforeRaw[i]));
                maxSmooth=std::max(maxSmooth,length(smooth-beforeSmooth[i]));
            }
            beforeRaw[i]=raw;beforeSmooth[i]=smooth;
        }
        previousFrame=testRig.frame;
    }
    if(maxRaw<.5 || maxSmooth>std::min(.30,maxRaw*.55))
        throw std::runtime_error("Menu locomotion still has abrupt limb jumps");
    std::cout<<"Menu IK frame-jump maximum: "<<maxRaw<<" -> "<<maxSmooth<<" world units\n";
    TestFolder cleanup("scale-picker-");
    const auto save=cleanup.folder/"world.save";
    std::ofstream(save)<<"FRONTIER 3\nend\n";
    WorldPicker picker(renderer,save);
    if(!preview.empty()){
        for(int i=0;i<1008;i++)picker.update(1.0/60);
        picker.draw(1280,720);
        renderer.screenshot(preview.string()+"-world-picker.ppm");
        for(int i=0;i<450;i++)picker.update(1.0/60);
        picker.draw(1280,720);
        renderer.screenshot(preview.string()+"-watcher-stares.ppm");
        picker.key(platform::N);
        picker.text("Delbert's Second");
        picker.draw(1280,720);
        renderer.screenshot(preview.string()+"-new-world.ppm");
        picker.key(platform::Escape);picker.key(Home);
    }
    picker.verify();
    // Test the exact visible, scaled hitboxes, and confirm that deleting a
    // selected world never destroys the other saved world.
    const Layout l(1280,720);
    picker.key(Home); // Select the original World, not New World.
    picker.click(l.x+40*l.s,l.y+511*l.s,1280,720);
    picker.key(platform::Escape); // Cancel must preserve both worlds.
    if(WorldLibrary(save).list().size()!=2)
        throw std::runtime_error("Cancel selected-world deletion lost a save");
    picker.key(76); // SDL Delete shortcut, must only open confirmation.
    if(WorldLibrary(save).list().size()!=2)
        throw std::runtime_error("Delete shortcut removed a world before confirmation");
    picker.click(l.x+76*l.s,l.buttonY+12*l.s,1280,720);
    const auto afterSelected=WorldLibrary(save).list();
    if(afterSelected.size()!=1 || afterSelected.front().save==save)
        throw std::runtime_error("Selected-world deletion damaged the wrong save");
    // Test the other visible button after a successful single-world delete.
    picker.click(l.x+220*l.s,l.y+512*l.s,1280,720);
    picker.key(platform::Escape);
    if(WorldLibrary(save).list().size()!=1)
        throw std::runtime_error("Cancel clear-all deleted the remaining save");
    picker.click(l.x+220*l.s,l.y+512*l.s,1280,720);
    if(!preview.empty()){
        picker.draw(1280,720);
        renderer.screenshot(preview.string()+"-clear-worlds.ppm");
    }
    picker.click(l.x+100*l.s,l.buttonY+10*l.s,1280,720);
    if(!WorldLibrary(save).list().empty())throw std::runtime_error("Clear-all button did not clear library");
    // The menu layout is scaled on a high-DPI Steam window. Hitboxes must
    // transform with pixels and remain aligned with their rendered controls.
    const auto hidpiSave=cleanup.folder/"hi-dpi"/"world.save";
    fs::create_directories(hidpiSave.parent_path());
    std::ofstream(hidpiSave)<<"FRONTIER 3\nend\n";
    WorldPicker bigPicker(renderer,hidpiSave);
    const Layout hi(1649,928);
    bigPicker.click(hi.x+100*hi.s,hi.y+512*hi.s,1649,928);
    if(!fs::exists(hidpiSave))throw std::runtime_error("Hi-DPI delete activated before confirmation");
    bigPicker.key(platform::Enter);
    if(fs::exists(hidpiSave))throw std::runtime_error("Hi-DPI delete button did not hit selected world");
    WorldPicker home(renderer,save);
    const Layout homeLayout(1280,720);
    home.click(homeLayout.baseX+120*homeLayout.s,homeLayout.baseY+675*homeLayout.s,1280,720);
    if(!home.finished())throw std::runtime_error("Home-screen Desktop mouse button failed to exit");
    WorldPicker homeHidpi(renderer,save);
    const Layout layout2(1649,928);
    homeHidpi.click(layout2.baseX+120*layout2.s,layout2.baseY+675*layout2.s,1649,928);
    if(!homeHidpi.finished())throw std::runtime_error("Hi-DPI Desktop button hitbox missed");
    // A new expedition in a reused middle slot must keep focus there, not
    // on the last world in the list. This checks actual saves in a test folder.
    const auto polishSave=cleanup.folder/"polish"/"world.save";
    WorldLibrary polish(polishSave);
    const auto one=polish.create("One");
    const auto two=polish.create("Two");
    const auto three=polish.create("Three");
    polish.erase({two.save});
    WorldPicker reusedPicker(renderer,polishSave,three.save);
    reusedPicker.key(platform::N);reusedPicker.text("Reused");reusedPicker.key(platform::Enter);
    if(reusedPicker.selection()!=std::optional(two.save))
        throw std::runtime_error("Picker did not create the world in the freed slot");
    reusedPicker.key(platform::Enter);
    if(reusedPicker.selection()!=std::optional(two.save))
        throw std::runtime_error("Newly created world lost selection to another slot");
    WorldPicker scrolling(renderer,polishSave,one.save);
    for(int i=0;i<3;++i)scrolling.wheel(-.25);
    scrolling.key(platform::Enter);
    if(scrolling.selection()!=std::optional(one.save))
        throw std::runtime_error("Fractional trackpad input advanced before a full step");
    scrolling.wheel(-.25);scrolling.key(platform::Enter);
    if(scrolling.selection()!=std::optional(two.save))
        throw std::runtime_error("Fractional trackpad input failed to accumulate");
    scrolling.wheel(-1.);scrolling.wheel(2.);scrolling.key(platform::Enter);
    if(scrolling.selection()!=std::optional(one.save))
        throw std::runtime_error("Pointer wheel ignored multiple notches");
    scrolling.click(l.x+35*l.s,l.rowY-2*l.s,1280,720);
    if(scrolling.selection()!=std::optional(one.save))
        throw std::runtime_error("Visible raised world card did not receive a click");
    // A deliberate row change starts a new scroll gesture. A remainder
    // left on the previous row must not move the newly selected world.
    WorldPicker changedByKey(renderer,polishSave,one.save);
    changedByKey.wheel(-.75);
    changedByKey.key(platform::Down);
    changedByKey.wheel(-.25);
    changedByKey.key(platform::Enter);
    const bool keyboardSelection=changedByKey.selection()==std::optional(two.save);
    WorldPicker changedByMouse(renderer,polishSave,one.save);
    changedByMouse.wheel(-.75);
    changedByMouse.click(l.x+35*l.s,l.rowY+l.rowH+10*l.s,1280,720);
    changedByMouse.wheel(-.25);
    changedByMouse.key(platform::Enter);
    const bool mouseSelection=changedByMouse.selection()==std::optional(two.save);
    if(!keyboardSelection||!mouseSelection)
        throw std::runtime_error("Earlier trackpad carry moved a newly selected world");
    WorldPicker creator(renderer,polishSave);
    creator.key(platform::N);creator.text("Seeded");
    creator.key(platform::Down);creator.text("-42");creator.key(platform::Enter);
    if(creator.selection()||polish.list().size()!=3)
        throw std::runtime_error("Invalid signed seed was silently transformed into another seed");
    creator.click(l.x+l.w+80*l.s,l.y+167*l.s,1280,720);
    for(int i=0;i<3;++i)creator.key(platform::Backspace);
    creator.text("42");
    creator.click(l.x+40*l.s,l.buttonY-2*l.s,1280,720);
    const auto created=creator.selection();
    const auto list=polish.list();
    if(!created || list.back().save!=created || list.back().name!="Seeded")
        throw std::runtime_error("Outside field click or raised create-button click changed the result");
    std::ifstream exactSeed(created->parent_path()/"seed.txt");
    std::string exact;
    if(!(exactSeed>>exact)||exact!="42")
        throw std::runtime_error("D-pad seed field did not persist the exact typed seed");
    std::cout<<"PASS picker focus, exact seed input, trackpad scrolling, and raised hitboxes.\n";
    WorldPicker cancelCreator(renderer,polishSave,three.save);
    cancelCreator.key(platform::N);
    cancelCreator.key(platform::Escape);
    cancelCreator.key(platform::Enter);
    if(cancelCreator.selection()!=std::optional(three.save))
        throw std::runtime_error("Canceling keyboard world creation changed the selected world");
    cancelCreator.click(l.x+300*l.s,l.buttonY+10*l.s,1280,720);
    cancelCreator.click(l.x+300*l.s,l.buttonY+10*l.s,1280,720);
    cancelCreator.key(platform::Enter);
    if(cancelCreator.selection()!=std::optional(three.save))
        throw std::runtime_error("Canceling mouse world creation changed the selected world");
    WorldPicker aftermath(renderer,polishSave,one.save);
    aftermath.wheel(-.75);
    aftermath.key(platform::N);aftermath.key(platform::Escape);
    aftermath.wheel(-.25);aftermath.key(platform::Enter);
    if(aftermath.selection()!=std::optional(one.save))
        throw std::runtime_error("World creation reused old fractional scroll");
    WorldPicker recoverInput(renderer,polishSave);
    recoverInput.key(platform::N);recoverInput.text("One");
    recoverInput.key(platform::Down);recoverInput.text("9");recoverInput.key(platform::Enter);
    if(recoverInput.selection())throw std::runtime_error("Duplicate name was not rejected");
    recoverInput.key(platform::Backspace);recoverInput.text("a");recoverInput.key(platform::Enter);
    const auto correctedName=recoverInput.selection();
    std::string actualName;
    if(correctedName){std::ifstream nm(correctedName->parent_path()/"name.txt");std::getline(nm,actualName);}
    if(actualName!="Ona")throw std::runtime_error("Duplicate name did not focus the name field");
    recoverInput.key(platform::N);recoverInput.text("Corrected seed");
    recoverInput.key(platform::Down);recoverInput.text("x");
    recoverInput.key(platform::Up);recoverInput.key(platform::Enter);
    if(recoverInput.selection())throw std::runtime_error("Invalid seed unexpectedly opened a world");
    recoverInput.key(platform::Backspace);recoverInput.text("7");recoverInput.key(platform::Enter);
    const auto correctedSeed=recoverInput.selection();
    std::string actualSeed;
    if(correctedSeed){std::ifstream sd(correctedSeed->parent_path()/"seed.txt");std::getline(sd,actualSeed);}
    if(actualSeed!="7")throw std::runtime_error("Invalid seed did not focus the seed field");
    WorldPicker unavailable(renderer,{});
    unavailable.key(platform::Enter);
    unavailable.key(platform::Escape);
    if(!unavailable.finished()||unavailable.selection())
        throw std::runtime_error("No-storage picker opened an unusable creation form");
    const auto fullSave=cleanup.folder/"capacity"/"world.save";
    for(int n=1;n<=MaxSlots;++n){
        const auto dir=fullSave.parent_path()/"worlds"/std::to_string(n);
        fs::create_directories(dir);
        std::ofstream(dir/"name.txt")<<"Occupied\n";
    }
    WorldPicker fullPicker(renderer,fullSave);
    fullPicker.key(platform::N);fullPicker.key(platform::Escape);
    if(!fullPicker.finished()||fullPicker.selection()||WorldLibrary(fullSave).list().size()!=MaxSlots)
        throw std::runtime_error("Full library opened an unusable creation form or altered a slot");
    std::cout<<"PASS picker creation cancel, error focus, no-storage and full-library guards.\n";
    WorldPicker editor(renderer,polishSave);
    editor.key(platform::N);editor.text("Mdway");
    editor.key(Home);editor.key(platform::Right);editor.text("i");
    editor.key(End);editor.text("a");editor.key(platform::Backspace);
    editor.key(platform::Down);editor.text("123");
    editor.key(Home);editor.key(platform::Right);editor.key(ForwardDelete);editor.text("4");
    editor.key(platform::Enter);
    const auto midway=editor.selection();
    if(!midway)throw std::runtime_error("Mid-field editing failed to create a world");
    std::ifstream midwayName(midway->parent_path()/"name.txt"),midwaySeed(midway->parent_path()/"seed.txt");
    std::string editedName,editedSeed;
    std::getline(midwayName,editedName);std::getline(midwaySeed,editedSeed);
    if(editedName!="Midway"||editedSeed!="143")
        throw std::runtime_error("Mid-field text edits did not preserve the surrounding text");
    editor.key(platform::N);editor.text("Honest");
    editor.text(std::string(25,'x'));editor.key(platform::Enter);
    if(editor.selection())throw std::runtime_error("Oversized name event was silently ignored on submit");
    editor.key(platform::Backspace);editor.text("\xc3\xa9");editor.key(platform::Enter);
    if(editor.selection())throw std::runtime_error("Unsupported name text was silently ignored on submit");
    editor.key(ForwardDelete);editor.text(" name");editor.key(platform::Enter);
    const auto honest=editor.selection();
    if(!honest)throw std::runtime_error("Corrected name did not allow creation");
    std::ifstream honestName(honest->parent_path()/"name.txt");
    std::getline(honestName,editedName);
    if(editedName!="Honest name")throw std::runtime_error("Rejected text changed the name buffer");
    std::cout<<"PASS picker positional editing and exact name validation.\n";
    const auto emptyOriginal=cleanup.folder/"empty"/"world.save";
    fs::create_directories(emptyOriginal.parent_path());
    std::ofstream(emptyOriginal).close();
    if(!WorldLibrary(emptyOriginal).list().front().emptySave())
        throw std::runtime_error("Empty save not explicitly identified");
    WorldPicker emptyPicker(renderer,emptyOriginal);
    emptyPicker.key(platform::Enter);
    if(emptyPicker.selection()||!fs::exists(emptyOriginal)||fs::file_size(emptyOriginal)!=0)
        throw std::runtime_error("A zero-byte save was resumed or changed");
    std::cout<<"PASS empty saves are preserved and not offered as resumable.\n";
    const auto launchSave=cleanup.folder/"launch-integrity"/"world.save";
    WorldLibrary launches(launchSave);
    const auto gone=launches.create("Will be removed","13");
    {
        WorldPicker stale(renderer,launchSave,gone.save);
        launches.erase({gone.save});
        stale.key(platform::Enter);
        if(stale.selection()||fs::exists(gone.save))
            throw std::runtime_error("A cached selection reopened a removed world");
    }
    const auto earlier=launches.create("Original slot owner","14");
    {
        WorldPicker stale(renderer,launchSave,earlier.save);
        launches.erase({earlier.save});
        const auto replacement=launches.create("Replacement slot owner","15");
        if(replacement.save!=earlier.save)throw std::runtime_error("Failed to recreate the launch-slot fixture");
        stale.key(platform::Enter);
        if(stale.selection())throw std::runtime_error("Cached selection opened a different expedition at the same path");
        stale.key(platform::Enter);
        if(stale.selection()!=std::optional(replacement.save))
            throw std::runtime_error("Refreshed selection did not open the reviewed replacement");
    }
    const auto pendingFolder=launchSave.parent_path()/"worlds"/"2";
    fs::create_directories(pendingFolder);
    const auto pendingSave=pendingFolder/"world.save";
    const auto pendingPath=pendingFolder/"world.save.tmp";
    std::ofstream(pendingPath)<<"FRONTIER 7\nseed 15\nend\n";
    {
        const auto seen=launches.list();
        if(seen.size()!=2||seen.back().save!=pendingSave||seen.back().launchIssue!=WorldLaunchIssue::Pending)
            throw std::runtime_error("The sole pending save was hidden as an unused slot");
        WorldPicker pendingPicker(renderer,launchSave,pendingSave);
        pendingPicker.key(platform::Enter);
        if(pendingPicker.selection()||!fs::exists(pendingPath)||fs::exists(pendingSave))
            throw std::runtime_error("Pending-save world started fresh or existing bytes disappeared");
    }
    auto backupPath=launchSave;backupPath+=".pre-0.6.0";
    std::ofstream(backupPath)<<"FRONTIER 3\nend\n";
    {
        const auto seen=launches.list();
        if(seen.empty()||seen.front().save!=launchSave||seen.front().launchIssue!=WorldLaunchIssue::Backup)
            throw std::runtime_error("The original campaign's sole backup was hidden");
        WorldPicker backupPicker(renderer,launchSave,launchSave);
        backupPicker.key(platform::Enter);
        if(backupPicker.selection()||!fs::exists(backupPath)||fs::exists(launchSave))
            throw std::runtime_error("Backup-only campaign started fresh or lost its backup");
    }
    const auto explicitSeed=launches.create("Explicit seed","123");
    const auto seedPath=explicitSeed.save.parent_path()/"seed.txt";
    std::ofstream(seedPath,std::ios::binary)<<"123xyz\n";
    {
        WorldPicker badSeedPicker(renderer,launchSave,explicitSeed.save);
        badSeedPicker.key(platform::Enter);
        if(badSeedPicker.selection()||fs::exists(explicitSeed.save))
            throw std::runtime_error("Malformed explicit seed launched a different generated world");
        std::ofstream(seedPath,std::ios::binary)<<"18446744073709551615\r\n";
        badSeedPicker.key(platform::Enter);
        if(badSeedPicker.selection())throw std::runtime_error("Seed correction bypassed changed-row review");
        badSeedPicker.key(platform::Enter);
        if(badSeedPicker.selection()!=std::optional(explicitSeed.save))
            throw std::runtime_error("Exact Windows-line-ending seed did not launch");
    }
    std::cout<<"PASS stale launch targets, retained progress and explicit seed validation.\n";
    const auto beforeHandoff=launches.create("Before handoff","70");
    WorldPicker handoff(renderer,launchSave,beforeHandoff.save);
    handoff.key(platform::Enter);
    launches.erase({beforeHandoff.save});
    const auto afterHandoff=launches.create("After handoff","71");
    if(afterHandoff.save!=beforeHandoff.save||handoff.lockedSelection())
        throw std::runtime_error("Picker-to-game handoff accepted a replacement created after Enter");
    handoff.key(platform::Enter);
    auto guarded=handoff.lockedSelection();
    if(!guarded||guarded->save!=afterHandoff.save||!guarded->lock)
        throw std::runtime_error("Picker did not return the owning launch lock for the reviewed expedition");
    bool excluded=false;
    try{SaveLock second(guarded->save);}catch(const std::runtime_error&){excluded=true;}
    if(!excluded)throw std::runtime_error("Second world session entered during picker-to-game handoff");
    guarded.reset();
    SaveLock released(afterHandoff.save);
    std::cout<<"PASS picker hands off the verified selection with exclusive save ownership.\n";
    const auto interruptedBase=cleanup.folder/"interrupted"/"world.save";
    const auto interrupted=interruptedBase.parent_path()/"worlds"/"1";
    const auto seedOnly=interrupted.parent_path()/"2";
    fs::create_directories(interrupted);fs::create_directories(seedOnly);
    std::ofstream(interrupted/"name.part")<<"Interrupted expedition\n";
    std::ofstream(interrupted/"seed.txt")<<"5231\n";
    std::ofstream(seedOnly/"seed.txt")<<"601\n";
    WorldLibrary interruptedLibrary(interruptedBase);
    const auto unfinished=interruptedLibrary.list();
    if(unfinished.size()!=2||unfinished[0].name!="Interrupted expedition"||
       unfinished[0].launchIssue!=WorldLaunchIssue::Registration||
       unfinished[1].launchIssue!=WorldLaunchIssue::Registration)
        throw std::runtime_error("Interrupted world creation still consumes a hidden slot");
    WorldPicker incompletePicker(renderer,interruptedBase,unfinished[0].save);
    incompletePicker.key(platform::Enter);
    if(incompletePicker.selection()||!fs::exists(interrupted/"name.part")||
       !fs::exists(interrupted/"seed.txt")||fs::exists(unfinished[0].save))
        throw std::runtime_error("Picker changed or launched an uncommitted registration");
    incompletePicker.key(ForwardDelete);
    incompletePicker.key(platform::Escape);
    if(interruptedLibrary.list().size()!=2)
        throw std::runtime_error("Canceling the cleanup removed an interrupted registration");
    incompletePicker.key(ForwardDelete);
    incompletePicker.key(platform::Enter);
    const auto restoredCapacity=interruptedLibrary.create("Reclaimed world","481");
    if(restoredCapacity.save!=unfinished[0].save||!fs::exists(seedOnly/"seed.txt")||
       fs::exists(interrupted/"name.part"))
        throw std::runtime_error("Explicit cleanup did not reclaim only its selected slot");
    std::cout<<"PASS interrupted registrations remain visible and are never started as worlds.\n";






    std::cout<<"Verified world deletion, ESC cancellation, Desktop click-to-exit at two DPIs and smooth menu IK.\n";
}

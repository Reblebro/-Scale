#pragma once
#include "natural-world.hpp"
#include "lifebloom-progression.hpp"
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace threads {
enum class Place { Ridge, Shore, Camp, Sounding, Glade, Notch, TideDesk, Refuge, Crown };
enum class Way { Walk, Recover, Small, Operate };
struct Leg { Place place; Way way; std::string_view objective; bool normalSize{}; };
struct Story {
    std::string_view name, hook, close;
    std::array<Leg,3> legs;
    int count, reward;
};
inline constexpr std::array stories{
    Story{"The Long Signal","The last keeper left two stations tuned to the same signal.",
        "The warning was for the people inland. Now it can reach them again.",
        {{{Place::Ridge,Way::Operate,"Aim at the Windwatch relay and bring it online."},
          {Place::Shore,Way::Operate,"Tune the receiver at the Shore Station."},
          {Place::Camp,Way::Operate,"Raise the warning beacon at Base Camp."}}},3,18},
    Story{"Where the Tide Keeps It","The survey skiff vanished with its tide recorder still aboard.",
        "The skiff sent one last warning. The recovered tide log can guide the next crew.",
        {{{Place::Sounding,Way::Recover,"Dive to the Echo Wreck and recover the tide recorder."},
          {Place::Shore,Way::Walk,"Surface and reach the Shore Station on foot."},
          {Place::TideDesk,Way::Operate,"File the tide recorder at the chart desk in Base Camp."}}},3,18},
    Story{"The Small Road","The old trail didn't vanish. It goes where full-size feet never look.",
        "Two scales, one map. Now you know how the old trail stays hidden.",
        {{{Place::Glade,Way::Walk,"Find the old trail marker in Needle Glade."},
          {Place::Notch,Way::Small,"Shrink, follow the copper trail nails, and read the Stone Notch rubbing."},
          {Place::Glade,Way::Walk,"Return to the trail marker at normal scale to finish the survey.",true}}},3,18},
    Story{"A Light for the Lost","A shuttered wayside lantern. Its keeper left for Glass Crown and never came back.",
        "The lantern burns again. If anyone is still walking these hills, they have a light to steer by.",
        {{{Place::Refuge,Way::Walk,"Find the shuttered lantern at Cedar Refuge."},
          {Place::Crown,Way::Operate,"Recover the keeper's lens from the Glass Crown cairn."},
          {Place::Refuge,Way::Operate,"Fit the lens into the lantern at Cedar Refuge."}}},3,24}
};
inline constexpr int Count=static_cast<int>(stories.size());
inline constexpr std::array<std::string_view,9> placeNames={
    "Windwatch Ridge","Shore Station","Base Camp","Echo Wreck","Needle Glade","Stone Notch","Camp Chart Desk","Cedar Refuge","Glass Crown"};
struct Sites {
    std::array<Vec,9> point{};
    bool coast{},refuge{};
    double wreckBed{};
    Vec at(Place p) const {return point[static_cast<std::size_t>(p)];}
};

inline Vec warningPost(const Sites& s){return s.at(Place::Camp)+Vec{3,0,0};}
inline Vec objectivePoint(const Sites& s,const Leg& leg){
    return leg.place==Place::Camp&&leg.way==Way::Operate?warningPost(s):s.at(leg.place);
}

namespace detail {
inline constexpr double CoastSurface=24., RecorderDepth=22.15;
inline constexpr std::array<Vec,4> FootingOffsets{Vec{1,0,0},Vec{-1,0,0},Vec{0,0,1},Vec{0,0,-1}};
template<class Height> bool recorderVoxelWet(double x,double z,const Height& height){
    const double tileX=std::floor(x),tileZ=std::floor(z);
    const double waterCellBottom=std::floor(RecorderDepth);
    if(RecorderDepth>=CoastSurface)return false;
    for(int dz=0;dz<=1;++dz)for(int dx=0;dx<=1;++dx)
        if(height(tileX+dx,tileZ+dz)>waterCellBottom)return false;
    return true;
}
template<class Height> bool firmGround(Vec p,const Height& height,double step){
    for(const auto d:FootingOffsets)
        if(std::abs(height(p.x+d.x,p.z+d.z)-p.y)>step)return false;
    return true;
}
// Scout just the already-generated forest model, never stream chunks or
// mutate terrain. The scan asks about a handful of best sites, often in the
// same tile, so evaluate each tile's deterministic trees at most once.
class TimberAt {
    std::uint64_t seed;
    std::map<std::pair<int,int>,std::vector<natural::ForestTree>> tiles;
public:
    explicit TimberAt(std::uint64_t s):seed(s){}
    bool blocks(Vec point){
        const auto cell=floorCell(point);
        const auto tile=std::pair{divFloor(cell.x,32),divFloor(cell.z,32)};
        auto [entry,first]=tiles.try_emplace(tile);
        if(first)entry->second=natural::treesNearTile(tile.first,tile.second,seed);
        const double y=natural::surfaceHeight(cell.x+.5,cell.z+.5,seed);
        for(const auto& tree:entry->second)
            if(natural::treeMatter(tree,cell.x,cell.y,cell.z)==2||
               natural::rootMatter(tree,cell.x,cell.y,cell.z,y))return true;
        return false;
    }
};
struct CoastPair {Vec wreck,station;double bed{};};
template<class Height,class Clear>
std::optional<CoastPair> findCoast(const Height& height,const Clear& cabinetClear){
    // A nearby basin with no usable landing must not hide a second basin.
    // The original fast path scans once; only retry on a failed pairing, and
    // skip close neighbours of a basin already examined.
    constexpr int Attempts=3;
    std::array<Vec,Attempts> rejected{};
    for(int attempt=0;attempt<Attempts;++attempt){
        double best=1e30;
        Vec wet{};
        double bottom=0.;
        for(int z=-768;z<=768;z+=12)for(int x=-768;x<=768;x+=12){
            const double px=x+.5,pz=z+.5;
            const double d=px*px+(pz+7)*(pz+7);
            if(d>=best||d<50.*50.)continue;
            bool nearby=false;
            for(int i=0;i<attempt;++i){
                const double dx=px-rejected[i].x,dz=pz-rejected[i].z;
                if(dx*dx+dz*dz<32.*32.){nearby=true;break;}
            }
            if(nearby)continue;
            const double bed=height(px,pz);
            if(bed<17.5||bed>21.45||!recorderVoxelWet(px,pz,height))continue;
            if(height(px+2,pz)>22.||height(px-2,pz)>22.||
               height(px,pz+2)>22.||height(px,pz-2)>22.)continue;
            best=d;wet={px,RecorderDepth,pz};bottom=bed;
        }
        if(best==1e30)return {};
        double coastDist=1e30;
        Vec shore{};
        for(int dz=-100;dz<=100;dz+=2)for(int dx=-100;dx<=100;dx+=2){
            const double d=double(dx*dx+dz*dz);
            if(d>=coastDist||d<20.)continue;
            const double x=wet.x+dx,z=wet.z+dz;
            const Vec p{x,height(x,z),z};
            if(p.y<24.65||p.y>27.0||std::abs(height(x+1,z)-height(x-1,z))>1.6||
               std::abs(height(x,z+1)-height(x,z-1))>1.6||
               !firmGround(p,height,.95)||!cabinetClear(p))continue;
            coastDist=d;shore=p;
        }
        if(coastDist<1e30)return CoastPair{wet,shore,bottom};
        rejected[attempt]=wet;
    }
    return {};
}

}


inline Sites layout(std::uint64_t seed) {
    const auto height=[&](double x,double z){return natural::surfaceHeight(x,z,seed);};
    const auto ground=[&](double x,double z){return Vec{x,height(x,z),z};};
    // The inner approach is predictable, but the trail's side and distances
    // vary with the seed. Neither landmarks nor quest state modify terrain.
    const auto h=natural::hash(0,0,seed,0x78f14u);
    const double side=h&1?1.:-1.;
    Sites s;
    detail::TimberAt timber(seed);
    const auto cabinetClear=[&](Vec p){return !timber.blocks(p+Vec{0,1.05,0});};
    s.point[2]=ground(.5,-7.);
    s.point[6]=ground(-2.5,-7.);
    s.point[0]=ground(side*(48.+(h>>2)%17)+.5,-42.5-(h>>8)%15);
    s.point[4]=ground(-side*(13.+(h>>16)%5)+.5,10.5+(h>>21)%6);
    s.point[5]=ground(s.point[4].x-side*(5.5+(h>>25)%4),s.point[4].z+3.5);
    // A roof height can be walkable and still have a buttress covering the
    // little brass plate. Keep the original trail unless its end is blocked,
    // then shift it by the shortest firm, dry offset within three metres.
    if(timber.blocks(s.point[5]+Vec{0,.145,0})){
        const Vec preferred=s.point[5];
        double best=10.;
        for(int dz=-3;dz<=3;++dz)for(int dx=-3;dx<=3;++dx){
            const double d=double(dx*dx+dz*dz);
            if(d>=best||d>9.||d==0.)continue;
            const auto p=ground(preferred.x+dx,preferred.z+dz);
            if(p.y<=25.||!detail::firmGround(p,height,.25)||timber.blocks(p+Vec{0,.145,0}))continue;
            best=d;s.point[5]=p;
        }
    }
    // Pick firm, dry ground for controls, including a fallback inland
    // receiver. The selection is stable across streams and save loads.
    const auto station=[&](Vec preferred){
        Vec chosen=preferred;
        double best=1e30;
        for(int dz=-18;dz<=18;++dz)for(int dx=-18;dx<=18;++dx){
            const double d=double(dx*dx+dz*dz);
            if(d>=best)continue;
            const auto p=ground(preferred.x+dx,preferred.z+dz);
            if(p.y<24.8)continue;
            if(detail::firmGround(p,height,.65)&&cabinetClear(p)){chosen=p;best=d;}
        }
        return chosen;
    };
    s.point[0]=station(s.point[0]);
    s.point[1]=station(ground(side*49.5,27.5)); // inland fallback
    // Place this independent land route on the opposite side from the
    // Windwatch relay. No authored voxels, extra streaming or terrain edits.
    const auto safe=[&](Vec p){
        if(p.y<25.25||!detail::firmGround(p,height,.58))return false;
        for(Vec d:{Vec{},Vec{2,0,0},Vec{-2,0,0},Vec{0,0,2},Vec{0,0,-2}}){
            const Vec g=ground(p.x+d.x,p.z+d.z);
            if(g.y<24.8||std::abs(g.y-p.y)>1.05||!cabinetClear(g))return false;
        }
        return true;
    };
    const auto landmark=[&](Vec preferred)->std::optional<Vec>{
        // Check closest offsets first, so ordinary seeds cost a short scan.
        for(int ring=0;ring<=14;++ring)
            for(int dz=-ring;dz<=ring;++dz)for(int dx=-ring;dx<=ring;++dx){
                if(std::max(std::abs(dx),std::abs(dz))!=ring)continue;
                const Vec p=ground(preferred.x+dx,preferred.z+dz);
                if(safe(p))return p;
            }
        return {};
    };
    const auto landSeed=natural::hash(0,0,seed,0x71c4fu);
    const auto refuge=landmark(ground(-side*(27.5+(landSeed>>3)%5),-19.5));
    const auto crown=landmark(ground(-side*(51.5+(landSeed>>14)%8),-45.5));
    if(refuge&&crown&&std::hypot(refuge->x-crown->x,refuge->z-crown->z)>=16.){
        s.refuge=true;
        s.point[std::size_t(Place::Refuge)]=*refuge;
        s.point[std::size_t(Place::Crown)]=*crown;
    }
    if(const auto coast=detail::findCoast(height,cabinetClear)){
        s.coast=true;
        s.point[3]=coast->wreck;
        s.point[1]=coast->station;
        s.wreckBed=coast->bed;
    }
    return s;
}
struct Progress {
    std::array<int,Count> stage{};
    unsigned paid{};
    int tracking=-1;
    bool tideLogFiled() const {return stage[1]==stories[1].count;}
    bool warningRaised() const {return stage[0]==stories[0].count;}
    // Completion isn't the same thing as cashing the reward receipt. A
    // workshop purchase can make room for a pending payout in a full wallet.
    bool anyComplete() const {
        for(int id=0;id<Count;++id)
            if(stage[id]==stories[id].count)return true;
        return false;
    }
    bool claimed(int id) const {return id>=0&&id<Count&&(paid&(1u<<unsigned(id)))!=0;}
    void clearFinishedPin(){
        if(tracking>=0&&tracking<Count&&stage[tracking]==stories[tracking].count)tracking=-1;
    }
};
struct Contact {
    Vec feet;
    double size=1.;
    bool surface{},grounded{},diving{},flying{};
};
struct Update { unsigned moved{},paid{}; };
inline bool qualifies(const Leg& leg,Vec p,const Contact& c) {
    if(!c.surface||c.flying||!std::isfinite(c.feet.x)||!std::isfinite(c.feet.y)||
       !std::isfinite(c.feet.z)||!std::isfinite(c.size)||c.size<=0.||
       !std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return false;
    if(leg.normalSize&&c.size!=1.)return false;
    const double distance=std::hypot(c.feet.x-p.x,c.feet.z-p.z);
    if(leg.way==Way::Recover)return c.diving&&c.size>.25&&distance<=3.0&&c.feet.y>=p.y-2.3&&c.feet.y<=p.y+.75;
    if(!c.grounded||c.diving||std::abs(c.feet.y-p.y)>2.6)return false;
    if(leg.way==Way::Small)return distance<=2.0&&c.size<=.25&&c.size>=.015625;
    return distance<=(leg.place==Place::Camp?5.5:3.75)&&c.size>.25;
}
inline std::optional<Place> signalStation(const Progress& p){
    const int step=p.stage[0];
    if(step<0||step>=stories[0].count)return {};
    const auto& leg=stories[0].legs[step];
    return leg.way==Way::Operate?std::optional{leg.place}:std::nullopt;
}
inline Update observe(Progress& p,const Sites& sites,const Contact& c,lifebloom::Progression& wallet,
                      std::optional<Place> operated={}) {
    Update result;
    if(!c.surface||c.flying)return result;
    for(int id=0;id<Count;++id){
        const bool hasSite=id==3?sites.refuge:id!=1||sites.coast;
        const auto& story=stories[id];
        auto& step=p.stage[id];
        if(step<0||step>story.count)continue;
        if(step<story.count&&hasSite){
            const auto& leg=story.legs[step];
            const bool interaction=leg.way==Way::Operate || leg.way==Way::Recover || leg.way==Way::Small;
            const bool trigger=interaction?operated==leg.place:!operated;
            if(trigger&&qualifies(leg,objectivePoint(sites,leg),c)){++step;result.moved|=1u<<unsigned(id);}
        }
        if((!operated||(result.moved&(1u<<unsigned(id))))&&step==story.count&&!p.claimed(id)&&wallet.earn(story.reward)){
            p.paid|=1u<<unsigned(id);result.paid|=1u<<unsigned(id);
        }
    }
    p.clearFinishedPin();
    return result;
}
inline void write(std::ostream& out,const Progress& p) {
    const bool extended=p.stage[3]!=0||p.claimed(3)||p.tracking==3;
    out<<"world_threads "<<(extended?2:1)<<" "<<p.tracking<<" "<<p.paid;
    for(int i=0;i<(extended?Count:3);++i)out<<" "<<p.stage[i];
    out<<"\n";
}
inline bool read(std::istream& in,Progress& p) {
    Progress next;
    int version;
    if(!(in>>version>>next.tracking>>next.paid)||(version!=1&&version!=2))return false;
    const int count=version==1?3:Count;
    if(next.tracking< -1||next.tracking>=count||next.paid>=(1u<<count))return false;
    for(int i=0;i<count;++i){
        if(!(in>>next.stage[i])||next.stage[i]<0||next.stage[i]>stories[i].count||
           (next.claimed(i)&&next.stage[i]!=stories[i].count))return false;
    }
    std::string surplus;
    if(in>>surplus)return false;
    next.clearFinishedPin();
    p=next;return true;
}
} // namespace threads

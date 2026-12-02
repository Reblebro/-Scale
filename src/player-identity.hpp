#pragma once
#include <algorithm>
#include <cstdint>
#include <istream>
#include <ostream>
#include <filesystem>
#include <fstream>
#include <string>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#undef near
#undef far
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace identity {
// Stable slot IDs. Bit zero is always unlocked. All cosmetics are visual only.
enum Slot { Sleeve, Gloves, SlotCount };
struct Wardrobe {
    unsigned unlocked[SlotCount]{1,1};
    int equipped[SlotCount]{};
    bool owns(int slot,int variant) const {
        return slot>=0 && slot<SlotCount && variant>=0 && variant<2 &&
            (unlocked[slot] & (1u<<variant));
    }
    bool equip(int slot,int variant){
        if(!owns(slot,variant))return false;
        equipped[slot]=variant;return true;
    }
    bool unlock(int slot,int variant){
        if(slot<0 || slot>=SlotCount || variant<0 || variant>=2)return false;
        unlocked[slot]|=1u<<variant;return equip(slot,variant);
    }
    int mesh() const {
        return (owns(Sleeve,equipped[Sleeve])?equipped[Sleeve]:0)+
            2*(owns(Gloves,equipped[Gloves])?equipped[Gloves]:0);
    }
    bool same(const Wardrobe& other) const {
        for(int i=0;i<SlotCount;i++)
            if(unlocked[i]!=other.unlocked[i] || equipped[i]!=other.equipped[i])return false;
        return true;
    }
    void write(std::ostream& out) const {
        out<<"wardrobe1 "<<unlocked[0]<<" "<<unlocked[1]<<" "<<equipped[0]<<" "<<equipped[1]<<"\n";
    }
    bool read(std::istream& in){
        unsigned a,b;int c,d;
        if(!(in>>a>>b>>c>>d) || a>3 || b>3)return false;
        in>>std::ws;
        if(!in.eof())return false;
        unlocked[0]=(a&3u)|1u;unlocked[1]=(b&3u)|1u;
        equipped[0]=owns(0,c)?c:0;equipped[1]=owns(1,d)?d:0;return true;
    }
    void inheritUnlocks(const Wardrobe& other){
        for(int i=0;i<SlotCount;i++)unlocked[i]|=other.unlocked[i]&3u;
    }
};
inline std::filesystem::path profile(const std::filesystem::path& save){
    // Explicit custom save filenames retain their local wardrobe only; the
    // registered world library shares its character profile.
    if(save.empty() || save.filename()!="world.save")return {};
    auto root=save.parent_path();
    if(root.parent_path().filename()=="worlds")root=root.parent_path().parent_path();
    return root/"character.wardrobe";
}
// The registered worlds have distinct world locks, but share one profile.
// Serialize its complete read/merge/replace transaction. The OS releases
 // the lock on process exit; the empty lock file deliberately remains.
class ProfileLock {
#ifdef _WIN32
    HANDLE handle=INVALID_HANDLE_VALUE;
#else
    int descriptor=-1;
#endif
public:
    explicit ProfileLock(const std::filesystem::path& profilePath){
        auto path=profilePath;path+=".lock";
#ifdef _WIN32
        handle=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(handle!=INVALID_HANDLE_VALUE){
            BY_HANDLE_FILE_INFORMATION info{};
            if(!GetFileInformationByHandle(handle,&info) ||
               (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))){
                CloseHandle(handle);handle=INVALID_HANDLE_VALUE;
            }
        }
#else
        descriptor=::open(path.c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
        if(descriptor>=0){
            struct stat info{};
            if(::fstat(descriptor,&info)<0 || !S_ISREG(info.st_mode) ||
               ::flock(descriptor,LOCK_EX|LOCK_NB)<0){
                ::close(descriptor);descriptor=-1;
            }
        }
#endif
    }
    ProfileLock(const ProfileLock&)=delete;
    ProfileLock& operator=(const ProfileLock&)=delete;
    ~ProfileLock(){
#ifdef _WIN32
        if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);
#else
        if(descriptor>=0)::close(descriptor);
#endif
    }
    bool acquired() const noexcept {
#ifdef _WIN32
        return handle!=INVALID_HANDLE_VALUE;
#else
        return descriptor>=0;
#endif
    }
};
// No truncation of a pre-existing path. A stale regular temporary file is
// unlinked only while the profile lock is held; symlinks are refused.
inline bool writePending(const std::filesystem::path& pending,const std::string& data){
    std::error_code error;
    const auto status=std::filesystem::symlink_status(pending,error);
    if(error && error!=std::errc::no_such_file_or_directory)return false;
    if(std::filesystem::exists(status)){
        if(!std::filesystem::is_regular_file(status))return false;
        if(!std::filesystem::remove(pending,error) || error)return false;
    }
    bool ok=false;
#ifdef _WIN32
    const auto file=CreateFileW(pending.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    ok=WriteFile(file,data.data(),static_cast<DWORD>(data.size()),&written,nullptr) &&
        written==data.size() && FlushFileBuffers(file);
    if(!CloseHandle(file))ok=false;
#else
    const int file=::open(pending.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
    if(file<0)return false;
    std::size_t offset=0;
    while(offset<data.size()){
        const auto n=::write(file,data.data()+offset,data.size()-offset);
        if(n<0 && errno==EINTR)continue;
        if(n<=0)break;
        offset+=static_cast<std::size_t>(n);
    }
    ok=offset==data.size() && ::fsync(file)==0;
    if(::close(file)<0)ok=false;
#endif
    if(!ok){error.clear();std::filesystem::remove(pending,error);}
    return ok;
}
inline bool loadProfile(const std::filesystem::path& path,Wardrobe& state){
    if(path.empty())return false;
    std::error_code error;
    if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(path,error)) || error)return false;
    std::ifstream in(path);std::string key;Wardrobe next;
    if(!(in>>key) || key!="wardrobe1" || !next.read(in))return false;
    // A world commit can succeed immediately before an interrupted profile
    // commit. Preserve the newly purchased equipment in that world; existing
    // globally known slots still follow the shared character's selection.
    for(int slot=0;slot<SlotCount;++slot){
        const int variant=state.equipped[slot];
        if(state.owns(slot,variant) && !next.owns(slot,variant))
            next.unlock(slot,variant);
    }
    next.inheritUnlocks(state);state=next;return true;
}
inline bool saveProfile(const std::filesystem::path& path,Wardrobe state){
    if(path.empty())return true;
    const ProfileLock lock(path);
    if(!lock.acquired())return false; // campaign has already retained its wardrobe
    std::error_code error;
    const auto original=std::filesystem::symlink_status(path,error);
    if(error && error!=std::errc::no_such_file_or_directory)return false;
    const bool present=std::filesystem::exists(original);
    // Fail closed for unreadable, malformed, newer-schema or nonregular
    // profiles. The campaign save already retains the local wardrobe.
    if(present && !std::filesystem::is_regular_file(original))return false;
    Wardrobe previous;
    if(present){
        if(!loadProfile(path,previous))return false;
        state.inheritUnlocks(previous);
        // World autosaves run every seven seconds. Unchanged appearance
        // must not generate another profile write or replace the file.
        if(state.same(previous))return true;
    }
    auto pending=path;pending+=".tmp";
    std::ostringstream out;state.write(out);
    if(!writePending(pending,out.str()))return false;
    error.clear();std::filesystem::rename(pending,path,error);
    if(error){std::error_code cleanup;std::filesystem::remove(pending,cleanup);return false;}
    return true;
}
// Fixed-resource exchange: whole blocks only, checked before any mutation.
inline bool exchange(std::int64_t& source,std::int64_t& target,std::int64_t cost,std::int64_t reward,std::int64_t cap){
    if(&source==&target || cost<=0 || reward<=0 || cap<reward || source<cost || target<0 || target>cap-reward)return false;
    source-=cost;target+=reward;return true;
}
}

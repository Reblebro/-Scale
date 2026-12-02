#include "../src/player-identity.hpp"
#include <cassert>
#include <iostream>
#include <limits>
#include <sstream>
#include <chrono>
#include <iterator>
#ifndef _WIN32
#include <sys/wait.h>
#endif
#ifdef _WIN32
// Start a second native process, not another handle in this process.
// ExitProcess deliberately bypasses stack unwinding of ProfileLock.
static DWORD childLock(const std::filesystem::path& path){
    wchar_t image[32768]{};
    const DWORD length=GetModuleFileNameW(nullptr,image,32768);
    assert(length>0 && length<32768);
    std::wstring command=L"\""+std::wstring(image,length)+L"\" --lock-child \""+
        path.wstring()+L"\"";
    STARTUPINFOW startup{};startup.cb=sizeof(startup);
    PROCESS_INFORMATION process{};
    assert(CreateProcessW(image,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
        nullptr,nullptr,&startup,&process));
    const auto waited=WaitForSingleObject(process.hProcess,15000);
    if(waited!=WAIT_OBJECT_0){
        TerminateProcess(process.hProcess,99);
        WaitForSingleObject(process.hProcess,15000);
    }
    DWORD code=99;
    const bool reported=GetExitCodeProcess(process.hProcess,&code)!=0;
    CloseHandle(process.hThread);CloseHandle(process.hProcess);
    assert(waited==WAIT_OBJECT_0 && reported);
    return code;
}
int wmain(int argc,wchar_t** argv){
    if(argc==3 && std::wstring(argv[1])==L"--lock-child"){
        identity::ProfileLock held(argv[2]);
        ExitProcess(held.acquired()?0:1);
    }
#else
int main(int argc,char** argv){
#endif
    assert(argc==2);
    using namespace identity;
    Wardrobe w;
    assert(w.mesh()==0 && !w.equip(Sleeve,1));
    assert(!w.unlock(-1,1) && !w.unlock(Gloves,2));
    assert(w.unlock(Sleeve,1) && w.mesh()==1);
    assert(w.unlock(Gloves,1) && w.mesh()==3);
    assert(w.equip(Sleeve,0) && w.mesh()==2);
    std::ostringstream out;w.write(out);
    std::istringstream in(out.str());std::string key;in>>key;
    Wardrobe restored;assert(key=="wardrobe1" && restored.read(in));
    assert(restored.mesh()==2 && restored.owns(Sleeve,1));
    std::istringstream malformed("4294967295 1 0 0");
    assert(!restored.read(malformed) && restored.mesh()==2);
    std::istringstream trailing("3 3 1 1 unexpected");
    assert(!restored.read(trailing) && restored.mesh()==2);
    auto broken=restored;broken.equipped[Sleeve]=99;broken.equipped[Gloves]=-1;
    assert(broken.mesh()==0);
    std::istringstream invalid("1 1 1 7");
    assert(restored.read(invalid) && restored.mesh()==0);
    const std::filesystem::path root=argv[1];
    std::filesystem::create_directories(root/"worlds"/"world-1");
    auto a=profile(root/"world.save");
    auto b=profile(root/"worlds"/"world-1"/"world.save");
    assert(a==b && profile({}).empty() && profile(root/"custom.save").empty());
    assert(saveProfile(a,w));
    const auto sentinel=std::filesystem::file_time_type::clock::now()-std::chrono::hours(2);
    std::filesystem::last_write_time(a,sentinel);
    const auto before=std::filesystem::last_write_time(a);
    for(int i=0;i<1000;i++)assert(saveProfile(a,w));
    assert(std::filesystem::last_write_time(a)==before);
    assert(!std::filesystem::exists(a.string()+".tmp"));
    Wardrobe other;assert(loadProfile(b,other));
    assert(other.mesh()==2 && other.owns(Sleeve,1) && other.owns(Gloves,1));
    assert(other.equip(Gloves,0) && saveProfile(b,other));
    Wardrobe reopened;assert(loadProfile(a,reopened) && reopened.mesh()==0);
    assert(reopened.owns(Gloves,1) && reopened.owns(Sleeve,1));
    // Simulate campaign commit succeeding before profile publication.
    const auto interrupted=root/"interrupted.wardrobe";
    Wardrobe oldGlobal;assert(saveProfile(interrupted,oldGlobal));
    Wardrobe committedWorld;assert(committedWorld.unlock(Sleeve,1));
    assert(loadProfile(interrupted,committedWorld));
    assert(committedWorld.owns(Sleeve,1) && committedWorld.mesh()==1);
    // Newer or corrupt records must remain byte-for-byte intact.
    const auto unreadable=root/"unknown.wardrobe";
    const auto bytes=[&](const std::filesystem::path& path){
        std::ifstream stream(path,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(stream),{});
    };
    for(const std::string original:{"wardrobe2 7 7 2 2\n","wardrobe1 3 3 truncated\n","wardrobe1 3 3 1 1 extra\n"}){
        {std::ofstream stream(unreadable,std::ios::binary|std::ios::trunc);stream<<original;}
        Wardrobe local=w;
        assert(!loadProfile(unreadable,local) && local.same(w));
        assert(!saveProfile(unreadable,local));
        assert(bytes(unreadable)==original);
        assert(!std::filesystem::exists(unreadable.string()+".tmp"));
    }
    const auto nonregular=root/"directory.wardrobe";
    std::filesystem::create_directory(nonregular);
    assert(!saveProfile(nonregular,w) && std::filesystem::is_directory(nonregular));
    // Distinct campaigns share one profile. An active writer may not be
    // bypassed by a second writer. Failed sync must leave all bytes intact.
    const auto concurrent=root/"concurrent.wardrobe";
    Wardrobe left,right;assert(left.unlock(Sleeve,1) && right.unlock(Gloves,1));
    assert(saveProfile(concurrent,left));
    const auto committed=bytes(concurrent);
    {
        ProfileLock held(concurrent);assert(held.acquired());
        ProfileLock contender(concurrent);assert(!contender.acquired());
        assert(!saveProfile(concurrent,right) && bytes(concurrent)==committed);
#ifndef _WIN32
        const auto child=::fork();assert(child>=0);
        if(child==0)::_exit(saveProfile(concurrent,right)?1:0);
        int status=0;assert(::waitpid(child,&status,0)==child);
        assert(WIFEXITED(status) && WEXITSTATUS(status)==0);
#else
        assert(childLock(concurrent)==1);
#endif
    }
    assert(saveProfile(concurrent,right));
    Wardrobe combined;assert(loadProfile(concurrent,combined));
    assert(combined.owns(Sleeve,1) && combined.owns(Gloves,1));
    // Abrupt exit must release an OS lock, without deleting its stable file.
    const auto abandoned=root/"abandoned.wardrobe";
#ifndef _WIN32
    const auto child=::fork();assert(child>=0);
    if(child==0){ProfileLock held(abandoned);::_exit(held.acquired()?0:1);}
    int status=0;assert(::waitpid(child,&status,0)==child);
    assert(WIFEXITED(status) && WEXITSTATUS(status)==0);
#else
    assert(childLock(abandoned)==0);
#endif
    assert(saveProfile(abandoned,w));
    // A stale ordinary pending file must not be truncated in place, even
    // when it is a hard link to another document. NTFS and Linux support this.
    const auto protectedFile=root/"protected-data";
    {std::ofstream stream(protectedFile,std::ios::binary);stream<<"protected bytes";}
    const auto pendingProfile=root/"pending.wardrobe";
    const auto pendingPath=std::filesystem::path(pendingProfile.native()+std::filesystem::path(".tmp").native());
    std::filesystem::create_hard_link(protectedFile,pendingPath);
    assert(saveProfile(pendingProfile,w) && bytes(protectedFile)=="protected bytes");
    assert(!std::filesystem::exists(pendingPath));
    Wardrobe recovered;assert(loadProfile(pendingProfile,recovered) && recovered.same(w));
#ifndef _WIN32
    // Reproduction on the old implementation clobbered the unrelated file.
    const auto unrelated=root/"unrelated-data";
    {std::ofstream stream(unrelated,std::ios::binary);stream<<"preserve me";}
    const auto unsafe=root/"unsafe.wardrobe";
    const auto temp=std::filesystem::path(unsafe.string()+".tmp");
    std::filesystem::create_symlink(unrelated,temp);
    assert(!saveProfile(unsafe,w) && bytes(unrelated)=="preserve me");
    assert(!std::filesystem::exists(unsafe) && std::filesystem::is_symlink(temp));
    std::filesystem::remove(temp);
    std::filesystem::create_hard_link(unrelated,temp);
    assert(saveProfile(unsafe,w) && bytes(unrelated)=="preserve me");
    const auto alias=root/"alias.wardrobe";
    std::filesystem::create_symlink(unrelated,alias);
    Wardrobe untouched=w;
    assert(!loadProfile(alias,untouched) && untouched.same(w));
    assert(!saveProfile(alias,w) && bytes(unrelated)=="preserve me");
#endif
    constexpr std::int64_t cap=999999;
    std::int64_t timber=20000,copper=0;
    for(int i=0;i<1000;i++)assert(exchange(timber,copper,20,1,cap));
    assert(timber==0 && copper==1000);
    assert(!exchange(timber,copper,20,1,cap) && copper==1000);
    timber=20;copper=cap;
    assert(!exchange(timber,copper,20,1,cap) && timber==20 && copper==cap);
    assert(!exchange(timber,timber,1,1,cap) && timber==20);
    assert(!exchange(timber,copper,0,1,cap));
    std::cout<<"PASS wardrobe slots, invalid saves, cross-world profile, 1000 unchanged autosaves, interrupted profile recovery, unknown profile preservation, profile lock contention and safe publication, 1000 resource exchanges, insufficient stock and inventory cap\n";
}

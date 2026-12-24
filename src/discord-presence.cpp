#include "discord-presence.hpp"
#include <algorithm>
#include <cstdlib>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif
namespace scale::net {
namespace {
constexpr std::size_t BufferLimit=(MaxDiscordFrame+8)*4;
uint32_t little(const Bytes& b,unsigned at){
    uint32_t n=0;for(unsigned i=0;i<4;++i)n|=uint32_t(b[at+i])<<(8*i);return n;
}
}
bool DiscordRpc::enqueue(uint32_t code,std::string_view message){
    if(!active())return false;
    auto b=discordFrame(code,message);
    if(b.empty()||b.size()>BufferLimit-output_.size())return false;
    output_.insert(output_.end(),b.begin(),b.end());return true;
}
bool DiscordRpc::connectEndpoint(const std::string& path){
    if(active()||path.empty())return false;
#ifdef _WIN32
    if(!path.starts_with("\\\\.\\pipe\\discord-ipc-"))return false;
    HANDLE h=CreateFileA(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD mode=PIPE_READMODE_BYTE|PIPE_NOWAIT;
    if(!SetNamedPipeHandleState(h,&mode,nullptr,nullptr)){CloseHandle(h);return false;}
    handle_=reinterpret_cast<std::uintptr_t>(h);
#else
    sockaddr_un a{};a.sun_family=AF_UNIX;
    if(path.size()>=sizeof(a.sun_path)||path[0]!='/')return false;
    std::memcpy(a.sun_path,path.c_str(),path.size()+1);
    int s=socket(AF_UNIX,SOCK_STREAM,0);
    if(s<0)return false;
    if(fcntl(s,F_SETFL,O_NONBLOCK)!=0||fcntl(s,F_SETFD,FD_CLOEXEC)!=0||
       connect(s,reinterpret_cast<const sockaddr*>(&a),sizeof(a))!=0){::close(s);return false;}
    handle_=std::uintptr_t(s);
#endif
    if(!enqueue(0,discordHandshake())){close();return false;}
    return true;
}
bool DiscordRpc::connectLocal(){
    if(active())return false;
#ifdef _WIN32
    for(unsigned i=0;i<10;++i)if(connectEndpoint("\\\\.\\pipe\\discord-ipc-"+std::to_string(i)))return true;
#else
    for(const char* key:{"XDG_RUNTIME_DIR","TMPDIR","TMP","TEMP",""}){
        const char* root=*key?std::getenv(key):"/tmp";
        if(!root||!*root)continue;
        for(unsigned i=0;i<10;++i)if(connectEndpoint(std::string(root)+"/discord-ipc-"+std::to_string(i)))return true;
    }
#endif
    return false;
}
void DiscordRpc::close(){
    if(active()){
#ifdef _WIN32
        CloseHandle(reinterpret_cast<HANDLE>(handle_));
#else
        ::close(int(handle_));
#endif
    }
    handle_=~std::uintptr_t(0);input_.clear();output_.clear();joins_.clear();
}
bool DiscordRpc::publish(Invite i,unsigned players,unsigned pid,uint64_t serial){
    auto activity=discordActivity(i,players,pid,serial);
    return !activity.empty()&&enqueue(1,activity);
}
bool DiscordRpc::subscribe(uint64_t serial){
    auto cmd=discordSubscribe(serial);return !cmd.empty()&&enqueue(1,cmd);
}
void DiscordRpc::pump(){
    if(!active())return;
    if(!output_.empty()){
#ifdef _WIN32
        DWORD n=0;
        if(!WriteFile(reinterpret_cast<HANDLE>(handle_),output_.data(),DWORD(output_.size()),&n,nullptr)){
            auto e=GetLastError();if(e!=ERROR_NO_DATA&&e!=ERROR_PIPE_BUSY){close();return;}
        }
#else
        auto n=send(int(handle_),output_.data(),output_.size(),MSG_NOSIGNAL);
        if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR){close();return;}
#endif
        if(n>0)output_.erase(output_.begin(),output_.begin()+n);
    }
    uint8_t buf[4096];
    for(unsigned steps=0;steps<16;++steps){
#ifdef _WIN32
        DWORD available=0,n=0;
        if(!PeekNamedPipe(reinterpret_cast<HANDLE>(handle_),nullptr,0,nullptr,&available,nullptr)){close();return;}
        if(!available)break;
        if(!ReadFile(reinterpret_cast<HANDLE>(handle_),buf,std::min<DWORD>(available,sizeof(buf)),&n,nullptr)){close();return;}
#else
        auto n=recv(int(handle_),buf,sizeof(buf),0);
        if(n<0){if(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR)break;close();return;}
#endif
        if(!n){close();return;}
        if(std::size_t(n)>BufferLimit-input_.size()){close();return;}
        input_.insert(input_.end(),buf,buf+n);
        while(input_.size()>=8){
            auto op=little(input_,0),size=little(input_,4);
            if(op>4||size>MaxDiscordFrame){close();return;}
            if(input_.size()<8+size)break;
            std::string_view payload(reinterpret_cast<const char*>(input_.data()+8),size);
            if(op==2){close();return;}
            if(op==3&&!enqueue(4,payload)){close();return;}
            if(op==1&&joins_.size()<8)if(auto i=parseDiscordJoin(payload))joins_.push_back(*i);
            input_.erase(input_.begin(),input_.begin()+8+size);
        }
    }
}
std::optional<Invite> DiscordRpc::takeJoin(){
    if(joins_.empty())return {};
    auto i=joins_.front();joins_.pop_front();return i;
}
}

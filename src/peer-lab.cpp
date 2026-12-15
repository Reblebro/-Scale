#include "peer-lab.hpp"
#include "platform.hpp"
#include <cerrno>
#include <climits>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <limits>
#include <memory>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

struct SDL_Renderer;
struct PeerRect {int x,y,w,h;};
extern "C" {
 SDL_Renderer* SDL_CreateRenderer(SDL_Window*,int,Uint32);
 void SDL_DestroyRenderer(SDL_Renderer*);
 int SDL_RenderSetLogicalSize(SDL_Renderer*,int,int);
 int SDL_SetRenderDrawColor(SDL_Renderer*,Uint8,Uint8,Uint8,Uint8);
 int SDL_RenderClear(SDL_Renderer*);
 int SDL_RenderFillRect(SDL_Renderer*,const PeerRect*);
 int SDL_RenderDrawLine(SDL_Renderer*,int,int,int,int);
 void SDL_RenderPresent(SDL_Renderer*);
 void SDL_SetWindowTitle(SDL_Window*,const char*);
 void SDL_Delay(Uint32);
}

namespace {
namespace fs=std::filesystem;
using namespace std::chrono_literals;
using scalepeer::State;
using Wall=std::chrono::steady_clock;
struct Snapshot { State state; bool fresh; };
std::optional<Snapshot> readState(const fs::path& path){
 char data[65];std::size_t count=0;bool fresh=false;
#ifdef _WIN32
 HANDLE handle=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                          nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(handle==INVALID_HANDLE_VALUE)return {};
 BY_HANDLE_FILE_INFORMATION info{};
 DWORD n=0;
 bool ok=GetFileType(handle)==FILE_TYPE_DISK&&GetFileInformationByHandle(handle,&info)&&
   !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&
   !info.nFileSizeHigh&&info.nFileSizeLow>0&&info.nFileSizeLow<sizeof data&&
   ReadFile(handle,data,sizeof data,&n,nullptr)&&n==info.nFileSizeLow;
 if(ok){
  FILETIME now{};GetSystemTimeAsFileTime(&now);
  ULARGE_INTEGER a{},b{};a.LowPart=now.dwLowDateTime;a.HighPart=now.dwHighDateTime;
  b.LowPart=info.ftLastWriteTime.dwLowDateTime;b.HighPart=info.ftLastWriteTime.dwHighDateTime;
  fresh=a.QuadPart>=b.QuadPart&&a.QuadPart-b.QuadPart<20000000ull;count=n;
 }
 CloseHandle(handle);
 if(!ok)return {};
#else
 const int fd=open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
 if(fd<0)return {};
 struct stat info{};
 const bool safe=fstat(fd,&info)==0&&S_ISREG(info.st_mode)&&info.st_uid==geteuid()&&
  info.st_size>0&&info.st_size<static_cast<off_t>(sizeof data);
 const auto n=safe?read(fd,data,sizeof data):-1;
 close(fd);
 if(n<=0||n!=info.st_size)return {};
 count=static_cast<std::size_t>(n);
 const auto now=std::time(nullptr);
 fresh=info.st_mtime<=now&&now-info.st_mtime<2;
#endif
 if(auto v=scalepeer::parse(std::string_view(data,count)))return Snapshot{*v,fresh};
 return {};
}
class Bridge {
 fs::path root_,lock_,out_,tmp_,in_;
 bool owned_=false;
 State peer_{};
 uint64_t sequence_=0;
 Wall::time_point seen_{};
public:
 explicit Bridge(const fs::path& root):root_(root),lock_(root/"scale-peer-lab.lock"),
   out_(root/"local.state"),tmp_(lock_/"snapshot"),in_(root/"peer.state"){
  std::error_code e;
  if(!fs::is_directory(fs::symlink_status(root_,e))||e)return;
#ifdef _WIN32
  const DWORD attr=GetFileAttributesW(root_.c_str());
  if(attr==INVALID_FILE_ATTRIBUTES||(attr&FILE_ATTRIBUTE_REPARSE_POINT))return;
#else
  struct stat st{};
  if(lstat(root_.c_str(),&st)!=0||st.st_uid!=geteuid()||(st.st_mode&0077))return;
#endif
  owned_=fs::create_directory(lock_,e)&&!e;
  if(owned_)if(auto old=readState(out_))sequence_=old->state.sequence;
 }
 ~Bridge(){
  if(!owned_)return;
  std::error_code e;
  fs::remove(tmp_,e);fs::remove(lock_,e);
 }
 bool ready()const{return owned_;}
 bool update(State s,Wall::time_point now){
  if(!owned_||sequence_==std::numeric_limits<uint64_t>::max())return false;
  if(auto rec=readState(in_);rec&&rec->fresh&&rec->state.sequence>peer_.sequence){
   peer_=rec->state;seen_=now;
  }
  s.sequence=sequence_+1;
  const auto raw=scalepeer::encode(s);
  if(raw.empty())return false;
#ifdef _WIN32
  HANDLE writer=CreateFileW(tmp_.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(writer==INVALID_HANDLE_VALUE)return false;
  DWORD n=0;
  bool ok=WriteFile(writer,raw.data(),static_cast<DWORD>(raw.size()),&n,nullptr)&&n==raw.size();
  CloseHandle(writer);
  if(ok)ok=MoveFileExW(tmp_.c_str(),out_.c_str(),MOVEFILE_REPLACE_EXISTING);
#else
  const int fd=open(tmp_.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
  if(fd<0)return false;
  const bool wrote=write(fd,raw.data(),raw.size())==static_cast<ssize_t>(raw.size());
  bool ok=close(fd)==0&&wrote;
  if(ok)ok=rename(tmp_.c_str(),out_.c_str())==0;
#endif
  if(!ok){std::error_code e;fs::remove(tmp_,e);return false;}
  ++sequence_;
  return true;
 }
 std::optional<State> peer(Wall::time_point now)const{
  return peer_.sequence&&now-seen_<=1500ms?std::optional<State>(peer_):std::nullopt;
 }
 bool seen()const{return peer_.sequence!=0;}
};

struct Draw {
 SDL_Renderer* r;
 void box(int x,int y,int w,int h,int red,int green,int blue)const{
  SDL_SetRenderDrawColor(r,Uint8(red),Uint8(green),Uint8(blue),255);
  PeerRect a{x,y,w,h};SDL_RenderFillRect(r,&a);
 }
 void line(int x,int y,int a,int b)const{SDL_RenderDrawLine(r,x,y,a,b);}
 int sx(int x)const{return 480+std::clamp(x,-scalepeer::EdgeX,scalepeer::EdgeX)*3/100;}
 int sy(int z)const{return 260+std::clamp(z,-scalepeer::EdgeZ,scalepeer::EdgeZ)*27/1000;}
 void pawn(const State& s,bool self)const{
  const int x=sx(s.x),y=sy(s.z);
  box(x-15,y-15,31,31,self?25:106,self?126:45,self?161:141);
  box(x-9,y-9,19,19,self?99:230,self?232:160,self?248:255);
  if(s.buttons&1)box(x-4,y-4,9,9,252,239,202);
 }
 void frame(const scalepeer::Arena& game,const std::optional<State>& peer,bool io)const{
  SDL_SetRenderDrawColor(r,9,16,27,255);SDL_RenderClear(r);
  box(96,50,768,419,22,35,51);
  SDL_SetRenderDrawColor(r,37,58,78,255);
  for(int x=120;x<=840;x+=30)line(x,52,x,467);
  for(int y=57;y<=460;y+=27)line(99,y,861,y);
  for(int sign : {-1,1}){
   const int x=sx(sign*scalepeer::PadX),y=sy(scalepeer::PadZ);
   const bool pressed=(scalepeer::pad(game.local)==sign&&(game.local.buttons&1))||
    (peer&&scalepeer::pad(*peer)==sign&&(peer->buttons&1));
   box(x-51,y-46,102,92,pressed?92:57,pressed?187:80,pressed?139:113);
   box(x-39,y-35,78,70,pressed?45:31,pressed?115:48,pressed?76:72);
  }
  if(peer)pawn(*peer,false);
  pawn(game.local,true);
  box(118,483,20,20,peer?56:178,peer?191:104,io?100:48);
  box(300,484,360,18,37,58,78);
  box(300,484,int(360*game.charge()),18,62,218,151);
  SDL_RenderPresent(r);
 }
};
}

int runScalePeerLab(const std::filesystem::path& dir,int smokeSide){
 Bridge bridge(dir);
 if(!bridge.ready()){
  std::fprintf(stderr,"!Scale Peer Lab: expected a dedicated, private session directory with no active game lock.\n");
  return 2;
 }
 SDL_SetMainReady();
 if(SDL_Init(platform::InitVideo)!=0){std::fprintf(stderr,"Peer Lab video: %s\n",SDL_GetError());return 3;}
 struct Quit{~Quit(){SDL_Quit();}} quit;
 using Window=std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)>;
 using Renderer=std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)>;
 Window window(SDL_CreateWindow("!Scale | Peer Lab",platform::Center,platform::Center,960,520,
  platform::Resizable|(smokeSide?platform::Hidden:0)),SDL_DestroyWindow);
 if(!window){std::fprintf(stderr,"Peer Lab window: %s\n",SDL_GetError());return 4;}
 Renderer renderer(SDL_CreateRenderer(window.get(),-1,smokeSide?1:6),SDL_DestroyRenderer);
 if(!renderer)renderer.reset(SDL_CreateRenderer(window.get(),-1,1));
 if(!renderer||SDL_RenderSetLogicalSize(renderer.get(),960,520)!=0)return 5;
 Draw draw{renderer.get()};
 scalepeer::Arena game;
 bool focused=true,io=true;
 auto now=Wall::now(),start=now,last=now,nextPoll=now,nextTitle=now;
 std::optional<State> remote;
 std::optional<Wall::time_point> completeAt;
 while(true){
  SDL_Event event{};
  while(SDL_PollEvent(&event)){
   if(event.type==platform::Quit||(event.type==platform::KeyDown&&event.key.keysym.scancode==platform::Escape))return 0;
   if(event.type==platform::Window){
    if(event.window.event==13)focused=false;
    if(event.window.event==12)focused=true;
   }
  }
  now=Wall::now();
  if(now>=nextPoll){io=bridge.update(game.local,now);nextPoll=now+50ms;}
  remote=bridge.peer(now);
  int hx=0,hz=0;bool interact=false;
  if(smokeSide){
   hx=(game.local.x<smokeSide*scalepeer::PadX-180)-(game.local.x>smokeSide*scalepeer::PadX+180);
   hz=(game.local.z<scalepeer::PadZ-180)-(game.local.z>scalepeer::PadZ+180);
   interact=true;
  }else if(focused){
   const auto* key=SDL_GetKeyboardState(nullptr);
   hx=int(key[platform::Right]||key[platform::D])-int(key[platform::Left]||key[platform::A]);
   hz=int(key[platform::Down]||key[platform::S])-int(key[platform::Up]||key[platform::W]);
   interact=key[platform::Space]!=0;
  }
  game.advance(std::chrono::duration<double>(now-last).count(),hx,hz,interact,remote);
  last=now;
  draw.frame(game,remote,io);
  if(now>=nextTitle){
   char status[192];
   std::snprintf(status,sizeof status,"!Scale | Peer Lab | %s | %s | WASD/arrows move - hold Space on opposite pads - Esc leaves",
    !io?"Session write failed":remote?"Peer connected":bridge.seen()?"Peer signal lost":"Waiting for peer",
    game.complete()?"Relay charged!":"Charge the relay together");
   SDL_SetWindowTitle(window.get(),status);nextTitle=now+250ms;
  }
  if(smokeSide&&game.complete()&&!completeAt)completeAt=now;
  if(smokeSide&&completeAt&&now-*completeAt>=500ms){
   std::printf("Peer Lab %s: remote pawn received and relay charged\n",smokeSide<0?"left":"right");return 0;
  }
  if(smokeSide&&now-start>15s){std::fprintf(stderr,"Peer Lab: co-op smoke timed out\n");return 6;}
  SDL_Delay(8);
 }
}

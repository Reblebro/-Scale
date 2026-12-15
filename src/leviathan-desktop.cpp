#define SCALE_LEVIATHAN_REFERENCE_NO_SAVE 1
#include "leviathan-living-water.hpp"
#include "leviathan-canonical-reef.hpp"
#include "leviathan-terrain-probe.hpp"
#include "platform.hpp"
#include <cmath>
#include <cstdio>
#include <memory>

struct SDL_Renderer;
struct LabRect {int x,y,w,h;};
extern "C" {
 SDL_Renderer* SDL_CreateRenderer(SDL_Window*,int,Uint32);
 void SDL_DestroyRenderer(SDL_Renderer*);
 int SDL_RenderSetLogicalSize(SDL_Renderer*,int,int);
 int SDL_SetRenderDrawColor(SDL_Renderer*,Uint8,Uint8,Uint8,Uint8);
 int SDL_RenderClear(SDL_Renderer*);
 int SDL_RenderFillRect(SDL_Renderer*,const LabRect*);
 int SDL_RenderDrawLine(SDL_Renderer*,int,int,int,int);
 void SDL_RenderPresent(SDL_Renderer*);
 void SDL_SetWindowTitle(SDL_Window*,const char*);
 void SDL_Delay(Uint32);
}

namespace {
using namespace leviathan;
using namespace std::chrono_literals;
struct Color{Uint8 r,g,b;};
struct Panel {
 SDL_Renderer* r;
 void ink(Color p)const{SDL_SetRenderDrawColor(r,p.r,p.g,p.b,255);}
 void box(int x,int y,int w,int h,Color p)const{ink(p);const LabRect rc{x,y,w,h};SDL_RenderFillRect(r,&rc);}
 void line(int x,int y,int a,int b,Color p)const{ink(p);SDL_RenderDrawLine(r,x,y,a,b);}
 void marker(Vec p,double x0,double z0,double scale,Color color,int radius)const{
  if(!leviathan::finite(p))return;
  const double sx=720+(p.x-x0)*scale,sy=288+(p.z-z0)*scale;
  if(sx<36||sx>964||sy<42||sy>530)return;
  const int x=static_cast<int>(sx),y=static_cast<int>(sy);
  box(x-radius,y-radius,radius*2+1,radius*2+1,color);
  line(x-radius-5,y,x+radius+5,y,color);line(x,y-radius-5,x,y+radius+5,color);
 }
};
struct DeskLab {
 scalevr::LabWorld world{true};
 WaterArea area{world};
 LivingWaterScene tank{area};
 std::optional<CanonicalReef> reef;
 std::optional<TerrainWaterProbe> probe;
 int mode=0;
 bool paused=false;
 PassengerAction passenger=PassengerAction::None;
 DeskLab(){reset();}
 bool reset(){
  paused=false;passenger=PassengerAction::None;
  switch(mode){
  case 0: tank=LivingWaterScene(area);return tank.selectDynamicAnimal(true);
  case 1: if(auto next=CanonicalReef::create(world)){reef=std::move(next);return true;}return false;
  default: if(auto next=TerrainWaterProbe::seeded(world)){probe=std::move(next);return true;}return false;
  }
 }
 std::uint64_t ticks()const{return mode==0?tank.clock.ticks():mode==1?reef->clock.ticks():probe->clock.ticks();}
 const char* name()const{return mode==0?"Reference tank":mode==1?"Seeded reef":"Terrain probe";}
 OceanClock::Result advance(std::chrono::nanoseconds elapsed,int forward,int turn,int vertical,bool swim){
  if(mode==1)return reef->advance(world,elapsed,{forward>0?.26:0.,double(turn)*.63});
  if(mode==2){
   Vec command{double(turn),double(vertical),-double(forward)};
   if(length(command)>1.)command=unit(command);
   return probe->advance(world,elapsed,command*.45);
  }
  LivingWaterInputs input;
  input.hands={TrackedPalm{{-.3,.25,0},{0,0,1},{-.3,.25,0}},TrackedPalm{{.3,.25,0},{0,0,1},{.3,.25,0}}};
  if(swim)input.sweep={Vec{0,0,1.8},Vec{0,0,1.8}};
  input.animal={.17,.12};
  input.pilot.surge=double(forward)*.65;input.pilot.yaw=double(turn)*.5;input.pilot.heave=double(vertical)*.5;
  return tank.advance(elapsed,[&](auto){input.passenger=passenger;passenger=PassengerAction::None;return input;});
 }
 void draw(Panel p)const{
  constexpr Color deep{7,16,24},water{13,32,47},edge{41,78,99},cyan{113,213,231},green{128,227,161},gold{247,184,107};
  p.ink(deep);SDL_RenderClear(p.r);
  p.box(36,42,928,488,water);
  for(int y=66;y<530;y+=28)p.line(37,y,962,y,edge);
  for(int x=63;x<964;x+=32)p.line(x,43,x,529,edge);
  for(int i=0;i<3;i++)p.box(50+112*i,12,96,9,i==mode?cyan:edge);
  for(int j=0;j<3;j++)p.box(51,468+j*15,80,4,j==0?cyan:j==1?green:gold);
  if(mode==0){
   p.marker(tank.human.rigid.body.position,0,-6,54,cyan,8);
   p.marker(tank.hull.rigid.body.position,0,-6,54,gold,11);
   if(tank.dynamicAnimal){
    p.marker(tank.dynamicAnimal->torso.body.position,0,-6,54,green,6);
    p.marker(tank.dynamicAnimal->tail.body.position,0,-6,54,green,3);
   }
  }else if(mode==1){
   const auto center=reef->water.origin+Vec{.5,.5,.5}*(reef->water.cellSize*LocalWater::Side);
   p.marker(reef->animal.torso.body.position,center.x,center.z,258,green,10);
   p.marker(reef->animal.tail.body.position,center.x,center.z,258,green,5);
  }else{
   const auto center=probe->water.origin+Vec{.5,.5,.5}*(probe->water.cellSize*LocalWater::Side);
   p.marker(probe->probe.body.position,center.x,center.z,182,cyan,10);
  }
  SDL_RenderPresent(p.r);
 }
};
}

int runLeviathanDesktop(bool smoke){
 SDL_SetMainReady();
 if(SDL_Init(platform::InitVideo)!=0){std::fprintf(stderr,"Leviathan display: %s\n",SDL_GetError());return 1;}
 struct Quit{~Quit(){SDL_Quit();}} quit;
 using Win=std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)>;
 using Paint=std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)>;
 Win win(SDL_CreateWindow("!Scale | Leviathan physics lab",platform::Center,platform::Center,1000,560,
                         platform::Resizable|(smoke?platform::Hidden:0)),SDL_DestroyWindow);
 if(!win){std::fprintf(stderr,"Leviathan window: %s\n",SDL_GetError());return 1;}
 Paint paint(SDL_CreateRenderer(win.get(),-1,smoke?1:6),SDL_DestroyRenderer);
 if(!paint)paint.reset(SDL_CreateRenderer(win.get(),-1,1));
 if(!paint||SDL_RenderSetLogicalSize(paint.get(),1000,560)!=0)return 1;
 auto storage=std::make_unique<DeskLab>();
 DeskLab& lab=*storage;
 if(smoke){
  for(int m=0;m<3;m++){
   lab.mode=m;if(!lab.reset())return 2;
   for(int i=0;i<5;i++){
    const auto r=lab.advance(25ms,1,0,0,m==0);
    if(r.rejected||r.stepped!=3||r.discarded)return 3;
   }
   lab.draw({paint.get()});
   std::printf("Leviathan desktop %s: %llu accepted physical ticks, frame drawn\n",lab.name(),static_cast<unsigned long long>(lab.ticks()));
  }
  return 0;
 }
 using namespace platform;
 auto last=std::chrono::steady_clock::now(),title=last-1s;
 bool running=true,notice=false;
 while(running){
  SDL_Event ev{};
  while(SDL_PollEvent(&ev)){
   if(ev.type==platform::Quit||(ev.type==KeyDown&&ev.key.keysym.scancode==Escape)){running=false;break;}
   if(ev.type==Window&&ev.window.event==13)lab.paused=true; // SDL_WINDOWEVENT_FOCUS_LOST
   if(ev.type!=KeyDown||ev.key.repeat)continue;
   int k=ev.key.keysym.scancode;
   if(k>=One&&k<=Three){
    const int prior=lab.mode;lab.mode=k-One;
    if(!lab.reset()){lab.mode=prior;lab.paused=true;notice=true;}else notice=false;
   }else if(k==R){notice=!lab.reset();lab.paused=notice;}
   else if(k==P){lab.paused=!lab.paused;}
   else if(lab.mode==0&&k==D){lab.reset();lab.tank.human.rigid.body.position=lab.tank.hull.rigid.body.position+LivingWaterScene::PassengerPort;}
   else if(lab.mode==0&&k==E)lab.passenger=lab.tank.passengerAnchor?PassengerAction::Detach:PassengerAction::Attach;
  }
  if(!running)break;
  const auto now=std::chrono::steady_clock::now();
  auto elapsed=std::min(std::chrono::duration_cast<std::chrono::nanoseconds>(now-last),std::chrono::nanoseconds(40ms));
  last=now;
  if(!lab.paused){
   const Uint8* key=SDL_GetKeyboardState(nullptr);
   const auto result=lab.advance(elapsed,int(key[Up])-int(key[Down]),int(key[Right])-int(key[Left]),int(key[W])-int(key[S]),key[Space]!=0);
   if(result.rejected){notice=true;lab.paused=true;}
  }
  lab.draw({paint.get()});
  if(now-title>=160ms){
   char info[240];std::snprintf(info,sizeof info,"!Scale | %s | %llu ticks%s | 1/2/3 scenes - Arrows pilot - W/S depth - Space swim - D dock - E attach - P pause - R reset",
    lab.name(),static_cast<unsigned long long>(lab.ticks()),notice?" | blocked/paused (R resets)":lab.paused?" | paused":"");
   SDL_SetWindowTitle(win.get(),info);title=now;
  }
  SDL_Delay(8);
 }
 return 0;
}


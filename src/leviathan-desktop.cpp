#define SCALE_LEVIATHAN_REFERENCE_NO_SAVE 1
#include "leviathan-living-water.hpp"
#include "leviathan-canonical-reef.hpp"
#include "leviathan-terrain-probe.hpp"
#include "platform.hpp"
#include "controller.hpp"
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
 int SDL_JoystickAttachVirtual(int,int,int,int);
 int SDL_JoystickDetachVirtual(int);
 SDL_Joystick* SDL_JoystickOpen(int);
 void SDL_JoystickClose(SDL_Joystick*);
 int SDL_JoystickSetVirtualAxis(SDL_Joystick*,int,std::int16_t);
 int SDL_JoystickSetVirtualButton(SDL_Joystick*,int,Uint8);
 void SDL_JoystickUpdate();
 void SDL_PumpEvents();
 int SDL_SetHint(const char*,const char*);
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
struct DeskControls {double forward{},side{},vertical{},turn{};};
DeskControls readControls(const Uint8* key,const Controller& pad){
 using namespace platform;
 const auto held=[&](int k){return key&&key[k]!=0;};
 const auto mix=[](int plus,int minus,double analog){return std::clamp(plus-minus+analog,-1.,1.);};
 return {mix(held(Up),held(Down),-pad.axis(1)),
         mix(held(Right),held(Left),pad.axis(0)),
         mix(held(W)||held(Space),held(S),(pad.held(Controller::Jump)?1.:0.)-(pad.held(Controller::Grow)?1.:0.)),
         mix(held(Right),held(Left),pad.axis(0))};
}
struct DeskLab {
 scalevr::LabWorld world{true};
 WaterArea area{world};
 LivingWaterScene tank{area};
 std::optional<CanonicalReef> reef;
 std::optional<TerrainWaterProbe> probe;
 int mode=0;
 bool paused=false;
 bool togglePassenger=false;
 bool canBoard()const{
  const auto& h=tank.human.rigid;const auto& s=tank.hull.rigid;
  const Vec offset=h.body.position-s.body.position;
  return length(inverseRotate(s.orientation,offset)-LivingWaterScene::PassengerPort)<=.3 &&
         length(h.body.velocity-s.pointVelocity(offset))<=.25;
 }
 DeskLab(){reset();}
 bool reset(){
  paused=false;togglePassenger=false;
  switch(mode){
  case 0:
   tank=LivingWaterScene(area);
   tank.human.rigid.body.position=tank.hull.rigid.body.position+LivingWaterScene::PassengerPort-Vec{.55,0,0};
   return tank.selectDynamicAnimal(true);
  case 1: if(auto next=CanonicalReef::create(world)){reef=std::move(next);return true;}return false;
  default: if(auto next=TerrainWaterProbe::seeded(world)){probe=std::move(next);return true;}return false;
  }
 }
 std::uint64_t ticks()const{return mode==0?tank.clock.ticks():mode==1?reef->clock.ticks():probe->clock.ticks();}
 const char* name()const{return mode==0?"Reference tank":mode==1?"Seeded reef":"Terrain probe";}
 OceanClock::Result advance(std::chrono::nanoseconds elapsed,DeskControls c){
  if(mode==1)return reef->advance(world,elapsed,{std::max(0.,c.forward)*.26,c.turn*.63});
  if(mode==2){
   Vec command{c.side,c.vertical,-c.forward};
   if(length(command)>1.)command=unit(command);
   return probe->advance(world,elapsed,command*.45);
  }
  return tank.advance(elapsed,[&](auto){
   LivingWaterInputs input;
   if(std::exchange(togglePassenger,false)){
    if(tank.passengerAnchor)input.passenger=PassengerAction::Detach;
    else if(canBoard())input.passenger=PassengerAction::Attach;
   }
   input.animal={.17,.12};
   if(input.passenger==PassengerAction::None){
    if(tank.passengerAnchor){
     input.pilot.surge=c.forward*.65;input.pilot.yaw=c.turn*.5;input.pilot.heave=c.vertical*.5;
    }else{
     Vec direction{c.side,c.vertical,-c.forward};
     const double amount=std::min(1.,length(direction));
     if(amount>0.){
      direction=unit(direction);
      // Desktop inputs synthesize opposed strokes; the common water
      // solver still applies the forces and reaction into the field.
      input.hands={TrackedPalm{{-.3,.25,0},direction,{-.3,.25,0}},
                   TrackedPalm{{.3,.25,0},direction,{.3,.25,0}}};
      input.sweep={direction*(-2.1*amount),direction*(-2.1*amount)};
     }
    }
   }
   return input;
  });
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
   const auto port=tank.hull.rigid.body.position+
       scalevr::rotate(tank.hull.rigid.orientation,LivingWaterScene::PassengerPort);
   p.marker(port,0,-6,54,canBoard()?cyan:edge,2);
   p.box(52,65,140,7,tank.passengerAnchor?gold:cyan);
   const auto depthMark=[&](double y,int x,Color ink){
    const auto py=140+static_cast<int>(std::clamp(area.surface-y,0.,8.)*30.);
    p.box(x,py-2,16,5,ink);
   };
   p.line(78,140,78,380,edge);p.line(64,140,110,140,cyan);
   depthMark(tank.human.rigid.body.position.y,68,cyan);
   depthMark(tank.hull.rigid.body.position.y,88,gold);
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

bool controllerJourney(DeskLab& lab) {
 auto require=[](bool pass,const char* detail){
  if(!pass)std::fprintf(stderr,"Leviathan controller test: %s\n",detail);
  return pass;
 };
 lab.mode=0;
 SDL_SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS","1"); // hidden smoke window only
 if(!lab.reset()||SDL_InitSubSystem(0x2000)!=0)return false;
 const int index=SDL_JoystickAttachVirtual(1,6,15,0);
 if(!require(index>=0,"cannot create SDL virtual gamepad"))return false;
 struct Drop{int i;~Drop(){SDL_JoystickDetachVirtual(i);}} drop{index};
 if(!require(SDL_IsGameController(index)!=0,"virtual joystick missing gamepad mapping"))return false;
 std::unique_ptr<SDL_Joystick,decltype(&SDL_JoystickClose)> input(SDL_JoystickOpen(index),SDL_JoystickClose);
 if(!input)return false;
 Controller pad;
 auto tick=[&](int side,int forward,bool board){
  if(SDL_JoystickSetVirtualAxis(input.get(),0,static_cast<std::int16_t>(side))!=0||
     SDL_JoystickSetVirtualAxis(input.get(),1,static_cast<std::int16_t>(forward))!=0||
     SDL_JoystickSetVirtualButton(input.get(),1,board)!=0)return false;
  SDL_PumpEvents();SDL_JoystickUpdate();pad.sample(true,false);
  if(pad.pressed(Controller::Back))lab.togglePassenger=true;
  const auto r=lab.advance(8333334ns,readControls(nullptr,pad));
  return require(!r.rejected&&r.stepped==1,"fixed water tick was rejected");
 };
 if(!tick(3800,0,true)||!require(!lab.tank.passengerAnchor,"far interact boarded")||
    !require(lab.tank.ledger.humanWork==0,"stick drift produced a stroke"))return false;
 const auto spawn=lab.tank.human.rigid.body.position;
 for(int i=0;i<300&&!lab.canBoard();++i)
  if(!tick(16100,0,false))return false;
 if(!require(lab.canBoard()&&lab.tank.human.rigid.body.position.x>spawn.x+.20&&
     lab.tank.ledger.humanWork>0,"actual swimming didn't reach the hatch")||
    !require(lab.tank.ledger.pilotWork==0,"unoccupied helm ran"))return false;
 if(!tick(0,0,true)||!require(lab.tank.passengerAnchor.has_value(),"B did not take helm"))return false;
 const auto hull=lab.tank.hull.rigid.body.position;
 const auto work=lab.tank.ledger.humanWork;
 for(int i=0;i<72;++i)if(!tick(0,-26000,false))return false;
 if(!require(lab.tank.ledger.pilotWork>0&&length(lab.tank.hull.rigid.body.position-hull)>.01&&
    lab.tank.last.passengerGap<=.002&&lab.tank.ledger.humanWork==work,"helm travel, rider or stroke handoff did not verify"))return false;
 const auto propulsion=lab.tank.ledger.pilotWork;
 if(!tick(0,-26000,true)||!require(!lab.tank.passengerAnchor,"B did not release helm"))return false;
 for(int i=0;i<24;++i)if(!tick(0,-26000,false))return false;
 if(!require(lab.tank.ledger.humanWork>work&&lab.tank.ledger.pilotWork==propulsion,"swimmer did not regain exclusive control"))return false;
 std::puts("Leviathan SDL controller: swim, hatch, pilot, leave, swim; no drift, no unoccupied thrust");
 return true;
}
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
    const auto r=lab.advance(25ms,{1,0,0,0});
    if(r.rejected||r.stepped!=3||r.discarded)return 3;
   }
   lab.draw({paint.get()});
   std::printf("Leviathan desktop %s: %llu accepted physical ticks, frame drawn\n",lab.name(),static_cast<unsigned long long>(lab.ticks()));
  }
  return controllerJourney(lab)?0:4;
 }
 using namespace platform;
 auto last=std::chrono::steady_clock::now(),title=last-1s;
 bool running=true,notice=false,focused=true;
 Controller pad;
 auto scene=[&](int next){
  const int prior=lab.mode;lab.mode=next;
  if(!lab.reset()){lab.mode=prior;lab.paused=true;notice=true;}else notice=false;
 };
 while(running){
  SDL_Event ev{};
  while(SDL_PollEvent(&ev)){
   if(ev.type==platform::Quit||(ev.type==KeyDown&&ev.key.keysym.scancode==Escape)){running=false;break;}
   if(ev.type==0x653||ev.type==0x654)pad.reconnect();
   if(ev.type==Window&&ev.window.event==13){focused=false;lab.paused=true;lab.togglePassenger=false;}
   if(ev.type==Window&&ev.window.event==12)focused=true;
   if(ev.type!=KeyDown||ev.key.repeat)continue;
   int k=ev.key.keysym.scancode;
   if(k>=One&&k<=Three)scene(k-One);
   else if(k==R){notice=!lab.reset();lab.paused=notice;}
   else if(k==P&&focused&&!notice){lab.paused=!lab.paused;lab.togglePassenger=false;}
   else if(lab.mode==0&&k==E&&focused&&!lab.paused)lab.togglePassenger=true;
  }
  if(!running)break;
  pad.sample(focused,false);
  if(pad.pressed(Controller::DLeft))scene(0);
  else if(pad.pressed(Controller::DUp))scene(1);
  else if(pad.pressed(Controller::DRight))scene(2);
  if(focused&&pad.pressed(Controller::Weapon)){notice=!lab.reset();lab.paused=notice;}
  if(pad.pressed(Controller::Start)&&!notice){lab.paused=!lab.paused;lab.togglePassenger=false;}
  if(pad.pressed(Controller::Back)&&lab.mode==0&&!lab.paused)lab.togglePassenger=true;
  const auto now=std::chrono::steady_clock::now();
  auto elapsed=std::min(std::chrono::duration_cast<std::chrono::nanoseconds>(now-last),std::chrono::nanoseconds(40ms));
  last=now;
  if(!lab.paused&&focused){
   const Uint8* key=SDL_GetKeyboardState(nullptr);
   const auto result=lab.advance(elapsed,readControls(key,pad));
   if(result.rejected){notice=true;lab.paused=true;}
  }
  lab.draw({paint.get()});
  if(now-title>=160ms){
   char info[240];std::snprintf(info,sizeof info,"!Scale | %s | %s | LS/arrows move - A/LB or W/S depth - B/E board/leave - Start/P pause",
    lab.name(),notice?"blocked (Y/R resets)":lab.paused?"paused":lab.mode!=0?"exploration":
    lab.tank.passengerAnchor?"piloting (B/E to leave)":lab.canBoard()?"hatch ready (B/E)":"swimming (approach hatch slowly)");
   SDL_SetWindowTitle(win.get(),info);title=now;
  }
  SDL_Delay(8);
 }
 return 0;
}


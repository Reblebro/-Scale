// Minimal interactive integration laboratory, not a finished game.
// Uses the actual cumulative three-actor scene and accepted fixed clock.
// Idealized bounded reference tank: no physical terrain/cut-cell admission,
// VR tracking, rendering, native world streaming or measured species data.
#include "../src/leviathan-living-water.hpp"
#include "../src/leviathan-canonical-reef.hpp"
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
using namespace leviathan;

static void show(const LivingWaterScene& s){
    auto actor=[](const char* name,const RigidSwimBody& b){
        const Vec p=b.body.position,v=b.body.velocity;
        std::cout<<name<<" pos "<<p.x<<' '<<p.y<<' '<<p.z
                 <<" vel "<<v.x<<' '<<v.y<<' '<<v.z<<" m/s\n";
    };
    std::cout<<std::setprecision(12)<<"STATE ticks="<<s.clock.ticks()
             <<" discarded="<<s.clock.discardedTicks()<<" rejected="<<s.rejected<<"\n";
    actor("human",s.human.rigid);
    if(s.dynamicAnimal){
        const auto& d=*s.dynamicAnimal;auto center=d.torso;
        center.body.position=d.center();center.body.velocity=d.momentum()/d.species.mass;
        actor("fish",center);
    }else actor("fish",s.animal.rigid);
    actor("hull",s.hull.rigid);
    std::cout<<"LAST work_J human="<<s.last.humanWork<<" fish="<<s.last.animalWork
             <<" hull="<<s.last.pilotWork<<" divergence="<<s.last.divergence<<"\n";
    if(s.dynamicAnimal){
        const auto& d=*s.dynamicAnimal;
        actor("torso",d.torso);actor("tail",d.tail);
        std::cout<<"ARTICULATION angle_rad="<<d.jointAngle()<<" rate_rad_s="<<d.jointRate()
                 <<" gap_m="<<d.anchorGap()<<" correction_J="<<s.last.articulatedAnimal.constraintGain<<"\n";
    }
    std::cout<<"PASSENGER attached="<<bool(s.passengerAnchor)<<" gap_m="<<s.last.passengerGap<<" impulse_Ns="<<s.last.passengerImpulse<<" loss_J="<<s.last.passengerLoss<<"\n";
}
static bool end(std::istringstream& in){in>>std::ws;return in.eof();}
static bool bounded(double x,double lo,double hi){return std::isfinite(x)&&x>=lo&&x<=hi;}
static void help(){
    std::cout<<"Commands: swim <signed m/s -3.5..3.5>, fish <effort 0..1> <bend -1..1>,\n"
             <<"pilot <surge> <sway> <heave> <pitch> <yaw> <roll> (each -1..1),\n"
             <<"run <1..80> (each interval 25ms), status, coast, reset, help, quit.\n"
             <<"animal dynamic|point (before the first tick; reset to switch later).\n"
             <<"dock (reset to exterior port scenario), attach, detach (queued for next run).\n"
             <<"Controls latch until changed. Simulation advances only with run.\n"
             <<"Human strokes are synthetic inputs, not VR tracking.\n";
}
static int reefLab(){
    scalevr::LabWorld world(true);
    auto scene=CanonicalReef::create(world);
    if(!scene){std::cerr<<"REEF unavailable: no supported canonical sealed wet patch\n";return 2;}
    TailIntent input{};
    auto status=[&]{
        const auto p=scene->worldCenter(),v=scene->animal.momentum()/ReefFish.mass;
        std::cout<<std::setprecision(12)<<"REEF ticks="<<scene->clock.ticks()<<" cell_m="<<scene->water.cellSize
          <<" pos "<<p.x<<' '<<p.y<<' '<<p.z<<" vel "<<v.x<<' '<<v.y<<' '<<v.z
          <<" wet_cells="<<scene->admission.admitted<<" actual_solid="<<scene->admission.solid
          <<" anchor_Ns="<<length(scene->anchorReaction)<<" work_J="<<scene->totalWork<<" divergence="<<scene->last.divergence
          <<" rejection="<<int(scene->rejection)<<"\n";
    };
    std::cout<<"!Scale canonical reef prototype (actual seeded terrain mask; sealed stationary pressure; no cut cells or free-surface dynamics)\n"
      <<"Commands: fish <effort 0..1> <bend -1..1>, coast, run <1..80> (25ms each), status, reset, quit.\n";
    status();std::string line;
    while(std::getline(std::cin,line)){
        std::istringstream in(line);std::string cmd;if(!(in>>cmd))continue;
        if(cmd=="quit"&&end(in))return 0;
        if(cmd=="status"&&end(in)){status();continue;}
        if(cmd=="coast"&&end(in)){input={};std::cout<<"OK coast\n";continue;}
        if(cmd=="reset"&&end(in)){scene=CanonicalReef::create(world);if(!scene)return 2;input={};status();continue;}
        if(cmd=="fish"){
            double e,b;if(in>>e>>b&&end(in)&&bounded(e,0,1)&&bounded(b,-1,1)){
                input={e,b};std::cout<<"OK fish\n";continue;
            }
        }else if(cmd=="run"){
            int count;if(in>>count&&end(in)&&count>=1&&count<=80){
                unsigned ticks=0;bool stopped=false;
                for(int i=0;i<count;++i){
                    auto r=scene->advance(world,std::chrono::milliseconds(25),input);
                    ticks+=unsigned(r.stepped);if(r.rejected||r.discarded){stopped=true;break;}
                }
                std::cout<<"RUN accepted="<<ticks<<" stopped="<<stopped<<"\n";status();continue;
            }
        }
        std::cout<<"INVALID (state and controls unchanged)\n";
    }
    return 0;
}
int main(int argc,char** argv){
    if(argc==2&&std::string(argv[1])=="--reef")return reefLab();
    if(argc!=1){std::cerr<<"Usage: leviathan-interactive-lab [--reef]\n";return 2;}
    scalevr::LabWorld world(true);WaterArea area(world);
    LivingWaterScene s(area);LivingWaterInputs input{};
    auto initialize=[&]{
        s=LivingWaterScene(area);input={};
        input.hands={TrackedPalm{{-.3,.25,0},{0,0,1},{-.3,.25,0}},
                     TrackedPalm{{.3,.25,0},{0,0,1},{.3,.25,0}}};
    };
    initialize();
    std::cout<<"!Scale Leviathan interactive reference tank (experimental; no terrain contact)\n";
    help();show(s);
    std::string line;
    while(std::getline(std::cin,line)){
        std::istringstream in(line);std::string cmd;
        if(!(in>>cmd))continue;
        if(cmd=="quit"&&end(in))return 0;
        if(cmd=="help"&&end(in)){help();continue;}
        if(cmd=="status"&&end(in)){show(s);continue;}
        if(cmd=="reset"&&end(in)){initialize();show(s);continue;}
        if(cmd=="dock"&&end(in)){
            initialize();s.human.rigid.body.position=s.hull.rigid.body.position+LivingWaterScene::PassengerPort;
            std::cout<<"OK dock (reference scenario reset)\n";show(s);continue;
        }
        if((cmd=="attach"||cmd=="detach")&&end(in)){
            input.passenger=cmd=="attach"?PassengerAction::Attach:PassengerAction::Detach;
            input.sweep={};std::cout<<"OK "<<cmd<<" queued\n";continue;
        }
        if(cmd=="coast"&&end(in)){input.sweep={};input.animal={};input.pilot={};std::cout<<"OK coast\n";continue;}
        if(cmd=="animal"){
            std::string mode;
            if(in>>mode&&end(in)&&(mode=="dynamic"||mode=="point")&&s.selectDynamicAnimal(mode=="dynamic")){
                std::cout<<"OK animal "<<mode<<"\n";show(s);continue;
            }
        }else if(cmd=="swim"){
            double x;
            if(in>>x&&end(in)&&bounded(x,-3.5,3.5)){
                input.sweep={Vec{0,0,x},Vec{0,0,x}};std::cout<<"OK swim\n";continue;
            }
        }else if(cmd=="fish"){
            double effort,bend;
            if(in>>effort>>bend&&end(in)&&bounded(effort,0,1)&&bounded(bend,-1,1)){
                input.animal={effort,bend};std::cout<<"OK fish\n";continue;
            }
        }else if(cmd=="pilot"){
            PilotCommand p;
            if(in>>p.surge>>p.sway>>p.heave>>p.pitch>>p.yaw>>p.roll&&end(in)&&
               bounded(p.surge,-1,1)&&bounded(p.sway,-1,1)&&bounded(p.heave,-1,1)&&
               bounded(p.pitch,-1,1)&&bounded(p.yaw,-1,1)&&bounded(p.roll,-1,1)){
                input.pilot=p;std::cout<<"OK pilot\n";continue;
            }
        }else if(cmd=="run"){
            int intervals;
            if(in>>intervals&&end(in)&&intervals>=1&&intervals<=80){
                unsigned accepted=0;bool failed=false;
                for(int i=0;i<intervals;++i){
                    const auto r=s.advance(std::chrono::milliseconds(25),[&](auto){auto next=input;input.passenger=PassengerAction::None;return next;});
                    accepted+=unsigned(r.stepped);
                    if(r.rejected||r.discarded){failed=true;break;}
                }
                std::cout<<"RUN accepted="<<accepted<<" stopped="<<failed<<"\n";
                show(s);continue;
            }
        }
        std::cout<<"INVALID (state and controls unchanged)\n";
    }
    return 0;
}

// Minimal interactive integration laboratory, not a finished game.
// Uses the actual cumulative three-actor scene and accepted fixed clock.
// Default idealized tank and explicit canonical flat-bed contact scenario.
// No cut-cell pressure, VR tracking, rendering or measured species data.
#include "../src/leviathan-living-water.hpp"
#include "../src/leviathan-terrain-scene-guard.hpp"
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
    actor("human",s.human.rigid);actor("fish",s.animal.rigid);actor("hull",s.hull.rigid);
    std::cout<<"LAST work_J human="<<s.last.humanWork<<" fish="<<s.last.animalWork
             <<" hull="<<s.last.pilotWork<<" divergence="<<s.last.divergence<<"\n";
    std::cout<<"BED enabled="<<bool(s.terrainContact)<<" impulses="<<s.ledger.contactImpulses
             <<" penetration_m="<<s.ledger.peakHullPenetration<<" anchor_Ns="<<length(s.ledger.anchorImpulse)<<"\n";
    std::cout<<"PASSENGER attached="<<bool(s.passengerAnchor)<<" gap_m="<<s.last.passengerGap<<" impulse_Ns="<<s.last.passengerImpulse<<" loss_J="<<s.last.passengerLoss<<"\n";
}
static bool end(std::istringstream& in){in>>std::ws;return in.eof();}
static bool bounded(double x,double lo,double hi){return std::isfinite(x)&&x>=lo&&x<=hi;}
static void help(){
    std::cout<<"Commands: swim <signed m/s -3.5..3.5>, fish <effort 0..1> <bend -1..1>,\n"
             <<"pilot <surge> <sway> <heave> <pitch> <yaw> <roll> (each -1..1),\n"
             <<"run <1..80> (each interval 25ms), status, coast, reset, help, quit.\n"
             <<"dock (reset to exterior port scenario), attach, detach (queued for next run).\n"
             <<"bed (canonical bed contact plus full actor admission; no fluid wall).\n"
             <<"Controls latch until changed. Simulation advances only with run.\n"
             <<"Human strokes are synthetic inputs, not VR tracking.\n";
}
int main(){
    scalevr::LabWorld world(true);WaterArea area(world);
    LivingWaterScene s(area);LivingWaterInputs input{};bool terrainGuardEnabled=false;
    auto initialize=[&]{
        world=scalevr::LabWorld(true);area=WaterArea(world);s=LivingWaterScene(area);input={};terrainGuardEnabled=false;
        input.hands={TrackedPalm{{-.3,.25,0},{0,0,1},{-.3,.25,0}},
                     TrackedPalm{{.3,.25,0},{0,0,1},{.3,.25,0}}};
    };
    initialize();
    TerrainSceneGuard terrainGuard{world,area};
    std::cout<<"!Scale Leviathan interactive reference tank (experimental; bed scenario uses canonical hull contact)\n";
    help();show(s);
    std::string line;
    while(std::getline(std::cin,line)){
        std::istringstream in(line);std::string cmd;
        if(!(in>>cmd))continue;
        if(cmd=="quit"&&end(in))return 0;
        if(cmd=="help"&&end(in)){help();continue;}
        if(cmd=="status"&&end(in)){show(s);continue;}
        if(cmd=="reset"&&end(in)){initialize();show(s);continue;}
        if(cmd=="bed"&&end(in)){
            initialize();world.base.fill(-7.);
            for(int z=scalevr::TerrainRadius-6;z<=scalevr::TerrainRadius-2;++z)
                for(int x=scalevr::TerrainRadius-2;x<=scalevr::TerrainRadius+2;++x)
                    world.base[z*scalevr::GridStride+x]=-2.;
            area=WaterArea(world);s=LivingWaterScene(area);
            // Place every actor in actual admitted water. The hull's OBB
            // touches the raised canonical bed; human and fish occupy the
            // deeper surrounding basin, away from the transition.
            s.human.rigid.body.position=area.local({-2.5,-3.0,-8.});
            s.animal.rigid.body.position=area.local({2.5,-3.5,-8.});
            s.hull.rigid.body.position=area.local({0.,-1.349,-4.});
            s.hull.rigid.body.velocity={0,-1,0};
            s.terrainContact=LivingWaterTerrainContact{&world,{0,0,512,64}};
            terrainGuardEnabled=true;
            std::cout<<"OK bed (canonical hull contact and full actor terrain admission)\n";show(s);continue;
        }
        if(cmd=="dock"&&end(in)){
            initialize();s.human.rigid.body.position=s.hull.rigid.body.position+LivingWaterScene::PassengerPort;
            std::cout<<"OK dock (reference scenario reset)\n";show(s);continue;
        }
        if((cmd=="attach"||cmd=="detach")&&end(in)){
            input.passenger=cmd=="attach"?PassengerAction::Attach:PassengerAction::Detach;
            input.sweep={};std::cout<<"OK "<<cmd<<" queued\n";continue;
        }
        if(cmd=="coast"&&end(in)){input.sweep={};input.animal={};input.pilot={};std::cout<<"OK coast\n";continue;}
        if(cmd=="swim"){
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
                    auto provider=[&](auto){auto next=input;input.passenger=PassengerAction::None;return next;};
                    const auto elapsed=std::chrono::milliseconds(25);
                    const auto r=terrainGuardEnabled?s.advanceGuarded(elapsed,provider,terrainGuard):
                        s.advance(elapsed,provider);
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

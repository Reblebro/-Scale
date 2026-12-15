// Independent variable-command work ledger oracle: no second integrator.
#include "../src/leviathan-living-water.hpp"
#include <iostream>
#include <iomanip>
#include <random>
#include <chrono>
using namespace leviathan;
using namespace std::chrono_literals;
namespace {
void need(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
LivingWaterInputs input(std::uint64_t tick){
    LivingWaterInputs c;
    c.hands={TrackedPalm{{-.3,.25,0},{0,0,1},{-.3,.25,0}},TrackedPalm{{.3,.25,0},{0,0,1},{.3,.25,0}}};
    const double phase=2*Pi*double(tick%60)/60.;
    const double speed=.8*std::sin(phase);
    c.sweep={Vec{0,0,speed},Vec{0,0,speed}};
    c.animal={.25+.15*std::cos(phase),.1*std::sin(phase)};
    c.pilot.surge=.04*std::sin(phase);
    c.pilot.sway=.025*std::cos(phase);
    return c;
}
std::int64_t endpoint(std::uint64_t tick){return (std::int64_t(tick)*1'000'000'000+119)/120;}
void same(const LivingWaterScene& a,const LivingWaterScene& b){
    need(a.water.velocity==b.water.velocity&&a.flow.pressureImpulse==b.flow.pressureImpulse,"field mismatch");
    for(auto pair:{std::pair{a.human.rigid,b.human.rigid},std::pair{a.animal.rigid,b.animal.rigid},std::pair{a.hull.rigid,b.hull.rigid}}){
        const auto& x=pair.first;const auto& y=pair.second;
        need(x.body.position==y.body.position&&x.body.velocity==y.body.velocity&&x.angularMomentum==y.angularMomentum,"body mismatch");
        need(x.orientation.x==y.orientation.x&&x.orientation.y==y.orientation.y&&x.orientation.z==y.orientation.z&&x.orientation.w==y.orientation.w,"rotation mismatch");
    }
    need(a.animal.phase==b.animal.phase&&a.animal.angle==b.animal.angle,"actuator history mismatch");
    need(a.ledger.committed==b.ledger.committed&&a.ledger.humanWork==b.ledger.humanWork&&a.ledger.animalWork==b.ledger.animalWork&&a.ledger.pilotWork==b.ledger.pilotWork&&a.ledger.peakDivergence==b.ledger.peakDivergence,"ledger mismatch");
    need(a.last.humanWork==b.last.humanWork&&a.last.animalWork==b.last.animalWork&&a.last.pilotWork==b.last.pilotWork&&a.last.divergence==b.last.divergence,"last tick telemetry mismatch");
}
LivingWaterScene reference(const WaterArea& area,unsigned ticks){
    LivingWaterScene s(area);
    double h=0,a=0,p=0,d=0;
    for(unsigned i=0;i<ticks;++i){
        auto r=s.advance(std::chrono::nanoseconds(endpoint(i+1)-endpoint(i)),input);
        need(r.stepped==1&&!r.rejected&&!r.discarded,"single-tick reference rejected");
        need(s.last.humanWork>=0&&s.last.humanWork<=Swim3D::Power*Step+1e-9,"human cap");
        need(s.last.animalWork>=0&&s.last.animalWork<=ReefFish.power*input(i).animal.effort*Step+1e-9,"animal cap");
        need(s.last.pilotWork>=0&&s.last.pilotWork<=s.hull.power*Step+1e-9,"hull cap");
        h+=s.last.humanWork;a+=s.last.animalWork;p+=s.last.pilotWork;d=std::max(d,s.last.divergence);
        need(s.ledger.committed==i+1&&s.ledger.humanWork==h&&s.ledger.animalWork==a&&s.ledger.pilotWork==p&&s.ledger.peakDivergence==d,"independent per-tick accumulation mismatch");
    }
    need(h>0&&a>0&&p>0&&d<=1e-8,"nontrivial reference");
    std::cout<<"LEDGER ticks="<<ticks<<" human_J="<<h<<" animal_J="<<a<<" pilot_J="<<p<<" divergence="<<d<<"\n";
    return s;
}
void grouped(const WaterArea& area,const LivingWaterScene& ref,unsigned ticks,unsigned seed){
    LivingWaterScene s(area);std::mt19937 rng(seed);
    unsigned done=0,frames=0,calls=0;unsigned largest=0;
    while(done<ticks){
        unsigned n=std::min(1u+static_cast<unsigned>(rng()%6),ticks-done);
        auto r=s.advance(std::chrono::nanoseconds(endpoint(done+n)-endpoint(done)),[&](auto tick){
            need(tick==calls++,"callback duplicate or skipped tick");
            return input(tick);
        });
        need(!r.rejected&&!r.discarded&&r.stepped==n,"irregular frame grouping");
        done+=n;++frames;largest=std::max(largest,n);
    }
    same(s,ref);
    need(s.clock.ticks()==ticks&&s.clock.fractionUnits()==ref.clock.fractionUnits(),"clock mismatch");
    std::cout<<"GROUP seed="<<seed<<" frames="<<frames<<" largest_batch="<<largest<<" callbacks="<<calls<<" exact=1\n";
}
void rejectedProvider(const WaterArea& area){
    LivingWaterScene s(area),ref(area);
    unsigned calls=0;
    auto r=s.advance(50ms,[&](auto tick){
        ++calls;if(tick==2)throw std::runtime_error("independent provider fault");
        return input(tick);
    });
    need(r.rejected&&r.stepped==2&&r.discarded==4&&calls==3,"provider partial commit or discarded count");
    need(s.lastReject==LivingWaterReject::Provider&&s.rejected==1,"provider classification");
    auto v=ref.advance(std::chrono::nanoseconds(endpoint(2)),input);
    need(v.stepped==2&&!v.rejected,"partial reference");same(s,ref);
    auto resume=s.advance(25ms,input),clean=ref.advance(25ms,input);
    need(resume.stepped==3&&clean.stepped==3&&!resume.rejected,"recovery");same(s,ref);
    need(s.clock.ticks()==5&&s.clock.discardedTicks()==4,"recovery tick accounting");
    // A 100 ms frame has twelve due ticks but only six may execute.
    auto catchup=s.advance(100ms,input),normal=ref.advance(50ms,input);
    need(catchup.stepped==6&&catchup.discarded==6&&!catchup.rejected&&normal.stepped==6,"catch-up cap");
    same(s,ref);
    need(s.clock.ticks()==11&&s.ledger.committed==11&&s.clock.discardedTicks()==10,"catch-up work/time accounting");
    std::cout<<"REJECT_RECOVER accepted="<<s.clock.ticks()<<" discarded="<<s.clock.discardedTicks()<<" provider_calls="<<calls<<" exact=1\n";
}
}
int main(){
    try{
        std::cout<<std::setprecision(12);
        scalevr::LabWorld world(true);WaterArea area(world);
        constexpr unsigned ticks=120;
        auto ref=reference(area,ticks);
        for(unsigned seed:{12u,701u,0x53454e54u,2026u})grouped(area,ref,ticks,seed);
        rejectedProvider(area);
        std::cout<<"PASS independent tick work ledger and irregular presentation replay\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}

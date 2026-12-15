#include "../src/leviathan-living-water.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace leviathan;
using namespace std::chrono_literals;
static LivingWaterInputs command(bool powered,bool pilot=false){
    LivingWaterInputs x;
    x.hands={TrackedPalm{{-.3,.25,0},{0,0,1},{-.3,.25,0}},
             TrackedPalm{{.3,.25,0},{0,0,1},{.3,.25,0}}};
    if(powered){x.sweep={Vec{0,0,1.2},Vec{0,0,1.2}};x.animal={.6,0.};}
    if(pilot)x.pilot.surge=.1;
    return x;
}
static void same(const LivingWaterScene& a,const LivingWaterScene& b){
    assert(a.ledger.committed==b.ledger.committed&&a.ledger.humanWork==b.ledger.humanWork&&
           a.ledger.animalWork==b.ledger.animalWork&&a.ledger.pilotWork==b.ledger.pilotWork&&
           a.ledger.peakDivergence==b.ledger.peakDivergence);
    assert(a.last.humanWork==b.last.humanWork&&a.last.animalWork==b.last.animalWork&&
           a.last.pilotWork==b.last.pilotWork&&a.last.divergence==b.last.divergence);
    assert(a.water.velocity==b.water.velocity&&a.flow.pressureImpulse==b.flow.pressureImpulse);
    assert(a.human.rigid.body.position==b.human.rigid.body.position&&a.human.rigid.body.velocity==b.human.rigid.body.velocity);
    assert(a.animal.rigid.body.position==b.animal.rigid.body.position&&a.animal.rigid.body.velocity==b.animal.rigid.body.velocity);
    assert(a.hull.rigid.body.position==b.hull.rigid.body.position&&a.hull.rigid.body.velocity==b.hull.rigid.body.velocity);
    assert(a.animal.phase==b.animal.phase&&a.animal.angle==b.animal.angle);
    for(auto pair:{std::pair{a.human.rigid,b.human.rigid},std::pair{a.animal.rigid,b.animal.rigid},std::pair{a.hull.rigid,b.hull.rigid}}){
        assert(pair.first.angularMomentum==pair.second.angularMomentum);
        auto q=pair.first.orientation,p=pair.second.orientation;
        assert(q.x==p.x&&q.y==p.y&&q.z==p.z&&q.w==p.w);
    }
}
static LivingWaterScene replay(const WaterArea& area,int hz,bool powered,bool pilot=false){
    LivingWaterScene s(area);
    const auto initial=s.momentum();double humanWork=0,animalWork=0,pilotWork=0,peak=0,div=0;
    for(int i=0;i<2*hz;++i){
        auto ns=std::int64_t(i+1)*1000000000/hz-std::int64_t(i)*1000000000/hz;
        auto r=s.advance(std::chrono::nanoseconds(ns),[&](auto){return command(powered,pilot);});
        assert(!r.rejected&&!r.discarded);
        // Snapshot telemetry is last committed tick; peak only, not a frame-summed energy claim.
        humanWork=std::max(humanWork,s.last.humanWork);animalWork=std::max(animalWork,s.last.animalWork);
        pilotWork=std::max(pilotWork,s.last.pilotWork);div=std::max(div,s.last.divergence);
        auto p=s.momentum()-initial;peak=std::max(peak,std::hypot(p.x,p.z));
    }
    assert(s.clock.ticks()==240&&s.clock.fractionUnits()==0&&s.rejected==0);
    assert(div<=1e-8&&peak<1e-6);
    assert(s.ledger.committed==s.clock.ticks()&&s.ledger.peakDivergence>=div);
    assert(s.ledger.humanWork>=humanWork&&s.ledger.animalWork>=animalWork&&s.ledger.pilotWork>=pilotWork);
    if(powered)assert(humanWork>0&&animalWork>0);
    if(pilot)assert(pilotWork>0);
    else assert(pilotWork==0);
    std::cout<<std::setprecision(12)<<"LIVING_WATER hz="<<hz<<" powered="<<powered<<" pilot="<<pilot
       <<" hull_speed="<<length(s.hull.rigid.body.velocity)<<" human_speed="<<length(s.human.rigid.body.velocity)
       <<" max_horizontal_P_Ns="<<peak<<" divergence="<<div<<" peak_human_work_J="<<humanWork
       <<" peak_animal_work_J="<<animalWork<<" peak_pilot_work_J="<<pilotWork<<" total_human_work_J="<<s.ledger.humanWork
       <<" total_animal_work_J="<<s.ledger.animalWork<<" total_pilot_work_J="<<s.ledger.pilotWork<<"\n";
    return s;
}
int main(){
    std::cout<<std::unitbuf;
    scalevr::LabWorld world(true);WaterArea area(world);
    const auto idle=replay(area,72,false),active=replay(area,72,true);
    const auto b=replay(area,90,true),c=replay(area,120,true);
    same(active,b);same(active,c);
    std::cout<<"PASSIVE_DELTA m/s="<<length(active.hull.rigid.body.velocity-idle.hull.rigid.body.velocity)<<"\n";
    assert(length(active.hull.rigid.body.velocity-idle.hull.rigid.body.velocity)>1e-9);
    assert(length(active.human.rigid.body.velocity-idle.human.rigid.body.velocity)>1e-4);
    const auto piloted=replay(area,72,true,true);
    assert(length(piloted.hull.rigid.body.velocity-active.hull.rigid.body.velocity)>1e-4);
    LivingWaterScene failed(area);
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x)
        failed.water.velocity[LocalWater::index(x,y,z)]={std::sin(2*Pi*x/12)+.4*std::sin(6*Pi*x/12),0,0};
    const auto snapshot=failed;
    auto r=failed.advance(25ms,[](auto){return command(true,true);},1);
    assert(r.rejected&&r.stepped==0&&r.discarded==3&&failed.clock.ticks()==0&&failed.rejected==1);
    same(failed,snapshot);
    assert(failed.last.humanWork==0&&failed.last.pilotWork==0&&failed.lastReject==LivingWaterReject::Field);
    auto ok=failed.advance(25ms,[](auto){return command(true,true);});
    assert(!ok.rejected&&ok.stepped==3&&failed.clock.ticks()==3&&failed.clock.discardedTicks()==3);
    // A corrupt shared origin is rejected before any interpolation; the
    // rejected tick does not publish work, bodies, pressure or water velocity.
    LivingWaterScene bad(area);
    bad.water.origin.x=std::numeric_limits<double>::quiet_NaN();
    const auto invalid=bad;
    auto invalidResult=bad.advance(25ms,[](auto){return command(true,true);});
    assert(invalidResult.rejected&&invalidResult.stepped==0&&invalidResult.discarded==3);
    assert(bad.lastReject==LivingWaterReject::State&&std::isnan(bad.water.origin.x));
    same(bad,invalid);
    LivingWaterScene rejectedInput(area);
    const auto beforeInput=rejectedInput;
    auto inputResult=rejectedInput.advance(25ms,[](auto){
        auto x=command(true,true);x.pilot.surge=std::numeric_limits<double>::infinity();return x;
    });
    assert(inputResult.rejected&&inputResult.stepped==0&&inputResult.discarded==3);
    assert(rejectedInput.lastReject==LivingWaterReject::Input);
    same(rejectedInput,beforeInput);
    // A provider failure after one accepted tick preserves only that tick.
    // Retry from fresh controls, not from an unaccounted clock interval.
    LivingWaterScene provider(area),reference(area);
    auto stopped=provider.advance(25ms,[](auto tick){
        if(tick==1)throw std::runtime_error("test input unavailable");
        return command(true,true);
    });
    auto single=reference.advance(8333334ns,[](auto){return command(true,true);});
    assert(single.stepped==1&&!single.rejected);
    assert(stopped.rejected&&stopped.stepped==1&&stopped.discarded==2&&provider.clock.ticks()==1);
    assert(provider.lastReject==LivingWaterReject::Provider&&provider.rejected==1);
    same(provider,reference);
    auto resumed=provider.advance(25ms,[](auto){return command(true,true);});
    auto uninterrupted=reference.advance(25ms,[](auto){return command(true,true);});
    assert(resumed.stepped==3&&uninterrupted.stepped==3&&!resumed.rejected&&!uninterrupted.rejected);
    assert(provider.ledger.committed==4&&provider.clock.discardedTicks()==2);
    same(provider,reference);
    // A rejection after one accepted tick keeps the accepted tick and counts
    // only the rejected/unattempted due ticks as discarded.
    OceanClock clock;
    auto mid=clock.advance(25ms,[](auto id,double){return id==0?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;});
    assert(mid.rejected&&mid.stepped==1&&mid.discarded==2&&clock.ticks()==1);
    std::cout<<"PASS shared tracked-human/animal/hull field, causal response, exact cadence, whole-state rollback, accepted work ledger and rejected tick accounting\n";
}

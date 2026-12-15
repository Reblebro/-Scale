// Independent accepted contact ledger regression. No alternative integrator.
#include "../src/leviathan-living-water.hpp"
#include <iostream>
#include <iomanip>
using namespace leviathan;
using namespace std::chrono_literals;
namespace {
void need(bool b,const char* why){if(!b)throw std::runtime_error(why);}
LivingWaterScene fixture(const WaterArea& area){
    LivingWaterScene s(area);
    s.hull.rigid.angularMomentum={0,6800,0};
    s.hullContact=LivingWaterHullContact{{{0,0,-1},5.801},{0,.3,512,64}};
    return s;
}
LivingWaterInputs command(std::uint64_t){LivingWaterInputs x;x.animal={.6,0};x.pilot.surge=1.;return x;}
void same(const LivingWaterScene& a,const LivingWaterScene& b){
    for(auto pair:{std::pair{a.human.rigid,b.human.rigid},std::pair{a.animal.rigid,b.animal.rigid},std::pair{a.hull.rigid,b.hull.rigid}}){
        auto x=pair.first,y=pair.second;
        need(x.body.position==y.body.position&&x.body.velocity==y.body.velocity&&x.angularMomentum==y.angularMomentum,"body rollback");
        need(x.orientation.x==y.orientation.x&&x.orientation.y==y.orientation.y&&x.orientation.z==y.orientation.z&&x.orientation.w==y.orientation.w,"orientation rollback");
    }
    need(a.water.velocity==b.water.velocity&&a.flow.pressureImpulse==b.flow.pressureImpulse,"field rollback");
    need(a.animal.phase==b.animal.phase&&a.animal.angle==b.animal.angle,"actuator rollback");
    auto x=a.ledger,y=b.ledger;
    need(x.committed==y.committed&&x.humanWork==y.humanWork&&x.animalWork==y.animalWork&&x.pilotWork==y.pilotWork&&x.peakDivergence==y.peakDivergence,"work rollback");
    need(x.anchorImpulse==y.anchorImpulse&&x.anchorAngularImpulse==y.anchorAngularImpulse&&x.contactImpulses==y.contactImpulses&&x.contactEnergyChange==y.contactEnergyChange&&x.rotationEnergyChange==y.rotationEnergyChange&&x.peakHullPenetration==y.peakHullPenetration,"contact ledger rollback");
    need(a.last.hullContact.anchorReaction==b.last.hullContact.anchorReaction&&a.last.hullContact.impulses==b.last.hullContact.impulses&&a.last.pilotWork==b.last.pilotWork,"last report rollback");
}
}
int main(){try{
    std::cout<<std::setprecision(12);
    scalevr::LabWorld world(true);WaterArea area(world);
    auto a=fixture(area),ref=a;
    const auto r=a.advance(25ms,[](auto tick){
        if(tick==1)throw std::runtime_error("provider interrupted after contact");
        return command(tick);
    });
    need(r.rejected&&r.stepped==1&&r.discarded==2&&a.lastReject==LivingWaterReject::Provider,"partial contact frame");
    need(a.ledger.contactImpulses>0&&length(a.ledger.anchorImpulse)>0&&a.ledger.pilotWork>0,"first contact not real");
    need(ref.advance(8333334ns,command).stepped==1,"single reference");
    same(a,ref);
    // Force a later pressure rejection without clearing the nonzero accepted
    // contact history. Save the deliberately modified field as the trial baseline.
    for(int z=0;z<12;++z)for(int y=0;y<12;++y)for(int x=0;x<12;++x)
        a.water.velocity[LocalWater::index(x,y,z)]={std::sin(2*Pi*x/12)+.4*std::sin(6*Pi*x/12),0,0};
    auto before=a;
    auto rejected=a.advance(25ms,command,1);
    need(rejected.rejected&&rejected.stepped==0&&rejected.discarded==3&&a.lastReject==LivingWaterReject::Field,"later pressure rejection");
    same(a,before);
    need(a.clock.ticks()==1&&a.clock.discardedTicks()==5,"clock preserved accepted contact");
    // Recovery must match an uninterrupted accepted physical trial from
    // exactly the same committed baseline; elapsed wall time is not physics.
    auto recovered=a.advance(8333334ns,command),clean=before.advance(8333334ns,command);
    need(recovered.stepped==1&&!recovered.rejected&&clean.stepped==1,"contact recovery rejected");
    same(a,before);
    need(a.ledger.committed==2&&a.clock.ticks()==2&&a.clock.discardedTicks()==5,"recovery clock");
    need(a.ledger.anchorImpulse==ref.ledger.anchorImpulse+a.last.hullContact.anchorReaction,"reaction counted exactly once");
    need(a.ledger.pilotWork==ref.ledger.pilotWork+a.last.pilotWork,"actuator counted exactly once");
    std::cout<<"CONTACT_LEDGER committed="<<a.clock.ticks()<<" discarded="<<a.clock.discardedTicks()<<" impulses="<<a.ledger.contactImpulses<<" anchor_Ns="<<length(a.ledger.anchorImpulse)<<" pilot_J="<<a.ledger.pilotWork<<"\n";
    std::cout<<"PASS prior nonzero contact ledger survives provider and pressure failures; exact recovery\n";
}catch(const std::exception& ex){std::cerr<<"FAIL: "<<ex.what()<<"\n";return 1;}}

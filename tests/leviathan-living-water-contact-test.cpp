#include "../src/leviathan-living-water.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace std::chrono_literals;
static LivingWaterScene fixture(const WaterArea& area){
    LivingWaterScene s(area);
    s.hull.rigid.angularMomentum={0,6800,0};
    s.hullContact=LivingWaterHullContact{{{0,0,-1},5.801},{0,.3,512,64}};
    return s;
}
static LivingWaterInputs controls(std::uint64_t){
    LivingWaterInputs x;x.animal={.6,0};x.pilot.surge=1.;return x;
}
static void sameBody(const RigidSwimBody& a,const RigidSwimBody& b){
    assert(a.body.position==b.body.position&&a.body.velocity==b.body.velocity);
    assert(a.angularMomentum==b.angularMomentum&&a.orientation.x==b.orientation.x&&
           a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w);
}
static void samePhysical(const LivingWaterScene& a,const LivingWaterScene& b){
    sameBody(a.human.rigid,b.human.rigid);sameBody(a.animal.rigid,b.animal.rigid);sameBody(a.hull.rigid,b.hull.rigid);
    assert(a.animal.phase==b.animal.phase&&a.animal.angle==b.animal.angle);
    assert(a.water.velocity==b.water.velocity&&a.flow.pressureImpulse==b.flow.pressureImpulse);
    assert(a.ledger.committed==b.ledger.committed&&a.ledger.humanWork==b.ledger.humanWork&&
           a.ledger.animalWork==b.ledger.animalWork&&a.ledger.pilotWork==b.ledger.pilotWork);
    assert(a.ledger.peakDivergence==b.ledger.peakDivergence&&a.ledger.anchorImpulse==b.ledger.anchorImpulse&&
           a.ledger.anchorAngularImpulse==b.ledger.anchorAngularImpulse&&a.ledger.contactImpulses==b.ledger.contactImpulses);
    assert(a.ledger.contactEnergyChange==b.ledger.contactEnergyChange&&a.ledger.rotationEnergyChange==b.ledger.rotationEnergyChange&&
           a.ledger.peakHullPenetration==b.ledger.peakHullPenetration);
    assert(a.last.humanWork==b.last.humanWork&&a.last.animalWork==b.last.animalWork&&
           a.last.pilotWork==b.last.pilotWork&&a.last.divergence==b.last.divergence&&
           a.last.hullContact.anchorReaction==b.last.hullContact.anchorReaction&&
           a.last.hullContact.impulses==b.last.hullContact.impulses);
}
int main(){
    scalevr::LabWorld world(true);WaterArea area(world);
    auto scene=fixture(area),manual=scene;
    const auto initial=scene.momentum();
    const auto input=controls(0);double work{},wet{};PilotReport pilot;
    assert(trackedPhysicalTick(manual.human,manual.water,area,input.hands,input.sweep,work,wet));
    assert(manual.animal.step(manual.water,input.animal,Step).advanced);
    assert(manual.hull.applyForces(manual.water,input.pilot,pilot,Step));
    const auto contact=advanceRotatingBoxPlane(manual.hull.rigid,manual.hull.halfExtent,
        manual.hullContact->plane,Step,manual.hullContact->options);
    assert(contact.status==RotatingPlaneStatus::Accepted&&contact.impulses>0);
    assert(manual.flow.advance(manual.water,Step,.04,16,64).accepted);
    const auto accepted=scene.advance(8333334ns,controls);
    assert(!accepted.rejected&&accepted.stepped==1&&scene.ledger.committed==1);
    sameBody(scene.hull.rigid,manual.hull.rigid);sameBody(scene.human.rigid,manual.human.rigid);
    sameBody(scene.animal.rigid,manual.animal.rigid);
    assert(scene.water.velocity==manual.water.velocity&&scene.flow.pressureImpulse==manual.flow.pressureImpulse);
    assert(scene.ledger.anchorImpulse==contact.anchorReaction&&scene.ledger.anchorAngularImpulse==contact.anchorAngularReaction);
    assert(scene.ledger.contactImpulses==contact.impulses&&scene.ledger.contactEnergyChange==contact.contactEnergyChange);
    const auto residual=scene.momentum()+scene.ledger.anchorImpulse-initial;
    assert(std::hypot(residual.x,residual.z)<1e-6);
    assert(scene.ledger.peakHullPenetration<=contact.skin*.25&&scene.ledger.contactEnergyChange<=0);
    std::cout<<"ANCHOR horizontal_P_Ns="<<std::hypot(residual.x,residual.z)<<" impulses="<<contact.impulses
        <<" penetration_m="<<contact.maxPenetration<<" mechanical_loss_J="<<-contact.contactEnergyChange<<std::endl;
    // Fail before publication after actual human/animal/hull force staging.
    for(bool overlap:{false,true}){
        auto rejected=fixture(area);
        if(overlap)rejected.hullContact->plane.offset=5.7;
        else rejected.hullContact->options.maxSubsteps=1;
        const auto old=rejected;
        const auto failed=rejected.advance(25ms,controls);
        assert(failed.rejected&&failed.stepped==0&&failed.discarded==3&&rejected.clock.ticks()==0);
        assert(rejected.lastReject==LivingWaterReject::HullContact);
        samePhysical(rejected,old);
    }
    // Verify pressure rejection after valid contact also discards its reaction.
    auto pressure=fixture(area);
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x)
        pressure.water.velocity[LocalWater::index(x,y,z)]={std::sin(2*Pi*x/12)+.4*std::sin(6*Pi*x/12),0,0};
    const auto oldPressure=pressure;
    auto pressureOK=pressure.advance(8333334ns,controls);
    assert(!pressureOK.rejected&&pressureOK.stepped==1&&pressure.ledger.contactImpulses>0);
    pressure=oldPressure;
    auto pressureFail=pressure.advance(25ms,controls,1);
    assert(pressureFail.rejected&&pressureFail.stepped==0&&pressureFail.discarded==3);
    assert(pressure.lastReject==LivingWaterReject::Field);
    samePhysical(pressure,oldPressure);
    // No contact option preserves the free hull path and zero anchor ledger.
    LivingWaterScene free(area);
    auto freeOK=free.advance(8333334ns,controls);
    assert(!freeOK.rejected&&free.ledger.committed==1&&free.ledger.anchorImpulse==Vec{}&&free.ledger.contactImpulses==0);
    std::cout<<"PASS single shared tick with rotating hull mechanical contact, anchor accounting and contact/pressure rollback\n";
}

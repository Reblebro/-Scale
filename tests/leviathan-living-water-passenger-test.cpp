#include "../src/leviathan-living-water.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static void equalActor(const RigidSwimBody& a,const RigidSwimBody& b){
    assert(a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum);
    assert(a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w);
}
static void samePhysical(const LivingWaterScene& a,const LivingWaterScene& b){
    equalActor(a.human.rigid,b.human.rigid);equalActor(a.animal.rigid,b.animal.rigid);equalActor(a.hull.rigid,b.hull.rigid);
    assert(a.water.velocity==b.water.velocity&&a.water.origin==b.water.origin&&a.passengerAnchor==b.passengerAnchor);
    assert(a.clock.ticks()==b.clock.ticks()&&a.ledger.committed==b.ledger.committed&&a.ledger.pilotWork==b.ledger.pilotWork);
}
int main(){
    scalevr::LabWorld world(true);WaterArea area(world);
    LivingWaterScene scene(area);
    scene.human.rigid.body.position=scene.hull.rigid.body.position+LivingWaterScene::PassengerPort;
    LivingWaterInputs attach;attach.passenger=PassengerAction::Attach;attach.pilot.surge=.1;
    const auto original=scene;
    // Late pressure refusal must not leak an attachment, body or field.
    auto reject=scene.advance(std::chrono::milliseconds(9),[&](auto){return attach;},0);
    assert(reject.rejected&&scene.lastReject==LivingWaterReject::Field);samePhysical(scene,original);
    scene=original;
    auto accepted=scene.advance(std::chrono::milliseconds(9),[&](auto){return attach;});
    assert(!accepted.rejected&&accepted.stepped==1&&scene.passengerAnchor);
    const auto seated=scene;
    LivingWaterInputs detach;detach.passenger=PassengerAction::Detach;
    reject=scene.advance(std::chrono::milliseconds(9),[&](auto){return detach;},0);
    assert(reject.rejected&&scene.lastReject==LivingWaterReject::Field);samePhysical(scene,seated);
    scene=seated;
    scene.hullContact=LivingWaterHullContact{{{1,0,0},20.},{}};
    reject=scene.advance(std::chrono::milliseconds(9),[](auto){return LivingWaterInputs{};});
    assert(reject.rejected&&scene.lastReject==LivingWaterReject::Passenger);samePhysical(scene,seated);
    std::cout<<"PASS attachment and release rollback under late pressure failure; incompatible contact rejected atomically\n";
}

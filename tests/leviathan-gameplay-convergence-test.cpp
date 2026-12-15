#include "../src/leviathan-terrain-scene-guard.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace std::chrono_literals;
static void bodySame(const RigidSwimBody& a,const RigidSwimBody& b){
    assert(a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum);
    assert(a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w);
}
static void same(const LivingWaterScene& a,const LivingWaterScene& b){
    bodySame(a.human.rigid,b.human.rigid);bodySame(a.animal.rigid,b.animal.rigid);bodySame(a.hull.rigid,b.hull.rigid);
    assert(a.animal.phase==b.animal.phase&&a.water.velocity==b.water.velocity&&a.flow.pressureImpulse==b.flow.pressureImpulse);
    assert(a.passengerAnchor==b.passengerAnchor&&a.clock.ticks()==b.clock.ticks()&&a.ledger.committed==b.ledger.committed);
    assert(a.ledger.anchorImpulse==b.ledger.anchorImpulse&&a.ledger.contactImpulses==b.ledger.contactImpulses&&a.ledger.pilotWork==b.ledger.pilotWork);
}
int main(){
    scalevr::LabWorld world(true);world.base.fill(-2.);
    WaterArea area(world);
    LivingWaterScene contact(area);contact.hull.rigid.body.position={0,-.699,-4};
    contact.hull.rigid.body.velocity={0,-1,0};
    contact.terrainContact=LivingWaterTerrainContact{&world,{0,0,512,64}};
    LivingWaterInputs input;input.pilot.surge=.3;input.animal={.6,0};
    const auto old=contact;
    // Reject on the second guard call after the actual bed response. No
    // accepted contact impulse, body, field or tick is allowed to leak.
    unsigned calls=0;
    auto late=[&](const auto&...){return ++calls==1;};
    auto fail=contact.advanceGuarded(8333334ns,[&](auto){return input;},late);
    assert(fail.rejected&&calls==2&&contact.lastReject==LivingWaterReject::Geometry);same(contact,old);
    auto accept=contact.advance(8333334ns,[&](auto){return input;});
    assert(!accept.rejected&&accept.stepped==1&&contact.ledger.contactImpulses>0);
    assert(contact.last.terrainContact.status==CanonicalHullStatus::Accepted);
    // The same callback boundary also encloses passenger attachment.
    LivingWaterScene passenger(area);
    passenger.human.rigid.body.position=passenger.hull.rigid.body.position+LivingWaterScene::PassengerPort;
    LivingWaterInputs attach;attach.passenger=PassengerAction::Attach;attach.pilot.surge=.1;
    const auto prior=passenger;
    calls=0;fail=passenger.advanceGuarded(8333334ns,[&](auto){return attach;},late);
    assert(fail.rejected&&calls==2&&passenger.lastReject==LivingWaterReject::Geometry);same(passenger,prior);
    // Contact/constraint composition is not yet implemented. Explicitly
    // refuse both attach into terrain contact mode and later contact while attached.
    passenger.terrainContact=LivingWaterTerrainContact{&world,{}};
    fail=passenger.advance(8333334ns,[&](auto){return attach;});
    assert(fail.rejected&&passenger.lastReject==LivingWaterReject::Passenger);same(passenger,prior);
    passenger=prior;
    accept=passenger.advance(8333334ns,[&](auto){return attach;});
    assert(!accept.rejected&&accept.stepped==1&&passenger.passengerAnchor);
    const auto attached=passenger;
    passenger.terrainContact=LivingWaterTerrainContact{&world,{}};
    fail=passenger.advance(8333334ns,[](auto){return LivingWaterInputs{};});
    assert(fail.rejected&&passenger.lastReject==LivingWaterReject::Passenger);same(passenger,attached);
    std::cout<<"PASS single clock, canonical bed contact and passenger guarded rollback; unsupported joint/contact mode refuses atomically\n";
}

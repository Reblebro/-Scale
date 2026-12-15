#include "../src/leviathan-sub-contact.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace leviathan;
int main(){
    const HullPlane wall{{-1,0,0},-4.,0.,.5};
    PilotedSub fast;
    LocalWater water;
    fast.rigid.body.drag=0;
    fast.rigid.body.velocity={400,0,0};
    const double radius=length(fast.halfExtent);
    const double hit=(4.-radius)/400.;
    const Vec initialP=fast.rigid.body.momentum();
    const double initialE=fast.rigid.energy();
    HullContactReport impact;
    assert(stepHullPlane(fast,water,{},wall,impact));
    assert(impact.hit&&impact.contact.accepted);
    assert(std::abs(impact.impactTime-hit)<1e-12);
    assert(std::abs(fast.rigid.body.velocity.x+200.)<1e-10);
    assert(std::abs(fast.rigid.body.position.x-(4.-radius-200.*(Step-hit)))<1e-10);
    const double residual=length(fast.rigid.body.momentum()+impact.contact.anchorReaction-initialP);
    assert(residual<1e-7);
    assert(std::abs(fast.rigid.energy()/initialE-.25)<1e-12);
    // Actual continuous thruster force presses against a wall for 120 ticks.
    // The body remains on the permitted side; tangential input permits sliding.
    PilotedSub driven;
    LocalWater field;
    driven.rigid.body.position.x=4.-length(driven.halfExtent);
    OceanClock clock;
    unsigned contacts=0;
    double work=0.,maxPenetration=0.;
    const auto start=driven.rigid.body.position;
    for(int i=0;i<120;++i){
        const auto frame=clock.advance(std::chrono::nanoseconds(i%3==2?8333334:8333333),[&](auto,double dt){
            HullContactReport r;
            assert(stepHullPlane(driven,field,{.2,1.},{{-1,0,0},-4.,0.,0.},r,dt));
            contacts+=r.hit;work+=r.pilot.positiveWork;
            maxPenetration=std::max(maxPenetration,driven.rigid.body.position.x+length(driven.halfExtent)-4.);
        });
        assert(frame.discarded==0);
    }
    assert(clock.ticks()==120&&contacts>0&&work>0);
    assert(maxPenetration<1e-9&&driven.rigid.body.position.z<start.z-.01);
    // Invalid field/overlapping geometry must not modify hull or water.
    PilotedSub rejected;
    LocalWater bad;
    bad.velocity[0].x=std::numeric_limits<double>::quiet_NaN();
    const auto before=rejected.rigid.body.position;
    PilotReport p;
    assert(!rejected.step(bad,{1},p));
    assert(rejected.rigid.body.position==before&&rejected.rigid.body.velocity==Vec{}&&std::isnan(bad.velocity[0].x));
    LocalWater clear;
    const auto original=clear.velocity;
    rejected.rigid.body.position.x=4.;
    assert(!stepHullPlane(rejected,clear,{1},wall,impact));
    assert(rejected.rigid.body.position.x==4.&&clear.velocity==original&&impact.pilot.positiveWork==0.);
    // Valid but extreme finite angular momentum causes the midpoint
    // integrator to reject overflow; the force transaction must not commit.
    rejected=PilotedSub{};
    rejected.rigid.inertia={1e-300,1e-300,1e-300};
    rejected.rigid.angularMomentum={1e300,0,0};
    assert(!rejected.step(clear,{1},p));
    assert(rejected.rigid.body.position==before&&rejected.rigid.body.velocity==Vec{}&&clear.velocity==original);
    std::cout<<"PASS swept hull plane, anchored impulse, actual sustained pilot contact, sliding, exact clock and rollback\n";
    std::cout<<"impact time s="<<hit<<" anchored momentum residual N*s="<<residual<<" energy fraction="<<fast.rigid.energy()/initialE<<"\n";
    std::cout<<"120 ticks contacts="<<contacts<<" max penetration m="<<maxPenetration<<" tangential travel m="<<start.z-driven.rigid.body.position.z<<" work J="<<work<<"\n";
}

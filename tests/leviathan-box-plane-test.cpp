#include "../src/leviathan-box-plane.hpp"
#include "../src/leviathan-piloted-sub.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace leviathan;
struct Replay {
    Vec position{},velocity{},reaction{};
    double maxPenetration{},maxMomentumError{},maxEnergyGain{},work{};
    unsigned contacts{},ticks{};
};
static Replay pilotWall(int hz){
    // Explicit controlled inviscid reference: real W11 motors, fluid
    // reaction and neutral buoyancy, zero drag to isolate wall response.
    // No production hull parameter change. No rotating-box CCD claim.
    LocalWater water;
    PilotedSub sub;sub.rigid.body.drag=0;
    const StaticPlane wall{{0,0,-1},1.85};
    const auto initial=sub.rigid.body.momentum()+water.momentum();
    Replay out;Vec external{};
    OceanClock clock;
    std::int64_t previous=0;
    for(int frame=1;frame<=2*hz;++frame){
        const auto now=std::int64_t(frame)*1000000000/hz;
        auto result=clock.advance(std::chrono::nanoseconds(now-previous),[&](std::uint64_t tick,double dt){
            const auto beforeGravity=sub.rigid.body.momentum();
            const auto command=PilotCommand{tick<180?1.:-1.};
            const auto motors=sub.actuate(water,command,dt);
            sub.passiveDrag(water,dt);
            assert(motors.wetThrusters==2&&motors.positiveWork<=sub.power*dt+1e-8);
            out.work+=motors.positiveWork;
            const auto preHydro=sub.rigid.body.momentum();
            const Vec buoyant{0,water.density*sub.rigid.body.volume*Gravity*sub.rigid.body.submerged(),0};
            sub.rigid.angularMomentum+=cross(scalevr::rotate(sub.rigid.orientation,sub.buoyancyOffset),buoyant)*dt;
            hydrostatics(sub.rigid.body,water,dt);
            external+=sub.rigid.body.momentum()-preHydro;
            // Translation-only witness: no angular motion is masked to
            // make the fixed-orientation sweep applicable.
            assert(length(sub.rigid.angularMomentum)<1e-9);
            const auto event=sweepBoxPlaneLinear(sub.rigid,sub.halfExtent,wall,dt);
            assert(event.valid&&event.initialSeparation>=-1e-10);
            if(event.hit){
                assert(sub.rigid.advance(event.time));
                auto contact=event.contact;
                contact.friction=0.;
                const auto response=solveContact(sub.rigid,nullptr,contact);
                assert(response.accepted);
                out.reaction+=response.anchorReaction;
                if(response.normalImpulse>0)++out.contacts;
                out.maxEnergyGain=std::max(out.maxEnergyGain,response.kineticChange);
                assert(length(sub.rigid.angularMomentum)<1e-9);
                assert(sub.rigid.advance(dt-event.time));
            }else assert(sub.rigid.advance(dt));
            const auto support=boxPlaneSupport(sub.rigid,sub.halfExtent,wall);
            assert(support);
            out.maxPenetration=std::max(out.maxPenetration,-support->separation);
            out.maxMomentumError=std::max(out.maxMomentumError,
                length(sub.rigid.body.momentum()+water.momentum()+out.reaction-initial-external));
            assert(sub.rigid.valid()&&finite(beforeGravity));
            ++out.ticks;
        });
        assert(result.discarded==0);
        previous=now;
    }
    out.position=sub.rigid.body.position;out.velocity=sub.rigid.body.velocity;
    assert(clock.ticks()==240&&out.ticks==240&&out.contacts>100);
    assert(out.reaction.z<0&&out.velocity.z>0&&out.position.z>-.05);
    assert(out.maxPenetration<1e-10&&out.maxMomentumError<1e-7&&out.maxEnergyGain<1e-8);
    return out;
}
int main(){
    RigidSwimBody body;
    body.body.position={};body.body.velocity={20,0,0};
    body.body.mass=2;body.inertia={2,3,4};
    body.orientation={0,std::sin(Pi/8),0,std::cos(Pi/8)};
    const Vec half{1,.5,2};
    const double extent=3/std::sqrt(2.);
    const StaticPlane wall{{1,0,0},extent+.1};
    auto support=boxPlaneSupport(body,half,wall);
    assert(support&&support->count==2&&std::abs(support->separation-.1)<1e-12);
    assert(std::abs(support->point.x-extent)<1e-12&&std::abs(support->point.z-1/std::sqrt(2.))<1e-12);
    assert(!boxPlaneContact(body,half,wall));
    auto event=sweepBoxPlaneLinear(body,half,wall);
    assert(event.valid&&event.hit&&std::abs(event.time-.005)<1e-12);
    assert(body.advance(event.time));
    const auto p=body.body.momentum(),l=body.angularMomentum+cross(body.body.position,p);
    const auto response=solveContact(body,nullptr,event.contact);
    assert(response.accepted&&response.normalImpulse>0&&body.angularMomentum.y<0);
    assert(length(body.body.momentum()-p+response.anchorReaction)<1e-12);
    const auto afterL=body.angularMomentum+cross(body.body.position,body.body.momentum());
    assert(length(afterL-l+cross(event.contact.point,response.anchorReaction))<1e-12);
    assert(response.kineticChange<0);
    // Separation and query validity are different from no collision.
    body.body.position={};body.body.velocity={0,20,0};
    auto miss=sweepBoxPlaneLinear(body,half,wall);
    assert(miss.valid&&!miss.hit);
    assert(!sweepBoxPlaneLinear(body,half,{{2,0,0},0}).valid);
    assert(!sweepBoxPlaneLinear(body,{0,.5,2},wall).valid);
    assert(!sweepBoxPlaneLinear(body,half,wall,std::numeric_limits<double>::quiet_NaN()).valid);
    // Actual hull with default drag, independently witness an instantaneous
    // wall reaction after W11 passive drag without a second pose advance.
    PilotedSub hull;LocalWater current;
    hull.rigid.body.position={0,-12,-.05};
    hull.rigid.body.velocity={.25,0,-.5};
    const StaticPlane front{{0,0,-1},1.85};
    const auto before=hull.rigid.body.momentum()+current.momentum();
    hull.passiveDrag(current,Step);
    assert(length(hull.rigid.body.momentum()+current.momentum()-before)<1e-8);
    // Construct a plane exactly at this pose's support (roundoff-safe).
    const auto face=boxPlaneSupport(hull.rigid,hull.halfExtent,front);
    assert(face&&std::abs(face->separation)<1e-12);
    const StaticPlane exact{{0,0,-1},front.offset-1e-13};
    auto contact=boxPlaneContact(hull.rigid,hull.halfExtent,exact,0);
    assert(contact);
    const auto dragContact=solveContact(hull.rigid,nullptr,*contact);
    assert(dragContact.accepted&&dragContact.normalImpulse>0);
    assert(length(hull.rigid.body.momentum()+current.momentum()+dragContact.anchorReaction-before)<1e-8);
    const auto a=pilotWall(72),b=pilotWall(90),c=pilotWall(120);
    assert(a.position==b.position&&b.position==c.position&&a.velocity==b.velocity&&b.velocity==c.velocity);
    assert(a.reaction==b.reaction&&b.reaction==c.reaction);
    std::cout<<"PASS rotated box support, translational TOI, off-center torque, actual W11 passive drag and pilot wall/reverse at 72/90/120 Hz\n";
    std::cout<<"pilot ticks "<<a.ticks<<"; wall contacts "<<a.contacts<<"; anchor impulse "<<length(a.reaction)
        <<" N s; peak penetration "<<a.maxPenetration<<" m; momentum residual "<<a.maxMomentumError
        <<" N s; positive contact energy error "<<a.maxEnergyGain<<" J; actuator work "<<a.work<<" J\n";
}

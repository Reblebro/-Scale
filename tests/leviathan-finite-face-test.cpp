#include "../src/leviathan-finite-face.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static Vec totalAngular(const RigidSwimBody& b){
    return b.angularMomentum+cross(b.body.position,b.body.momentum());
}
int main(){
    const Box box{{0,-.5,-.5},{1,.5,.5}};
    const Vec half{.25,.25,.25};
    RigidSwimBody b;b.body.mass=2;b.inertia={1,1,1};
    b.body.position={-2,0,0};b.body.velocity={400,0,0};
    auto event=finiteFaceImpact(b,half,box,Step,0,.5);
    assert(event&&std::abs(event->time-.004375)<1e-12&&event->contact.point==Vec{});
    assert(b.advance(event->time));
    const auto p=b.body.momentum();const double energy=b.energy();
    auto impulse=solveContact(b,nullptr,event->contact);
    assert(impulse.accepted&&b.body.velocity.x==-200&&b.angularMomentum==Vec{});
    assert(length(b.body.momentum()-p+impulse.anchorReaction)<1e-12);
    assert(std::abs(b.energy()/energy-.25)<1e-12);
    assert(b.advance(Step-event->time));
    assert(sweepFiniteBox(b,half,box).kind==FiniteSweepKind::Clear);
    // A partially overlapping support face has a different physical lever
    // arm from the whole box face. Use the actual common contact rectangle.
    b.body.position={-2,.6,0};b.body.velocity={400,0,0};b.angularMomentum={};
    event=finiteFaceImpact(b,half,box);
    assert(event&&std::abs(event->contact.point.y-.425)<1e-12);
    assert(b.advance(event->time));
    const auto p2=b.body.momentum(),l2=totalAngular(b);
    impulse=solveContact(b,nullptr,event->contact);
    assert(impulse.accepted&&impulse.normalImpulse>0&&b.angularMomentum.z<0);
    assert(length(b.body.momentum()-p2+impulse.anchorReaction)<1e-12);
    assert(length(totalAngular(b)-l2+cross(event->contact.point,impulse.anchorReaction))<1e-12);
    assert(impulse.kineticChange<0);
    b.body.position={-2,.751,0};b.body.velocity={400,0,0};b.angularMomentum={};
    assert(!finiteFaceImpact(b,half,box));
    b.body.position={-2,0,0};b.orientation={0,std::sin(Pi/8),0,std::cos(Pi/8)};
    assert(!finiteFaceImpact(b,half,box));
    b.orientation={0,std::sin(Pi/4),0,std::cos(Pi/4)};
    auto permuted=alignedWorldHalf(b,{.1,.2,.3});
    assert(permuted&&length(*permuted-Vec{.3,.2,.1})<1e-12);
    // Authoritative finite construction, no CPU mesh, actual world edit.
    scalevr::LabWorld world(true);int id=-1;
    for(int z=2;z<scalevr::GridSide-2&&id<0;++z)for(int x=2;x<scalevr::GridSide-2&&id<0;++x)
        if(world.roof(x,z).high()-world.roof(x,z).low()<=.5)id=z*scalevr::GridSide+x;
    assert(id>=0);world.resources=scalevr::BlockCost;
    assert(world.build(id,1,{0,100,100}));
    const auto obstacle=world.blockBox(id%scalevr::GridSide,id/scalevr::GridSide);
    b.orientation={};b.body.position={obstacle.lo.x-.6,(obstacle.lo.y+obstacle.hi.y)*.5,
        (obstacle.lo.z+obstacle.hi.z)*.5};b.body.velocity={120,0,0};b.angularMomentum={};
    const auto candidate=sweepConstruction(world,b,{.1,.1,.1});
    assert(candidate.valid&&candidate.block==id&&candidate.kind==FiniteSweepKind::Touch);
    auto actual=finiteFaceImpact(b,{.1,.1,.1},obstacle,Step,0,1);
    assert(actual&&actual->time==candidate.time&&b.advance(actual->time));
    const auto before=b.body.momentum();
    impulse=solveContact(b,nullptr,actual->contact);
    assert(impulse.accepted&&std::abs(b.body.velocity.x+120)<1e-12);
    const double residual=length(b.body.momentum()-before+impulse.anchorReaction);
    assert(residual<1e-12&&length(b.angularMomentum)<1e-12&&b.advance(Step-actual->time));
    assert(sweepConstruction(world,b,{.1,.1,.1}).kind==FiniteSweepKind::Clear&&world.terrain.empty());
    std::cout<<"PASS finite support overlap, centered rebound, asymmetric reaction torque, rotated refusal and actual construction rebound\n";
    std::cout<<"actual block anchored momentum residual "<<residual<<" N s\n";
}

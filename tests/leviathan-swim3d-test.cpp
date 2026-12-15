#include "../src/leviathan-swim3d.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static Vec angular(const RigidSwimBody& b,const LocalWater& w){
    return b.angularMomentum+cross(b.body.position,b.body.momentum())+angularMomentumWater(w);
}
int main(){
    LocalWater water;RigidSwimBody b;
    auto initial=angular(b,water);
    auto report=pointImpulse(b,water,{.4,.2,0},{0,0,-1},1000,3);
    assert(report.impulse>0&&report.work<=3+1e-8);
    assert(length(b.angularMomentum)>0);
    assert(length(b.body.momentum()+water.momentum())<1e-8);
    assert(length(angular(b,water)-initial)<1e-7);
    double e=b.energy()+water.kineticEnergy();
    auto sample=water.sample(b.body.position+Vec{.4,.2,0});assert(sample);
    Vec relative=b.pointVelocity({.4,.2,0})-sample->velocity;
    pointImpulse(b,water,{.4,.2,0},relative*(-1.),1000,0);
    assert(b.energy()+water.kineticEnergy()<=e+1e-9);
    assert(length(angular(b,water)-initial)<1e-7);
    Swim3D idle;LocalWater still;
    for(int i=0;i<120;++i)assert(idle.step(still,{}));
    assert(length(idle.rigid.body.velocity)<1e-10&&length(idle.rigid.angularMomentum)<1e-10);
    Swim3D swimmer;LocalWater pool;
    Stroke3 cmd{};cmd[0]={1.5,.9,.7,.3};
    for(int i=0;i<80;++i){
        assert(swimmer.step(pool,cmd));
        assert(swimmer.positiveWork<=Swim3D::Power*Step+1e-8);
        assert(length(swimmer.rigid.body.momentum()+pool.momentum())<1e-7);
    }
    assert(length(swimmer.rigid.angularMomentum)>1e-5);
    assert(std::abs(swimmer.rigid.orientation.x)+std::abs(swimmer.rigid.orientation.y)+std::abs(swimmer.rigid.orientation.z)>1e-5);
    auto pose=paddle(swimmer.dimensions,0,swimmer.joints[0]);
    assert(std::abs(length(pose.limb.joint-pose.limb.root)-swimmer.dimensions.upperArm)<1e-9);
    assert(std::abs(length(pose.limb.end-pose.limb.joint)-swimmer.dimensions.forearm)<1e-9);
    assert(std::abs(length(pose.normal)-1)<1e-9);
    auto a=paddle(swimmer.dimensions,0,{1,.6,.4,0});
    auto f=paddle(swimmer.dimensions,0,{1,.6,.4,Pi/2});
    assert(std::abs(dot(a.normal,f.normal))<1e-9);
    auto clamped=anatomical({99,99,-99,99},true);
    assert(clamped.swing==2.8&&clamped.spread==1.65&&clamped.bend==0&&clamped.feather==Pi/2);
    std::cout<<"PASS point impulse linear/angular momentum, work limits, passive dissipation, 3D anatomical strokes, paddle feathering and physical rotation\n";
}

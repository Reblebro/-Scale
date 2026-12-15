#include "../src/leviathan-human-mesh.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
int main(){
    LocalWater water;HumanSwimmer swimmer;
    auto rest=swimmer.skeleton();
    for(int i=0;i<120;++i)assert(swimmer.step(water,{}));
    assert(length(swimmer.body.velocity)<1e-10);
    HumanCommand cmd{};cmd[0]={1.4,.4};cmd[1]={1.4,.4};cmd[2]={-.5,.7};cmd[3]={.6,.4};
    for(int i=0;i<90;++i){
        assert(swimmer.step(water,cmd));
        if(i==0)assert(std::abs(swimmer.joints[0].swing)<=HumanSwimmer::ArmRate*Step+1e-10);
    }
    assert(length(swimmer.body.velocity)>1e-5);
    assert(length(swimmer.body.momentum()+water.momentum())<1e-6);
    auto limbs=swimmer.skeleton();
    assert(std::abs(length(limbs[0].joint-limbs[0].root)-swimmer.dimensions.upperArm)<1e-10);
    assert(std::abs(length(limbs[2].end-limbs[2].joint)-swimmer.dimensions.shin)<1e-10);
    assert(limbs[0].end!=rest[0].end);
    cmd[0].swing=100;cmd[0].bend=-100;
    for(int i=0;i<120;++i)assert(swimmer.step(water,cmd));
    assert(swimmer.joints[0].swing<=2.8+1e-9&&swimmer.joints[0].bend>=0);
    assert(length(swimmer.body.momentum()+water.momentum())<1e-5);
    auto mesh=johnProxy();
    assert(mesh.indices.size()%3==0&&mesh.indices.size()/3>=8192);
    for(auto i:mesh.indices)assert(i<mesh.vertices.size());
    for(auto v:mesh.vertices)assert(finite(v.position)&&finite(v.normal)&&std::abs(length(v.normal)-1)<1e-8&&v.bone<16);
    for(size_t i=0;i<mesh.indices.size();i+=3){
        auto a=mesh.vertices[mesh.indices[i]],b=mesh.vertices[mesh.indices[i+1]],c=mesh.vertices[mesh.indices[i+2]];
        assert(length(cross(b.position-a.position,c.position-a.position))>1e-10);
        assert(dot(cross(b.position-a.position,c.position-a.position),a.normal+b.normal+c.normal)>0);
    }
    std::cout<<"PASS human joint limits, limb geometry, paddle-water momentum, neutral idle, indexed mesh topology: "<<mesh.vertices.size()<<" vertices, "<<mesh.indices.size()/3<<" triangles\n";
}

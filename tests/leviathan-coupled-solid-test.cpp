#include "../src/leviathan-solid-water.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static bool inside(int i){const int s=LocalWater::Side;return i%s>=4&&i%s<8&&i/s%s>=4&&i/s%s<8&&i/(s*s)>=4&&i/(s*s)<8;}
static Vec freeMomentum(const LocalWater& w){Vec p{};for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)if(!inside(i)&&!inside(WaterFlow::neighbor(i,a,1)))p[a]+=w.cellMass*w.velocity[i][a];return p;}
int main(){
    for(double mass:{100.,20000.,1e6})for(int axis=0;axis<3;++axis){
        SolidWater wall;assert(wall.setBox({4,4,4},{8,8,8},{}));
        LocalWater w;Body b;b.mass=mass;b.velocity[axis]=.75;
        const auto old=w.velocity;const auto bv=b.velocity;
        assert(!wall.projectCoupled(w,b,1).accepted&&w.velocity==old&&b.velocity==bv);
        const auto p0=freeMomentum(w);const auto report=wall.projectCoupled(w,b);
        assert(report.accepted&&report.after<3e-8&&report.energyAfter<=report.energyBefore+1e-8);
        assert(b.velocity[axis]>0.&&b.velocity[axis]<bv[axis]);
        assert(length(freeMomentum(w)-p0+report.bodyImpulse)<1e-5);
        assert(length((b.velocity-bv)*mass-report.bodyImpulse)<1e-6);
        for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)if(inside(i)!=inside(WaterFlow::neighbor(i,a,1)))assert(w.velocity[i][a]==b.velocity[a]);
        std::cout<<"mass="<<mass<<" axis="<<axis<<" speed="<<b.velocity[axis]<<" divergence="<<report.after<<" residual="<<report.momentumResidual<<" J="<<report.bodyImpulse[axis]<<" iterations="<<report.iterations<<"\n";
    }
    SolidWater wall;assert(wall.setBox({4,4,4},{8,8,8},{}));
    LocalWater w;Body b;b.velocity={.5,-.3,.2};w.velocity.fill(b.velocity);
    auto report=wall.projectCoupled(w,b);assert(report.accepted&&report.before==0.&&report.bodyImpulse==Vec{});
    LocalWater still;Body rest;report=wall.projectCoupled(still,rest);assert(report.accepted&&report.bodyImpulse==Vec{});
    // A current accelerates a body without direct thrust.
    LocalWater current;current.velocity.fill({.75,0,0});Body passive;passive.mass=20000.;
    report=wall.projectCoupled(current,passive);assert(report.accepted&&passive.velocity.x>0.&&passive.velocity.x<.75);
    std::cout<<"passive current speed="<<passive.velocity.x<<" residual="<<report.momentumResidual<<"\n";
}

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
    // Galilean shift: same relative state must produce the same impulse.
    SolidWater a,bound;assert(a.setBox({4,4,4},{8,8,8},{}));assert(bound.setBox({4,4,4},{8,8,8},{}));
    LocalWater x,y;Body bx,by;bx.mass=by.mass=20000.;bx.velocity={.75,-.2,.1};
    const Vec shift={.4,.3,-.5};by.velocity=bx.velocity+shift;y.velocity.fill(shift);
    const auto ax=a.projectCoupled(x,bx),ay=bound.projectCoupled(y,by);
    std::cerr<<"shift accepted="<<ax.accepted<<","<<ay.accepted<<" error="<<length(ax.bodyImpulse-ay.bodyImpulse)<<" residual="<<ax.after<<","<<ay.after<<"\n";
    assert(ax.accepted&&ay.accepted&&length(ax.bodyImpulse-ay.bodyImpulse)<1e-5);
    assert(length(by.velocity-bx.velocity-shift)<1e-8);
    double maxShiftError=0.;
    for(int i=0;i<LocalWater::Count;++i)for(int k=0;k<3;++k)
        if(!inside(i)&&!inside(WaterFlow::neighbor(i,k,1)))
            maxShiftError=std::max(maxShiftError,std::abs(y.velocity[i][k]-x.velocity[i][k]-shift[k]));
    assert(maxShiftError<1e-8);
    // Already compatible velocities must not accumulate extra pressure kicks.
    const Vec settled=bx.velocity;double maxKick=0.;
    for(int i=0;i<120;++i){const auto again=a.projectCoupled(x,bx);assert(again.accepted);maxKick=std::max(maxKick,length(again.bodyImpulse));}
    assert(length(bx.velocity-settled)<1e-8);
    std::cout<<"translation field error="<<maxShiftError<<" m/s; 120 re-projections max kick="<<maxKick<<" N*s\n";
}

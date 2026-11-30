#include "../src/gyro-controls.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <limits>
int main(){
    gamepad::GyroMotion filter;
    const std::array<float,3> motion{.45f,-.65f,.10f};
    auto d=filter.step(motion,1./60.,.8,false);
    assert(d.yaw==0 && d.pitch==0); // optional control is off by default
    d=filter.step({.01f,-.01f,.01f},1./60.,1.,true);
    assert(d.yaw==0 && d.pitch==0); // sensor bias deadzone
    d=filter.step(motion,1./60.,.8,true);
    assert(d.yaw>0 && d.pitch<0); // aim direction in radian deltas
    assert(std::abs(d.yaw)<.02 && std::abs(d.pitch)<.02);
    for(int i=0;i<50;++i)filter.step(motion,1./60.,.8,true);
    d=filter.step(motion,1./60.,.8,true);
    assert(d.yaw>0 && std::abs(d.yaw)<.02); // no unbounded integration
    d=filter.step({0,0,0},1./60.,.8,true);
    assert(d.yaw==0 && d.pitch==0); // no drift after movement stops
    const float nan=std::numeric_limits<float>::quiet_NaN();
    d=filter.step({nan,0,0},1./60.,1.,true);
    assert(d.yaw==0 && d.pitch==0);
    d=filter.step(motion,.20,1.,true); // frame hitch discarded
    assert(d.yaw==0 && d.pitch==0);
    d=filter.step({100.f,-100.f,0.f},1./60.,2.,true);
    assert(std::abs(d.yaw)<.25 && std::abs(d.pitch)<.25); // clamped
    filter.reset();
    d=filter.step({0,0,0},1./60.,1.,true);
    assert(d.yaw==0 && d.pitch==0);
}

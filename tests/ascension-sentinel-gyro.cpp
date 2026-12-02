// Independent synthetic sensor replay. No physical controller certification.
#include "../src/gyro-controls.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static gamepad::GyroMotion::Delta replay(int hz){
    gamepad::GyroMotion motion;
    gamepad::GyroMotion::Delta sum{};
    for(int n=0;n<hz*4;n++){
        const std::array<float,3> rate={.45f,-.65f,.1f};
        const auto d=motion.step(rate,1.0/hz,1.,true);
        require(std::isfinite(d.yaw)&&std::isfinite(d.pitch),"nonfinite delta");
        require(d.yaw>0&&d.pitch<0,"axis/sign mismatch");
        sum.yaw+=d.yaw;sum.pitch+=d.pitch;
    }
    return sum;
}
int main(){
    const auto reference=replay(240);
    for(int hz:{30,60,120,240}){
        const auto d=replay(hz);
        std::cout<<"synthetic gyro hz="<<hz<<" yaw="<<d.yaw<<" pitch="<<d.pitch
                 <<" yaw_delta_from_240="<<d.yaw-reference.yaw<<"\n";
        require(std::abs(d.yaw-reference.yaw)<.03&&std::abs(d.pitch-reference.pitch)<.03,
                "four-second frame-rate replay differs by more than .03 radians");
        require(std::abs(d.yaw-2.6)<.06&&std::abs(d.pitch+1.8)<.06,"wrong angular units or gain");
    }
    gamepad::GyroMotion f;
    for(int i=0;i<1000;i++){
        const auto d=f.step({.01f,-.01f,0.f},.01,1.,true);
        require(d.yaw==0&&d.pitch==0,"stationary bias leaks");
    }
    f.step({1.f,-1.f,0.f},.01,1.,true);
    const auto off=f.step({1.f,-1.f,0.f},.01,1.,false);
    require(off.yaw==0&&off.pitch==0,"disabled sensor changes aim");
    const auto nan=f.step({std::numeric_limits<float>::quiet_NaN(),0.f,0.f},.01,1.,true);
    require(nan.yaw==0&&nan.pitch==0,"invalid sample changes aim");
    const auto rest=f.step({0.f,0.f,0.f},.01,1.,true);
    require(rest.yaw==0&&rest.pitch==0,"stale state after invalid sample");
    std::cout<<"PASS synthetic gyro replay (not hardware validation)\n";
}

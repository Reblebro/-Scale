#include "../src/gyro-controls.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <limits>
int main(){
    gamepad::GyroMotion filter;
    const std::array<float,3> motion{.45f,-.65f,.10f};
    auto d=filter.step(motion,1./60.,.8,false);
    assert(d.yaw==0 && d.pitch==0); // disabled input does not rotate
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
    // Exact sensor integration is invariant to rendering batch size.
    const auto replay=[](int batchSize){
        gamepad::GyroMotion motionFilter;gamepad::GyroStream stream;
        double yaw=0,pitch=0;
        stream.push({0,0,0},0,1000000);
        for(int i=1;i<=1000;++i){
            stream.push({.45f,-.65f,0},std::uint32_t(i),1000000+std::uint64_t(i)*1000);
            if(i%batchSize==0 || i==1000){
                for(const auto& s:stream.samples()){
                    const auto delta=motionFilter.step(s.rates,s.seconds,1,true);
                    yaw+=delta.yaw;pitch+=delta.pitch;
                }
                stream.beginFrame();
            }
        }
        assert(std::abs(yaw-.65)<1e-6 && std::abs(pitch+.45)<1e-6);
        return yaw;
    };
    assert(std::abs(replay(1)-replay(7))<1e-12);
    assert(std::abs(replay(7)-replay(60))<1e-12);
    gamepad::GyroStream trace;
    trace.push({0,0,0},0xfffffff0u);trace.push(motion,4);
    assert(trace.samples().size()==1 && std::abs(trace.samples()[0].seconds-.020)<1e-12);
    trace.beginFrame();trace.push(motion,4);assert(trace.samples().empty());
    trace.push(motion,500);assert(trace.samples().empty());
    trace.push({nan,0,0},510);assert(trace.samples().empty());
    trace.push(motion,520);assert(trace.samples().empty());
    trace.push(motion,530);assert(trace.samples().size()==1);
    trace.push(motion,900);assert(trace.samples().empty());
    // A delayed hardware packet cannot backdate the anchor. The resulting
    // valid sample represents 10 ms of motion, not the same 20 ms twice.
    trace.reset();
    trace.push(motion,1000,1000000);trace.push(motion,1020,1020000);
    trace.push(motion,1010,1010000);trace.push(motion,1030,1030000);
    assert(trace.samples().size()==2);
    assert(std::abs(trace.samples()[0].seconds-.020)<1e-12);
    assert(std::abs(trace.samples()[1].seconds-.010)<1e-12);
    // Duplicate hardware timestamps with different arrival times must not
    // move the milliseconds fallback anchor for the next packet.
    trace.push(motion,1039,1030000);trace.push(motion,1040);
    assert(trace.samples().size()==3 && std::abs(trace.samples()[2].seconds-.010)<1e-12);
    // A genuine hardware clock restart resets the batch instead of steering
    // from pre-reset rates. The next packet uses the new clock normally.
    trace.reset();
    trace.push(motion,1000,1000000);trace.push(motion,1020,1020000);
    trace.push(motion,1030,5000);assert(trace.samples().empty());
    trace.push(motion,1040,15000);
    assert(trace.samples().size()==1 && std::abs(trace.samples()[0].seconds-.010)<1e-12);
    // SDL milliseconds can also arrive out of order near the wrap. Preserve
    // earlier valid samples and don't count the late interval twice.
    trace.reset();
    trace.push(motion,0xfffffff0u);trace.push(motion,4);
    trace.push(motion,0xfffffffau);trace.push(motion,14);
    assert(trace.samples().size()==2);
    assert(std::abs(trace.samples()[0].seconds-.020)<1e-12 &&
           std::abs(trace.samples()[1].seconds-.010)<1e-12);
    filter.reset();
    for(int i=0;i<100;++i)filter.observe({.045f,-.055f,.01f},.01);
    d=filter.step({.045f,-.055f,.01f},.01,1.,true);
    assert(d.yaw==0 && d.pitch==0);
    filter.reset();
    const auto normal=filter.step(motion,.01,1.,true);
    const auto inverted=filter.step(motion,.01,1.,true,true,true);
    assert(normal.yaw==-inverted.yaw && normal.pitch==-inverted.pitch);
    filter.reset();
    auto roll=filter.step({.20f,-.30f,.40f},.05,1.,true,false,false,.025,false);
    auto reversedRoll=filter.step({.20f,-.30f,.40f},.05,1.,true,false,false,.025,true);
    assert(roll.roll<0&&roll.roll==-reversedRoll.roll);
    auto dead=filter.step({.04f,.05f,.06f},.05,1.,true,false,false,.08,false);
    assert(dead.yaw==0.&&dead.pitch==0.&&dead.roll==0.);
    assert(filter.step({.20f,-.30f,.40f},.05,1.,false).roll==0.);
    filter.reset();
    d=filter.step({0,0,0},1./60.,1.,true);
    assert(d.yaw==0 && d.pitch==0);
}

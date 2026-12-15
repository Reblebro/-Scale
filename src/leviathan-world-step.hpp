#pragma once
#include "leviathan-physics.hpp"
#include <chrono>
#include <cstdint>

namespace leviathan {
// Integer time accumulator: 120 units per nanosecond, one billion per
// physics tick. Independent of either eye, frame cadence, or GPU timing.
class OceanClock {
public:
    static constexpr std::uint64_t Rate=120, UnitsPerTick=1'000'000'000, MaxTicksPerAdvance=6;
    static_assert(Step==1./Rate);
    struct Result{std::uint64_t stepped{},discarded{};double alpha{};};
    std::uint64_t ticks()const{return tick_;}
    void discardFraction(){fraction_=0;}
    template<class Tick>
    Result advance(std::chrono::nanoseconds elapsed,Tick&& step){
        if(elapsed.count()<=0)return {0,0,double(fraction_)/UnitsPerTick};
        const auto ns=static_cast<std::uint64_t>(elapsed.count());
        const auto units=(ns%UnitsPerTick)*Rate+fraction_;
        const auto due=(ns/UnitsPerTick)*Rate+units/UnitsPerTick;
        fraction_=units%UnitsPerTick;
        const auto run=std::min(due,MaxTicksPerAdvance);
        // Drop whole missed ticks rather than sprinting through a long pause
        // or leaving a backlog for the next frame. Retain only the fraction.
        for(std::uint64_t i=0;i<run;++i){step(tick_,Step);++tick_;}
        return {run,due-run,double(fraction_)/UnitsPerTick};
    }
private:
    std::uint64_t tick_{},fraction_{};
};
struct OceanInputs {
    SwimCommand giant{};
    SwimCommand reef{};
    Vec subDirection{0,0,-1};
    double throttle{};
};
struct OceanPose {
    Vec giant,reef,sub;
};
// Renderer-free physics fixture for a local encounter. All three bodies
// push on and read from the same finite water patch, once per simulation tick.
// This does not allocate an ocean grid per actor or simulate full fluid flow.
class OceanEncounter {
public:
    LocalWater water{3.,{-18,-30,-18}};
    Swimmer giant{Leviathan,{0,-12,0}};
    Swimmer reef{ReefFish,{7,-10,3}};
    Vehicle sub;
    OceanEncounter(){
        sub.body.position={0,-12,9.};
        syncPoses();
    }
    void syncPoses(){
        previous_=current_=positions();
        clock_.discardFraction();
    }
    std::uint64_t ticks()const{return clock_.ticks();}
    template<class Input>
    OceanClock::Result advance(std::chrono::nanoseconds elapsed,Input&& command){
        return advance(elapsed,command,[](LocalWater& w,double){w.diffuse(.035);});
    }
    template<class Input,class WaterStep>
    OceanClock::Result advance(std::chrono::nanoseconds elapsed,Input&& command,WaterStep&& updateWater){
        return clock_.advance(elapsed,[&](std::uint64_t tick,double dt){
            const auto in=command(tick);
            previous_=current_;
            giant.step(water,in.giant,dt);
            reef.step(water,in.reef,dt);
            sub.step(water,in.subDirection,in.throttle,dt);
            updateWater(water,dt);
            current_=positions();
        });
    }
    OceanPose renderPose(double alpha)const{
        const double t=std::isfinite(alpha)?std::clamp(alpha,0.,1.):1.;
        auto blend=[&](Vec a,Vec b){return a+(b-a)*t;};
        return {blend(previous_.giant,current_.giant),blend(previous_.reef,current_.reef),blend(previous_.sub,current_.sub)};
    }
    Vec momentum()const{return water.momentum()+giant.body.momentum()+reef.body.momentum()+sub.body.momentum();}
private:
    OceanClock clock_;
    OceanPose previous_{},current_{};
    OceanPose positions()const{return {giant.body.position,reef.body.position,sub.body.position};}
};
}

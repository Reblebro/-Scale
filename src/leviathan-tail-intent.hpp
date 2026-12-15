#pragma once
#include "leviathan-behavior.hpp"
#include "leviathan-point-tail.hpp"

namespace leviathan::behavior {
// Request-rate assumptions derived conservatively from W08's two-second
// fixed-actuation reference, not guaranteed rate limits or biological data.
// W08 measured 1.12434 / .0153525 rad/s at effort=1, bend=.9.
// Only anatomy/constraints own hard physical angular limits.
inline constexpr double ReefRequestRate=.5, GiantRequestRate=.01;
struct TailRequest {
    Request behavior{};
    TailIntent actuator{};
};
inline Observation observe(const PointTail& animal,const LocalWater& water,std::uint64_t tick){
    const auto f=horizontal(animal.forward());
    const auto sample=water.sample(animal.rigid.body.position);
    return {tick,animal.rigid.body.position,animal.rigid.body.velocity,
        sample?sample->velocity:Vec{},length(f)>1e-8?headingOf(f):0.,
        bool(sample)&&length(f)>1e-8&&animal.rigid.valid()};
}
template<class Clearance>
TailRequest decideTail(Memory& memory,const Profile& profile,double requestedYawRate,
                       const PointTail& animal,const LocalWater& water,
                       std::uint64_t tick,Vec goal,Clearance&& clearance){
    TailRequest out;
    if(!std::isfinite(requestedYawRate)||requestedYawRate<=0.||
       !animal.rigid.valid())return out;
    const Vec omega=animal.rigid.omega();
    if(!finite(omega))return out;
    const auto observation=observe(animal,water,tick);
    // Narrow capability adapter, not a mutation of the animal's species data.
    auto capability=animal.species;
    capability.maxYawRate=std::min(capability.maxYawRate,requestedYawRate);
    out.behavior=decide(memory,profile,capability,observation,goal,clearance);
    if(!out.behavior.accepted||out.behavior.command.effort<=0.)return out;
    const double error=std::remainder(out.behavior.command.desiredYaw-observation.yaw,2*Pi);
    // Game yaw +X from -Z is the negative of right-handed +Y spin.
    // W08's positive bend creates +Y angular impulse. Rate feedback opposes
    // existing rotation; the tail, not this policy, supplies the torque.
    const double desiredOmega=-std::clamp(error/2.,-requestedYawRate,requestedYawRate);
    const double bend=std::clamp((desiredOmega-omega.y)/requestedYawRate,-1.,1.);
    out.actuator={out.behavior.command.effort,bend};
    return out;
}
}

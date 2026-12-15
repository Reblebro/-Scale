#pragma once
#include "leviathan-physics.hpp"
#include <cstdint>

namespace leviathan::behavior {
// Advisory behavior only. No body, fluid, render or scheduler mutation.
// Units: m, m/s, radians, seconds and joules. +yaw turns from -Z to +X.
// The current actuator is reduced-order horizontal heading + tail effort;
// no depth actuator or collision solver is claimed here.
enum class Mode {Rest,Cruise,Avoid,Unobserved};
struct Profile {
    double sensorRange, cruiseSpeed, envelopeRadius, decisionPeriod;
};
// Engineering assumptions (not measured biology). Half-length spherical
// clearance deliberately overestimates the swept body of a long animal.
inline constexpr Profile Reef{8.,1.2,.4,.1};
inline constexpr Profile Giant{90.,2.0,20.,.25};
struct Observation {
    std::uint64_t tick{};
    Vec position{},velocity{},current{};
    double yaw{};
    bool waterValid{};
};
struct Request {
    SwimCommand command{};
    Mode mode=Mode::Unobserved;
    bool accepted=false, limited=false;
    double reservedWork=0.; // conservative actuator allowance, not measured work
};
struct Memory {
    double remainingJoules{};
    double desiredYaw{}, effort{};
    std::uint64_t lastTick{}, nextDecision{};
    int turnSide=1;
    Mode mode=Mode::Rest;
    bool initialized=false;
    std::uint64_t decisions{}, limitedTicks{}, missingSensors{};
};
inline Vec horizontal(Vec v){return {v.x,0,v.z};}
inline Vec heading(double yaw){return {std::sin(yaw),0,-std::cos(yaw)};}
inline double headingOf(Vec v){return std::atan2(v.x,-v.z);}
inline bool validProfile(const Profile& p){
    return std::isfinite(p.sensorRange)&&p.sensorRange>0 &&
        std::isfinite(p.cruiseSpeed)&&p.cruiseSpeed>0 &&
        std::isfinite(p.envelopeRadius)&&p.envelopeRadius>0 &&
        std::isfinite(p.decisionPeriod)&&p.decisionPeriod>=Step&&p.decisionPeriod<=2.;
}
inline Observation observe(const Swimmer& s,const LocalWater& water,std::uint64_t tick){
    auto sample=water.sample(s.body.position);
    return {tick,s.body.position,s.body.velocity,sample?sample->velocity:Vec{},s.yaw,bool(sample)};
}
// A clearance query receives only a bounded swept sphere originating at
// the animal. Return first sensed obstruction distance in [0,range], or
// nullopt when data is unavailable. A nullopt is not a clear corridor.
// Caller owns collision/residency and defines how uncertainty is detected.
// Goal is a known/sensed waypoint, never an omniscient entity lookup.
template<class Clearance>
Request decideTrial(Memory& m,const Profile& p,const Species& species,
               const Observation& o,Vec goal,Clearance&& clearance){
    Request out;
    if((m.initialized && o.tick<=m.lastTick) || !validProfile(p) ||
       !std::isfinite(species.power)||species.power<=0 ||
       !std::isfinite(species.maxYawRate)||species.maxYawRate<=0 ||
       !std::isfinite(m.remainingJoules)||m.remainingJoules<0 ||
       !std::isfinite(m.desiredYaw)||!std::isfinite(m.effort)||m.effort<0||m.effort>1 ||
       (m.turnSide!=1&&m.turnSide!=-1)||
       (m.mode!=Mode::Rest&&m.mode!=Mode::Cruise&&m.mode!=Mode::Avoid&&m.mode!=Mode::Unobserved)||
       !finite(o.position)||!finite(o.velocity)||!finite(o.current)||
       !finite(goal)||!std::isfinite(o.yaw))return out;
    const bool gap=m.initialized && o.tick-m.lastTick!=1;
    const bool first=!m.initialized;
    m.lastTick=o.tick;m.initialized=true;
    out.accepted=true;out.command.desiredYaw=o.yaw;
    // Missing physical observation: idle actuator, still allow passive
    // dynamics. Resume by observing again, never replay missed commands.
    if(!o.waterValid){
        m.effort=0.;m.mode=Mode::Unobserved;m.nextDecision=o.tick;
        ++m.missingSensors;out.mode=m.mode;return out;
    }
    const Vec delta=horizontal(goal-o.position);
    const double distance=length(delta);
    if(!std::isfinite(distance))return {};
    const double speed=length(horizontal(o.velocity));
    const double targetSpeed=std::min(p.cruiseSpeed,distance*.5);
    const double range=std::min(p.sensorRange,std::max(p.envelopeRadius*1.5,
        p.envelopeRadius+4.*std::max(speed,targetSpeed)));
    const double warning=std::min(range,std::max(.1,2.*std::max(speed,targetSpeed)+p.envelopeRadius*.35));
    const double allowance=species.power*Step;
    if(!std::isfinite(speed)||!std::isfinite(range)||!std::isfinite(warning)||
       !std::isfinite(allowance)||allowance<=0)return {};
    const auto sensed=[&](double yaw){
        const auto hit=clearance(o.position,heading(yaw),range,p.envelopeRadius);
        return hit && std::isfinite(*hit)&&*hit>=0.&&*hit<=range?*hit:0.;
    };
    // A slow strategic cadence is independent of presentation. Active
    // requests are nevertheless checked against current clearance each tick.
    // No stale powered route survives invalidation of its sensor data.
    bool replan=first||gap||o.tick>=m.nextDecision||m.mode==Mode::Unobserved;
    if(!replan&&m.effort>0.&&m.remainingJoules>0.){
        if(sensed(m.desiredYaw)<warning||(m.mode==Mode::Cruise&&sensed(o.yaw)<warning))
            replan=true;
    }
    if(replan){
        const auto period=static_cast<std::uint64_t>(std::ceil(p.decisionPeriod/Step));
        m.nextDecision=o.tick>std::numeric_limits<std::uint64_t>::max()-period?
            std::numeric_limits<std::uint64_t>::max():o.tick+period;
        ++m.decisions;
        m.desiredYaw=o.yaw;m.effort=0.;m.mode=Mode::Rest;
        if(distance>std::max(.05,p.envelopeRadius*.25) && m.remainingJoules>0.){
            const Vec course=unit(delta);
            // Request through-water heading to counter observed cross-current.
            const Vec desired=course*targetSpeed-horizontal(o.current);
            const double throughSpeed=length(desired);
            if(!finite(desired)||!std::isfinite(throughSpeed))return {};
            const double targetYaw=throughSpeed>1e-9?headingOf(desired):o.yaw;
            // This is a maneuver request horizon, not a promised turn radius.
            // The actual Swimmer applies its own speed-dependent yaw limit.
            const double turn=std::min(Pi*.5,2.*species.maxYawRate);
            const double targetDelta=std::clamp(std::remainder(targetYaw-o.yaw,2*Pi),-turn,turn);
            const double ahead=sensed(o.yaw);
            const double direct=sensed(o.yaw+targetDelta);
            const Vec rel=horizontal(o.velocity-o.current);
            const double along=dot(rel,heading(o.yaw+targetDelta));
            if(!finite(rel)||!std::isfinite(along)||!std::isfinite(throughSpeed-along))return {};
            const double cruise=std::clamp(.45+.35*(throughSpeed-along),0.,1.);
            if(ahead>=warning && direct>=warning){
                m.desiredYaw=std::remainder(o.yaw+targetDelta,2*Pi);
                m.effort=cruise;m.mode=Mode::Cruise;
            }else{
                // Keep a deterministic preferred side when the two sensed
                // routes are nearly equivalent, avoiding decision chatter.
                const double left=sensed(o.yaw-turn),right=sensed(o.yaw+turn);
                if(std::abs(left-right)>.05*range)m.turnSide=right>left?1:-1;
                const double chosen=m.turnSide>0?right:left;
                m.desiredYaw=std::remainder(o.yaw+m.turnSide*turn,2*Pi);
                // No reverse/braking actuator in this baseline. Reduce effort
                // while turning; if no reliable clearance, coast passively.
                m.effort=chosen>=warning?std::min(.25,cruise):0.;
                m.mode=Mode::Avoid;
            }
        }
    }
    const double effort=std::clamp(m.effort,0.,1.);
    const double affordable=std::min(effort,m.remainingJoules/allowance);
    out.reservedWork=std::min(m.remainingJoules,affordable*allowance);
    m.remainingJoules=std::max(0.,m.remainingJoules-out.reservedWork);
    out.limited=affordable<effort;
    if(out.limited)++m.limitedTicks;
    out.mode=m.remainingJoules==0.&&affordable==0.?Mode::Rest:m.mode;
    out.command={affordable,m.remainingJoules==0.&&affordable==0.?o.yaw:m.desiredYaw};
    return out;
}
// All rejected observations, including derived arithmetic failures and
// throwing sensor providers, leave the last accepted memory untouched.
template<class Clearance>
Request decide(Memory& memory,const Profile& profile,const Species& species,
               const Observation& observation,Vec goal,Clearance&& clearance){
    auto trial=memory;
    const auto request=decideTrial(trial,profile,species,observation,goal,clearance);
    if(request.accepted)memory=trial;
    return request;
}
}

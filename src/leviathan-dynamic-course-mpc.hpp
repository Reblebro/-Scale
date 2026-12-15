#pragma once
#include "leviathan-dynamic-tail.hpp"
#include "leviathan-face-tail-loads.hpp"
#include <span>
namespace leviathan::behavior {
struct DynamicCoursePlan {
    bool valid{},courseObserved{};
    double bend{},score{},courseError{},yawError{},throughWaterSpeed{};
    unsigned predictedTicks{};
};
inline double dynamicCourseYaw(const DynamicTail& actor){
    const Vec forward=scalevr::rotate(actor.torso.orientation,{0,0,-1});
    return std::atan2(forward.x,-forward.z);
}
inline std::optional<DynamicCoursePlan> planDynamicCourse(
    const DynamicTail& actor,const LocalWater& water,const FaceMask& solid,
    Vec targetDirection,double effort,unsigned horizonTicks,std::span<const double> candidates){
    if(!jointBodyValid(actor.torso)||!jointBodyValid(actor.tail)||!WaterFlow::valid(water)||
       !finite(targetDirection)||!std::isfinite(effort)||effort<=0.||effort>1.||
       horizonTicks==0||horizonTicks>120||candidates.empty()||candidates.size()>9)return {};
    targetDirection.y=0.;const double targetLength=length(targetDirection);
    if(!std::isfinite(targetLength)||targetLength<1e-10)return {};
    const Vec target=targetDirection/targetLength;const double targetYaw=std::atan2(target.x,-target.z);
    DynamicCoursePlan best;double bestScore=std::numeric_limits<double>::infinity();
    for(double bend:candidates){
        if(!std::isfinite(bend)||bend< -1.||bend>1.)return {};
        auto trialActor=actor;auto trialWater=water;bool accepted=true;
        for(unsigned tick=0;tick<horizonTicks;++tick){
            const auto r=trialActor.stepWithLoads(trialWater,{effort,bend},FaceTailLoads{solid},Step);
            if(!r.accepted){accepted=false;break;}
        }
        if(!accepted)continue;
        const auto sample=sampleFaces(trialWater,solid,trialActor.center());if(!sample)continue;
        const Vec velocity=trialActor.momentum()/trialActor.species.mass-sample->velocity;
        const double speed=length(velocity),yaw=dynamicCourseYaw(trialActor);
        const double yawError=std::abs(std::remainder(targetYaw-yaw,2*Pi));
        if(!finite(velocity)||!std::isfinite(speed)||!std::isfinite(yawError))continue;
        const bool observed=speed>1e-4;
        const double courseError=observed?
            std::abs(std::remainder(targetYaw-std::atan2(velocity.x,-velocity.z),2*Pi)):yawError;
        const double score=courseError+.12*yawError+.02*std::max(0.,.05-speed);
        if(!std::isfinite(score))continue;
        if(!best.valid||score<bestScore-1e-10||
           (std::abs(score-bestScore)<=1e-10&&std::abs(bend)<std::abs(best.bend))){
            best={true,observed,bend,score,courseError,yawError,speed,horizonTicks};bestScore=score;
        }
    }
    if(!best.valid)return {};
    return best;
}
inline constexpr std::array<double,3> DynamicCourseCandidates{{-.8,0.,.8}};
}

#include "../src/leviathan-dynamic-course-control.hpp"
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace leviathan;
using namespace leviathan::behavior;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Result {
    unsigned ticks{};
    double initialYawError{},finalYawError{},finalCourseError{},work{},gain{},maxRate{},maxMomentum{},maxAngularMomentum{},energyResidual{};
    Vec displacement{};
};
static Result replay(Species species,double targetYaw,double phase,double current){
    LocalWater water(10.,{-60,-110,-60});water.velocity.fill({current,0,0});
    FaceMask solid{};
    DynamicTail actor(species,{0,-40,0});actor.phase=phase;
    const Vec origin=actor.center(),p0=actor.momentum()+water.momentum();
    const Vec l0=actor.angularMomentum()+angularMomentumWater(water);
    const double e0=actor.energy()+water.kineticEnergy();
    const Vec target{std::sin(targetYaw),0.,-std::cos(targetYaw)};
    Result out;out.initialYawError=std::abs(targetYaw-dynamicTailYaw(actor));
    for(unsigned tick=0;tick<720;++tick){
        const auto command=dynamicCourseCommand(actor,target,.8);
        check(bool(command)&&command->valid,"course command invalid");
        const double beforeYaw=dynamicTailYaw(actor),beforeJoint=actor.jointAngle();
        const auto report=actor.stepWithLoads(water,command->actuator,FaceTailLoads{solid});
        check(report.accepted,"dynamic-tail step rejected");
        if(species.length<1.&&targetYaw>0.&&phase==0.&&current==0.&&
           (tick<3||tick==119||tick==239||tick==359||tick==479||tick==719)){
            std::cout<<std::setprecision(12)<<"W04_COURSE_TRACE tick="<<tick
                <<" yaw_before="<<beforeYaw<<" yaw_after="<<dynamicTailYaw(actor)
                <<" yaw_error="<<command->yawError<<" yaw_rate="<<command->yawRate
                <<" desired_yaw_rate="<<command->desiredYawRate
                <<" joint_before="<<beforeJoint<<" joint_after="<<actor.jointAngle()
                <<" joint_rate="<<actor.jointRate()<<" desired_joint_rate="<<command->desiredJointRate
                <<" predicted_joint_rate="<<command->predictedJointRate<<" bend="<<command->bend
                <<" actual_rate="<<report.rate<<"\n";
        }
        ++out.ticks;out.work+=report.motorWork+report.thrustWork;out.gain+=report.constraintGain;
        out.maxRate=std::max(out.maxRate,std::abs(report.rate));
        out.maxMomentum=std::max(out.maxMomentum,length(actor.momentum()+water.momentum()-p0));
        out.maxAngularMomentum=std::max(out.maxAngularMomentum,
            length(actor.angularMomentum()+angularMomentumWater(water)-l0));
        check(report.gap<.01*species.length&&std::abs(report.angle)<=species.amplitude+.005&&
            std::abs(report.rate)<=species.maxJointRate*1.05+1e-8&&report.tilt<.05,
            "existing anatomy envelope");
        check(report.motorWork+report.thrustWork<=species.power*.8*Step+1e-7,
            "actuator work budget");
    }
    out.displacement=actor.center()-origin;
    out.finalYawError=std::abs(std::remainder(targetYaw-dynamicTailYaw(actor),2*Pi));
    const auto sample=sampleFaces(water,solid,actor.center());
    check(bool(sample),"course field sample missing");
    const Vec throughWater=actor.momentum()/species.mass-sample->velocity;
    if(length(throughWater)>1e-4)
        out.finalCourseError=std::abs(std::remainder(targetYaw-
            std::atan2(throughWater.x,-throughWater.z),2*Pi));
    else out.finalCourseError=Pi;
    out.energyResidual=actor.energy()+water.kineticEnergy()-e0-out.work-out.gain;
    check(out.maxMomentum<1e-7*std::max(1.,length(p0)+out.work),"linear momentum residual");
    check(out.maxAngularMomentum<1e-7*std::max(1.,length(l0)+out.work*species.length),
        "angular momentum residual");
    check(out.energyResidual<1e-7*std::max(1.,out.work+out.gain)+1e-4,
        "energy upper bound");
    std::cout<<std::setprecision(12)<<"W04_COURSE length="<<species.length<<" target="<<targetYaw
        <<" phase="<<phase<<" current="<<current<<" ticks="<<out.ticks
        <<" yaw_error_start="<<out.initialYawError<<" yaw_error_end="<<out.finalYawError
        <<" course_error_end="<<out.finalCourseError<<" dx="<<out.displacement.x
        <<" dz="<<out.displacement.z<<" work_J="<<out.work<<" correction_J="<<out.gain
        <<" max_joint_rate="<<out.maxRate<<" P_residual_Ns="<<out.maxMomentum
        <<" L_residual_Nms="<<out.maxAngularMomentum<<" energy_upper_J="<<out.energyResidual<<"\n";
    return out;
}
int main(){
    unsigned cases=0,improvedYaw=0,improvedCourse=0;
    for(const auto& species:{ReefFish,Leviathan}){
        const double target=species.length<1.? .25:.10;
        for(double phase:{0.,Pi*.5,Pi,Pi*1.5})for(double sign:{-1.,1.}){
            const auto q=replay(species,sign*target,phase,0.);
            ++cases;improvedYaw+=q.finalYawError<q.initialYawError*.75;
            improvedCourse+=q.finalCourseError<target*.75;
        }
        for(double sign:{-1.,1.}){
            const auto q=replay(species,sign*target,0.,sign*.3);
            ++cases;improvedYaw+=q.finalYawError<q.initialYawError*.75;
            improvedCourse+=q.finalCourseError<target*.75;
        }
    }
    std::cout<<"W04_COURSE_SUMMARY cases="<<cases<<" yaw_improved="<<improvedYaw
        <<" through_water_course_improved="<<improvedCourse
        <<" status=EXPERIMENTAL_NOT_ACCEPTED\n";
    check(cases==20,"case count");
}

#include "../src/leviathan-dynamic-tail.hpp"
#include <array>
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace leviathan;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static double yaw(const DynamicTail& a){
    const Vec f=scalevr::rotate(a.torso.orientation,{0,0,-1});
    return std::atan2(f.x,-f.z); // W04 game yaw, not positive world Y spin
}
struct Result{
    int accepted{};bool invalid{};
    double yaw2{},yaw4{},yaw6{},course{},course4{},work{},gain{},thrust{},gap{},rate{},p{},l{},energyResidual{};
    Vec displacement{},velocity{};
};
static Result run(Species species,double effort,double bend,double phase,double current){
    LocalWater water(10.,{-60,-110,-60});water.velocity.fill({current,0,0});
    DynamicTail a(species,{0,-40,0});a.phase=phase;
    const auto origin=a.center();
    const auto p0=a.momentum()+water.momentum();
    const auto l0=a.angularMomentum()+angularMomentumWater(water);
    const auto e0=a.energy()+water.kineticEnergy();
    double lastYaw=yaw(a),unwrapped=0.;Result result;
    for(int tick=0;tick<720;++tick){
        const auto old=a.center();const auto oldP=a.momentum();const auto oldWater=water.velocity;
        const auto oldPhase=a.phase;
        const auto report=a.step(water,{effort,bend});
        if(!report.accepted){
            check(a.center()==old&&a.momentum()==oldP&&a.phase==oldPhase&&water.velocity==oldWater,
                "rejected dynamic tick partially committed");
            break;
        }
        const bool workValid=report.motorWork+report.thrustWork<=species.power*effort*Step+1e-7;
        const bool anatomyValid=report.gap<.01*species.length&&std::abs(report.angle)<=species.amplitude+.005&&
              std::abs(report.rate)<=species.maxJointRate*1.05+1e-8&&report.tilt<.05;
        if(!workValid||!anatomyValid){
            result.invalid=true;
            std::cout<<std::setprecision(12)<<"W04_INVALID length="<<species.length<<" effort="<<effort
                <<" bend="<<bend<<" phase="<<phase<<" current="<<current<<" tick="<<tick
                <<" gap="<<report.gap<<" gapLimit="<<.01*species.length
                <<" angle="<<report.angle<<" angleLimit="<<species.amplitude+.005
                <<" rate="<<report.rate<<" rateLimit="<<species.maxJointRate*1.05+1e-8
                <<" tilt="<<report.tilt<<" workValid="<<workValid<<std::endl;
        }
        ++result.accepted;
        const double y=yaw(a);unwrapped+=std::remainder(y-lastYaw,2*Pi);lastYaw=y;
        if(result.accepted==240)result.yaw2=unwrapped;
        if(result.accepted==480){
            result.yaw4=unwrapped;
            const Vec delta=a.center()-origin;
            result.course4=std::atan2(delta.x,-delta.z);
        }
        result.yaw6=unwrapped;
        result.work+=report.motorWork+report.thrustWork;
        result.gain+=report.constraintGain;result.thrust+=report.thrustImpulse;
        result.gap=std::max(result.gap,report.gap);
        result.rate=std::max(result.rate,std::abs(report.rate));
        result.p=std::max(result.p,length(a.momentum()+water.momentum()-p0));
        result.l=std::max(result.l,length(a.angularMomentum()+angularMomentumWater(water)-l0));
        if(result.invalid)break;
    }
    result.displacement=a.center()-origin;result.velocity=a.momentum()/species.mass;
    result.course=std::atan2(result.displacement.x,-result.displacement.z);
    result.energyResidual=a.energy()+water.kineticEnergy()-e0-result.work-result.gain;
    // The finite uniform-current fixture is horizontal and fully submerged.
    check(result.p<1e-7*std::max(1.,result.thrust)+1e-5,"momentum residual");
    check(result.l<1e-7*std::max(1.,result.thrust*species.length)+1e-4,"angular momentum residual");
    check(result.energyResidual<1e-7*std::max(1.,result.work+result.gain)+1e-4,"unaccounted energy increase");
    std::cout<<std::setprecision(12)<<"W04_STEER length="<<species.length<<" effort="<<effort
        <<" bend="<<bend<<" phase="<<phase<<" current="<<current<<" accepted="<<result.accepted
        <<" yaw2="<<result.yaw2<<" yaw4="<<result.yaw4<<" finalYaw="<<result.yaw6
        <<" course4="<<result.course4<<" course="<<result.course<<" dx="<<result.displacement.x
        <<" dz="<<result.displacement.z<<" vx="<<result.velocity.x<<" vz="<<result.velocity.z
        <<" work="<<result.work<<" correction="<<result.gain<<" gap="<<result.gap
        <<" maxRate="<<result.rate<<" P="<<result.p<<" L="<<result.l<<" Eupper="<<result.energyResidual<<"\n";
    return result;
}
int main(){
    unsigned scenarios=0,complete=0,signChanges=0,courseMismatch=0,mirrorFailures=0,invalid=0;
    // A reflected experiment must mirror gait phase as well as bias.
    // No phase is chosen after looking at the results.
    for(auto s:{ReefFish,Leviathan}){
        for(double effort:{.6,1.})for(double phase:{0.,Pi*.5,Pi,Pi*1.5}){
            const auto a=run(s,effort,.8,phase,0.);
            const auto b=run(s,effort,-.8,std::remainder(phase+Pi,2*Pi),0.);
            scenarios+=2;
            for(const auto& q:{a,b}){
                complete+=q.accepted==720&&!q.invalid;invalid+=q.invalid;
                if(q.accepted==720){
                    signChanges+=(q.yaw2*q.yaw6<0.);
                    courseMismatch+=(q.yaw6*q.course<0.);
                }
            }
            if(a.accepted!=b.accepted||std::abs(a.displacement.x+b.displacement.x)>1e-6*s.length||
               std::abs(a.displacement.z-b.displacement.z)>1e-6*s.length||
               std::abs(a.yaw6+b.yaw6)>1e-6)++mirrorFailures;
            if(effort==1.&&phase==0.){
                check(a.accepted>=240&&b.accepted>=240,"existing two-second reference regressed");
                check(a.yaw2*b.yaw2<0.,"existing reflected yaw response regressed");
            }
        }
        for(double bend:{-.8,0.,.8}){
            const auto q=run(s,.6,bend,0.,.3);
            ++scenarios;complete+=q.accepted==720&&!q.invalid;invalid+=q.invalid;
            if(q.accepted==720){signChanges+=(q.yaw2*q.yaw6<0.);courseMismatch+=(q.yaw6*q.course<0.);}
        }
        const auto idle=run(s,0.,0.,0.,0.);
        ++scenarios;complete+=idle.accepted==720&&!idle.invalid;invalid+=idle.invalid;
        check(idle.accepted==720&&idle.work==0.&&length(idle.displacement)<1e-9,"idle source unexpectedly actuated");
    }
    // Long-horizon acceptance and symmetry are observations, not silently
    // certified. A failed integration candidate is recorded in the counts.
    std::cout<<"W04_CALIBRATION cases="<<scenarios<<" completed="<<complete
        <<" incomplete="<<scenarios-complete<<" yaw_sign_changes="<<signChanges
        <<" torso_course_mismatch="<<courseMismatch<<" mirror_failures="<<mirrorFailures
        <<" accepted_invalid="<<invalid<<std::endl;
    if(invalid||complete!=scenarios||mirrorFailures){
        std::cerr<<"FAIL expanded steering envelope; all original tolerances retained"<<std::endl;return 1;
    }
    std::cout<<"PASS calibration witness executed; NOT steering capability acceptance\n";
}

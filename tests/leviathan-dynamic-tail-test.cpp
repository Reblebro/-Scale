#include "../src/leviathan-dynamic-tail.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static LocalWater pool(){return LocalWater(10.,{-60,-110,-60});}
struct Summary {double sweeps{},linearResidual{},angularResidual{},speed{},travel{},yaw{},thrust{},work{},correction{},gap{},angle{},rate{},p{},l{},energyError{};};
static Summary replay(Species s,double effort,double bend,double dt){
    auto water=pool();DynamicTail a(s,{0,-40,0});
    // Reflection reverses the entire gait, including its oscillatory phase.
    // Opposite bias alone is not a mirrored initial command.
    if(bend<0)a.phase=Pi;
    const Vec origin=a.center(),p0=a.momentum()+water.momentum(),l0=a.angularMomentum()+angularMomentumWater(water);
    const double e0=a.energy()+water.kineticEnergy();
    assert(std::abs(a.torso.body.mass+a.tail.body.mass-s.mass)<1e-10*s.mass);
    assert(std::abs(a.torso.body.volume+a.tail.body.volume-s.volume)<1e-10*s.volume);
    assert(std::abs(a.torso.body.area+a.tail.body.area-s.area)<1e-10*s.area);
    assert(a.anchorGap()<1e-10*s.length);
    Summary out;
    for(int i=0;i<int(std::round(2/dt));++i){
        const auto r=a.step(water,{effort,bend},dt);
        if(!r.accepted){std::cerr<<"W8_REJECT length="<<s.length<<" tick="<<i<<" sweeps="<<r.sweeps<<" linear="<<r.linearResidual<<" angular="<<r.angularResidual<<std::endl;std::abort();}
        out.sweeps=std::max(out.sweeps,double(r.sweeps));
        out.linearResidual=std::max(out.linearResidual,r.linearResidual);
        out.angularResidual=std::max(out.angularResidual,r.angularResidual);
        assert(r.sweeps<=64);
        assert(r.constraintGain<=.01*s.power*dt+1e-12);
        assert(r.anchorImpulse<=a.pin.maxImpulse+1e-8*std::max(1.,a.pin.maxImpulse));
        assert(r.alignmentImpulse<=a.alignment.maxImpulse+1e-8*std::max(1.,a.alignment.maxImpulse));
        assert(r.stopImpulse<=a.stop.maxImpulse+1e-8*std::max(1.,a.stop.maxImpulse));
        assert(r.linearResidual<=1e-5*s.length*s.maxJointRate);
        assert(r.angularResidual<=1e-5*s.maxJointRate);
        out.thrust+=r.thrustImpulse;out.work+=r.motorWork+r.thrustWork;out.correction+=r.constraintGain;
        out.gap=std::max(out.gap,r.gap);out.angle=std::max(out.angle,std::abs(r.angle));
        out.rate=std::max(out.rate,std::abs(r.rate));
        out.p=std::max(out.p,length(a.momentum()+water.momentum()-p0));
        out.l=std::max(out.l,length(a.angularMomentum()+angularMomentumWater(water)-l0));
        assert(r.motorWork+r.thrustWork<=s.power*effort*dt+1e-7);
        assert(r.tilt<.05);
    }
    out.speed=length(a.momentum()/s.mass);
    out.travel=origin.z-a.center().z;
    Vec forward=scalevr::rotate(a.torso.orientation,{0,0,-1});
    out.yaw=std::atan2(-forward.x,-forward.z);
    out.energyError=a.energy()+water.kineticEnergy()-e0-out.work-out.correction;
    std::cout<<std::setprecision(10)<<"W8_DYNAMIC length_m="<<s.length<<" dt="<<dt<<" effort="<<effort
        <<" bend="<<bend<<" travel_m="<<out.travel<<" speed_mps="<<out.speed<<" yaw_rad="<<out.yaw
        <<" thrust_Ns="<<out.thrust<<" work_J="<<out.work<<" correction_gain_J="<<out.correction
        <<" gap_m="<<out.gap<<" angle_rad="<<out.angle<<" rate_radps="<<out.rate
        <<" max_sweeps="<<out.sweeps<<" linear_residual_mps="<<out.linearResidual<<" angular_residual_radps="<<out.angularResidual
        <<" P_residual_Ns="<<out.p<<" L_residual_Nms="<<out.l<<" energy_upper_error_J="<<out.energyError<<std::endl;
    // Predetermined scaled limits for this planar, fully submerged fixture.
    assert(out.gap<.01*s.length && out.angle<=s.amplitude+.005);
    assert(out.rate<=s.maxJointRate*1.05+1e-8);
    assert(out.p<1e-7*std::max(1.,out.thrust));
    assert(out.l<1e-7*std::max(1.,out.thrust*s.length));
    assert(out.energyError<1e-7*std::max(1.,out.work+out.correction));
    if(effort==0)assert(out.thrust==0 && out.work==0 && out.speed<1e-10);
    else assert(out.thrust>0 && out.travel>0 && out.speed>0);
    return out;
}
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&
        a.angularMomentum==b.angularMomentum&&a.orientation.x==b.orientation.x&&
        a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
static void rollback(){
    auto w=pool();
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x)
        w.velocity[LocalWater::index(x,y,z)]={z<6?0.:1.,0,0};
    DynamicTail animal(Leviathan,{0,-40,0});
    auto control=animal;auto wet=w;
    const auto pass=control.step(wet,{0,0});
    assert(pass.accepted&&wet.velocity!=w.velocity);
    animal.pin.maxImpulse=0;
    const auto before=animal;const auto field=w.velocity;
    const auto reject=animal.step(w,{0,0});
    assert(!reject.accepted&&reject.sweeps>1&&reject.linearResidual>1e-5*Leviathan.length*Leviathan.maxJointRate);
    assert(same(animal.torso,before.torso)&&same(animal.tail,before.tail)&&animal.phase==before.phase&&w.velocity==field);
    // Invalid density must not commit gravity/drag or phase advancement.
    w.density=-1;
    assert(!animal.step(w,{1,1}).accepted);
    assert(same(animal.torso,before.torso)&&same(animal.tail,before.tail)&&animal.phase==before.phase&&w.velocity==field);
    std::cout<<"W8_ROLLBACK post_load_anchor_cap=0 residual_mps="<<reject.linearResidual
             <<" sweeps="<<reject.sweeps<<" field_and_bodies_unchanged=1 invalid_density_rejected=1"<<std::endl;
}
int main(){
    rollback();
    for(auto s:{ReefFish,Leviathan}){
        const auto idle=replay(s,0,0,Step);
        (void)idle;
        const auto a=replay(s,1,.8,Step),b=replay(s,1,-.8,Step);
        assert(a.yaw*b.yaw<0);
        assert(std::abs(a.travel-b.travel)<1e-6*s.length);
        assert(std::abs(a.yaw+b.yaw)<1e-6);
        const auto finer=replay(s,1,.8,Step/2);
        const auto finest=replay(s,1,.8,Step/4);
        // Report the timestep sensitivity, not an unsupported convergence claim.
        std::cout<<"W8_RESOLUTION length="<<s.length<<" travel_delta_m="<<std::abs(a.travel-finer.travel)
                 <<" yaw_delta_rad="<<std::abs(a.yaw-finer.yaw)
                 <<" fine_travel_delta_m="<<std::abs(finer.travel-finest.travel)
                 <<" fine_yaw_delta_rad="<<std::abs(finer.yaw-finest.yaw)<<std::endl;
        auto water=pool();water.velocity.fill({.5,0,0});
        DynamicTail drift(s,{0,-40,0});
        const auto p0=drift.momentum()+water.momentum();
        for(int i=0;i<120;++i){
            const auto r=drift.step(water,{0,0});
            if(!r.accepted||r.thrustImpulse!=0||r.motorWork!=0)
                std::cerr<<"W8_PASSIVE_FAILURE length="<<s.length<<" tick="<<i<<" accepted="<<r.accepted
                         <<" thrust="<<r.thrustImpulse<<" motor="<<r.motorWork<<" gap="<<r.gap
                         <<" angle="<<r.angle<<" rate="<<r.rate<<std::endl;
            assert(r.accepted&&r.thrustImpulse==0&&r.motorWork==0);
        }
        assert(drift.center().x>0);
        assert(length(drift.momentum()+water.momentum()-p0)<.001);
        const auto before=drift.center();const auto field=water.velocity;
        assert(!drift.step(water,{std::numeric_limits<double>::quiet_NaN(),0}).accepted);
        assert(drift.center()==before&&water.velocity==field);
    }
    std::cout<<"PASS two dynamic species segments, paired impulse, constraints, passive drift and bounded effort\n";
}

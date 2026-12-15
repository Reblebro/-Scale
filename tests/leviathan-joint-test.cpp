#include "../src/leviathan-joint.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;

RigidSwimBody segment(double mass,Vec p,Vec inertia){
    RigidSwimBody b;
    b.body.mass=mass;b.body.position=p;b.inertia=inertia;
    return b;
}
int main(){
    // Off-centre internal impulse, common world-origin angular balance.
    auto a=segment(3,{-1,0,0},{1,2,3}),b=segment(7,{1,0,0},{2,3,4});
    a.body.velocity={1,2,3};b.body.velocity={-2,1,-1};
    a.angularMomentum={.2,.3,.4};b.angularMomentum={-.3,.1,.2};
    JointAnchor j{{1,0,0},{-1,0,0},.2,.25,100};
    auto p=jointMomentum(a,b),l=jointAngularMomentum(a,b);
    auto r=solveAnchor(a,b,j);
    assert(r.accepted&&r.velocityResidual<1e-8&&r.kineticChange<=1e-9);
    assert(length(jointMomentum(a,b)-p)<1e-10);
    assert(length(jointAngularMomentum(a,b)-l)<1e-10);
    std::cout<<"off_center residual_m_s="<<r.velocityResidual<<" momentum_error="<<length(jointMomentum(a,b)-p)
             <<" angular_error="<<length(jointAngularMomentum(a,b)-l)<<" kinetic_change_J="<<r.kineticChange<<'\n';
    auto before=a;
    assert(!solveAnchor(a,b,j,0).accepted&&a.body.velocity==before.body.velocity);
    assert(!solveAnchor(a,a,j).accepted);
    auto invalid=j;invalid.localA.x=std::numeric_limits<double>::quiet_NaN();
    assert(!solveAnchor(a,b,invalid).accepted);
    // Same closed momentum accounting with deliberately separated anchors.
    b.body.position.x+=.02;p=jointMomentum(a,b);l=jointAngularMomentum(a,b);
    r=solveAnchor(a,b,j);
    assert(r.accepted&&std::abs(r.separation-.02)<1e-12);
    assert(length(jointMomentum(a,b)-p)<1e-10&&length(jointAngularMomentum(a,b)-l)<1e-10);
    // Actuator torque and positive work limits, using measured angular state.
    a=segment(1,{0,0,0},{1,1,1});b=a;l=jointAngularMomentum(a,b);
    auto m=actuateAxis(a,b,{0,0,1},100,4,12,.0001);
    assert(m.accepted&&std::abs(m.angularImpulse)<=12*Step&&m.positiveWork<=.0001+1e-12);
    assert(length(jointAngularMomentum(a,b)-l)<1e-12);
    assert(std::abs(a.energy()+b.energy()-m.kineticChange)<1e-12);
    double e=a.energy()+b.energy();
    m=actuateAxis(a,b,{0,0,1},0,4,12,0);
    assert(m.accepted&&m.positiveWork==0&&a.energy()+b.energy()<=e+1e-12);
    // Physical pendulum: 2 m uniform rod, pivot on an almost-fixed dynamic
    // support. Analytic small-angle period 2pi sqrt((I+mL^2)/(mgL)).
    // No pose snaps: gravity and the joint are impulses, then existing advance.
    auto pendulum=[](double dt){
        auto pivot=segment(1e8,{0,0,0},{1e8,1e8,1e8});
        auto rod=segment(1,{0,-1,0},{1./3.,.01,1./3.});
        rod.orientation={0,0,std::sin(.05),std::cos(.05)};
        rod.body.position=scalevr::rotate(rod.orientation,{0,-1,0});
        JointAnchor anchor{{},{0,1,0},.2,.25,100};
        double maxGap=0.,previous=rod.body.position.x,first=-1.,period=-1.;
        for(int i=0;i<int(7/dt);++i){
            rod.body.velocity.y-=Gravity*dt;
            auto z=solveAnchor(pivot,rod,anchor,dt);
            assert(z.accepted);maxGap=std::max(maxGap,z.separation);
            pivot.advance(dt);rod.advance(dt);
            double x=rod.body.position.x;
            if(previous>0&&x<=0){
                double t=(i+previous/(previous-x))*dt;
                if(first<0)first=t;else if(period<0)period=t-first;
            }
            previous=x;
        }
        double analytic=2*Pi*std::sqrt((1.+1./3.)/Gravity);
        std::cout<<"pendulum dt_s="<<dt<<" period_s="<<period<<" analytic_s="<<analytic<<" max_anchor_gap_m="<<maxGap<<'\n';
        assert(period>0&&std::abs(period-analytic)/analytic<.04&&maxGap<.005);
        return maxGap;
    };
    double coarse=pendulum(Step),fine=pendulum(Step/2);
    assert(fine<=coarse+1e-6);
    // Explicit extreme mass ratio, external impulse and bounded correction.
    a=segment(.01,{0,0,0},{.001,.001,.001});b=segment(1000,{0,0,0},{100,100,100});
    a.body.velocity={100,0,0};p=jointMomentum(a,b);
    r=solveAnchor(a,b,JointAnchor{{},{},.2,.25,2});
    assert(r.accepted&&r.impulseUsed<=2&&length(jointMomentum(a,b)-p)<1e-10);
    assert(r.velocityResidual<1e-8);
    std::cout<<"mass_ratio=100000 residual_m_s="<<r.velocityResidual<<" PASS\n";
    // Predictive stop: prevent crossing the upper limit in one step, preserve
    // the pair's angular momentum, and dissipate rather than inject energy.
    a=segment(1,{0,0,0},{1,1,1});b=a;
    b.orientation={0,0,std::sin(.49/2),std::cos(.49/2)};
    b.angularMomentum={0,0,4};l=jointAngularMomentum(a,b);
    auto stop=solveHingeStop(a,b,HingeStop{});
    assert(stop.accepted&&std::abs(stop.angle-.49)<1e-12&&stop.rateAfter<=1.2+1e-12);
    assert(stop.kineticChange<0&&length(jointAngularMomentum(a,b)-l)<1e-12);
    a.advance(Step);b.advance(Step);
    stop=solveHingeStop(a,b,HingeStop{});
    assert(stop.accepted&&stop.angle<=.5+1e-12);
    a=segment(1,{0,0,0},{1,1,1});b=a;
    b.orientation={0,0,std::sin(-.49/2),std::cos(-.49/2)};
    b.angularMomentum={0,0,-4};stop=solveHingeStop(a,b,HingeStop{});
    assert(stop.accepted&&stop.rateAfter>=-1.2-1e-12&&stop.kineticChange<0);
    b.orientation={std::sin(.2),0,0,std::cos(.2)};
    assert(!solveHingeStop(a,b,HingeStop{}).accepted);
    a=segment(1,{0,0,0},{1,1,1});b=a;
    stop=solveHingeStop(a,b,HingeStop{});
    assert(stop.accepted&&stop.angularImpulse==0);
    std::cout<<"aligned_hinge_stops PASS\n";
    // Cross-system reference: passive water resistance applied to a tail
    // segment drives its connected torso through a real joint. Closed patch,
    // no gravity, no artificial target force, no fluid diffusion/transport.
    auto coupled=[](double current){
        LocalWater water;
        water.velocity.fill({0,0,current});
        auto torso=segment(8,{-.5,-12,0},{1,1,1});
        auto tail=segment(2,{.5,-12,0},{.2,.2,.2});
        JointAnchor link{{.5,0,0},{-.5,0,0},.2,.25,100};
        const Vec initialP=jointMomentum(torso,tail)+water.momentum();
        const Vec initialL=jointAngularMomentum(torso,tail)+angularMomentumWater(water);
        double maxGap=0.,impulses=0.;
        for(int i=0;i<240;++i){
            Vec offset=scalevr::rotate(tail.orientation,{.3,0,0});
            auto sample=water.sample(tail.body.position+offset);
            assert(sample);
            Vec relative=sample->velocity-tail.pointVelocity(offset);
            double speed=length(relative);
            auto load=pointImpulse(tail,water,offset,unit(relative),.5*water.density*.025*speed*speed*Step,0.);
            impulses+=load.impulse;
            auto joint=solveAnchor(torso,tail,link);
            assert(joint.accepted);
            maxGap=std::max(maxGap,joint.separation);
            torso.advance(Step);tail.advance(Step);
        }
        double pe=length(jointMomentum(torso,tail)+water.momentum()-initialP);
        double le=length(jointAngularMomentum(torso,tail)+angularMomentumWater(water)-initialL);
        std::cout<<"coupled_current_m_s="<<current<<" torso_travel_m="<<torso.body.position.z
                 <<" impulse_N_s="<<impulses<<" max_gap_m="<<maxGap<<" linear_residual="<<pe<<" angular_residual="<<le<<'\n';
        assert(maxGap<.005&&pe<1e-5&&le<1e-4);
        return torso.body.position.z;
    };
    assert(std::abs(coupled(0))<1e-12&&coupled(1.5)>.1);
    // Alignment under an imposed transverse torque and active limited hinge.
    // The reference composes rows in a single 120 Hz tick; each actuator and
    // external torque is applied once, then four bounded solver passes.
    a=segment(2,{-.5,0,0},{1,1,1});b=segment(1,{.5,0,0},{.25,.25,.25});
    b.orientation={std::sin(.01),0,0,std::cos(.01)};
    JointAnchor pin{{.5,0,0},{-.5,0,0},.2,.25,25};
    HingeAlignment align;align.maxImpulse=2.5;
    HingeStop limit;limit.minimum=-.35;limit.maximum=.35;limit.maxImpulse=2.5;
    const Vec startP=jointMomentum(a,b),startL=jointAngularMomentum(a,b);
    Vec external{};
    double maxGap=0,maxTilt=0,maxAngle=0,maxWork=0;
    for(int i=0;i<1200;++i){
        Vec applied{0,.6*Step,0};b.angularMomentum+=applied;external+=applied;
        Vec axis=unit(scalevr::rotate(a.orientation,align.axisA)+scalevr::rotate(b.orientation,align.axisB));
        auto drive=actuateAxis(a,b,axis,2.*std::sin(2*Pi*.8*i*Step),2.,4.,.02);
        assert(drive.accepted);maxWork=std::max(maxWork,drive.positiveWork);
        for(int k=0;k<4;++k){
            auto link=solveAnchor(a,b,pin);
            auto tilt=solveHingeAlignment(a,b,align);
            auto bound=solveHingeStop(a,b,limit);
            assert(link.accepted&&tilt.accepted&&bound.accepted);
            maxGap=std::max(maxGap,link.separation);
            maxTilt=std::max(maxTilt,tilt.angleError);
            maxAngle=std::max(maxAngle,std::abs(bound.angle));
        }
        a.advance(Step);b.advance(Step);
    }
    double momentumResidual=length(jointMomentum(a,b)-startP);
    double angularResidual=length(jointAngularMomentum(a,b)-startL-external);
    std::cout<<"mixed_hinge ticks=1200 gap_m="<<maxGap<<" tilt_rad="<<maxTilt
             <<" max_angle_rad="<<maxAngle<<" work_J_tick="<<maxWork
             <<" P_error="<<momentumResidual<<" L_error="<<angularResidual<<'\n';
    assert(maxGap<.005&&maxTilt<.05&&maxAngle<=.352&&maxWork<=.02+1e-12);
    assert(momentumResidual<1e-9&&angularResidual<1e-8);
}

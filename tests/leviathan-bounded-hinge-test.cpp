#include "../src/leviathan-hinge-solve.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;

static RigidSwimBody segment(double m,Vec p,Vec inertia){
    RigidSwimBody b;b.body.mass=m;b.body.position=p;b.inertia=inertia;return b;
}
static HingeSolve configuration(){
    HingeSolve h;
    h.anchor={{.5,0,0},{-.5,0,0},.2,.25,100};
    h.alignment.maxImpulse=100;h.stop.maxImpulse=100;
    h.stop.minimum=-.35;h.stop.maximum=.35;
    h.maxSweeps=64;h.linearTolerance=1e-6;h.angularTolerance=1e-6;
    return h;
}
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum&&
        a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&
        a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
static void rejection(){
    auto a=segment(2,{-.5,0,0},{1,1,1}),b=segment(1,{.5,0,0},{.25,.25,.25});
    a.body.velocity={0,4,1};b.angularMomentum={.1,.2,1};
    auto x=a,y=b;auto h=configuration();
    h.anchor.maxImpulse=.01;h.alignment.maxImpulse=.01;h.stop.maxImpulse=.01;
    auto r=solveBoundedHinge(a,b,h);
    assert(r.status==HingeStatus::Unconverged&&same(a,x)&&same(b,y));
    assert(r.sweeps==64&&r.anchorImpulse<=.01+1e-14&&r.alignmentImpulse<=.01+1e-14&&r.stopImpulse<=.01+1e-14);
    std::cout<<"capped anchor_Ns="<<r.anchorImpulse<<" alignment_Nms="<<r.alignmentImpulse
             <<" stop_Nms="<<r.stopImpulse<<" residual_m_s="<<r.linearResidual<<" rollback=1\n";
    h=configuration();h.maxSweeps=1;
    r=solveBoundedHinge(a,b,h);
    assert(!r.accepted()&&same(a,x)&&same(b,y));
    h=configuration();h.anchor.maxImpulse=std::numeric_limits<double>::quiet_NaN();
    assert(solveBoundedHinge(a,b,h).status==HingeStatus::Invalid&&same(a,x)&&same(b,y));
    h=configuration();h.stop.axisB={0,1,0};
    assert(solveBoundedHinge(a,b,h).status==HingeStatus::Invalid&&same(a,x)&&same(b,y));
    h=configuration();r=solveBoundedHinge(a,b,h);
    assert(r.accepted()&&r.sweeps>1&&r.sweeps<=64);
    assert(r.linearResidual<=h.linearTolerance&&r.alignmentResidual<=h.angularTolerance&&r.stopResidual<=h.angularTolerance);
    assert(length(jointMomentum(a,b)-jointMomentum(x,y))<1e-10);
    assert(length(jointAngularMomentum(a,b)-jointAngularMomentum(x,y))<1e-10);
    std::cout<<"recovered sweeps="<<r.sweeps<<" residual_m_s="<<r.linearResidual
             <<" residual_rad_s="<<r.alignmentResidual<<" stop_rad_s="<<r.stopResidual<<"\n";
}
struct Outcome{RigidSwimBody a,b;double gap{},angle{},lin{},ang{},stop{},work{},p{},l{};unsigned rows{},ticks{},peak{};};
static Outcome replay(unsigned hz){
    Outcome o{segment(2,{-.5,0,0},{1,1,1}),segment(1,{.5,0,0},{.25,.25,.25})};
    o.b.orientation={std::sin(.01),0,0,std::cos(.01)};
    const auto h=configuration();
    const auto p0=jointMomentum(o.a,o.b),l0=jointAngularMomentum(o.a,o.b);
    Vec external{};
    OceanClock clock;
    const auto start=std::chrono::steady_clock::now();
    for(unsigned f=1;f<=hz*10;++f){
        auto ns=std::int64_t(f)*1000000000/hz-std::int64_t(f-1)*1000000000/hz;
        clock.advance(std::chrono::nanoseconds(ns),[&](std::uint64_t tick,double dt){
            const Vec torque{0,.6*dt,0};
            o.b.angularMomentum+=torque;external+=torque;
            const auto axis=unit(scalevr::rotate(o.a.orientation,h.alignment.axisA)+scalevr::rotate(o.b.orientation,h.alignment.axisB));
            const auto motor=actuateAxis(o.a,o.b,axis,2.*std::sin(2*Pi*.8*tick*dt),2.,4.,.02,dt);
            assert(motor.accepted&&motor.positiveWork<=.02+1e-12);
            auto r=solveBoundedHinge(o.a,o.b,h,dt);
            if(!r.accepted()){
                std::cerr<<"REJECT tick="<<tick<<" sweeps="<<r.sweeps<<" linear="<<r.linearResidual<<" angular="<<r.alignmentResidual<<" stop="<<r.stopResidual<<std::endl;
                std::abort();
            }
            o.rows+=r.sweeps;o.peak=std::max(o.peak,r.sweeps);
            o.gap=std::max(o.gap,r.gap);o.angle=std::max(o.angle,std::abs(r.angle));
            o.lin=std::max(o.lin,r.linearResidual);o.ang=std::max(o.ang,r.alignmentResidual);
            o.stop=std::max(o.stop,r.stopResidual);o.work+=r.positiveCorrectionWork;
            assert(o.a.advance(dt)&&o.b.advance(dt));
            o.p=std::max(o.p,length(jointMomentum(o.a,o.b)-p0));
            o.l=std::max(o.l,length(jointAngularMomentum(o.a,o.b)-l0-external));
            ++o.ticks;
        });
    }
    assert(o.ticks==1200&&clock.discardedTicks()==0&&clock.fractionUnits()==0);
    assert(o.gap<.005&&o.angle<=.352&&o.p<1e-9&&o.l<1e-8);
    const double elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    std::cout<<"replay_hz="<<hz<<" ticks="<<o.ticks<<" mean_sweeps="<<double(o.rows)/o.ticks
             <<" peak_sweeps="<<o.peak<<" max_gap_m="<<o.gap<<" max_angle_rad="<<o.angle
             <<" max_linear_m_s="<<o.lin<<" max_alignment_rad_s="<<o.ang<<" max_stop_rad_s="<<o.stop
             <<" positive_constraint_J="<<o.work<<" P_error="<<o.p<<" L_error="<<o.l
             <<" host_us_tick="<<elapsed/o.ticks<<"\n";
    return o;
}
static void stopAndEnergy(){
    auto a=segment(1,{0,0,0},{1,1,1}),b=a;
    b.orientation={0,0,std::sin(.34/2),std::cos(.34/2)};
    b.angularMomentum={0,0,4};
    const auto x=a,y=b;
    auto h=configuration();h.anchor.localA={};h.anchor.localB={};
    h.stop.maxImpulse=.01;
    auto r=solveBoundedHinge(a,b,h);
    assert(r.status==HingeStatus::Unconverged&&same(a,x)&&same(b,y));
    assert(r.stopImpulse<=.01+1e-14&&r.stopImpulse>=.01-1e-14&&r.stopResidual>1);
    std::cout<<"stop_capped_Nms="<<r.stopImpulse<<" stop_residual_rad_s="<<r.stopResidual<<" rollback=1\n";
    h.stop.maxImpulse=100;r=solveBoundedHinge(a,b,h);
    assert(r.accepted()&&r.stopResidual<=h.angularTolerance&&r.kineticChange<0);
    assert(a.advance(Step)&&b.advance(Step));
    const auto z=solveHingeStop(a,b,h.stop);
    assert(z.accepted&&z.angle<=h.stop.maximum+1e-12);
    // Separation correction can inject energy even with no motor. Explicit
    // zero numerical-energy allowance must refuse a biased rest correction.
    a=segment(1,{-.5,0,0},{1,1,1});b=segment(1,{.51,0,0},{1,1,1});
    const auto p=a,q=b;
    h=configuration();h.maxPositiveRowEnergy=0;
    r=solveBoundedHinge(a,b,h);
    assert(r.status==HingeStatus::EnergyBudget&&r.positiveCorrectionWork>0&&same(a,p)&&same(b,q));
    std::cout<<"energy_cap_J=0 proposed_positive_row_J="<<r.positiveCorrectionWork<<" rollback=1\n";
    h.maxPositiveRowEnergy=1.;
    r=solveBoundedHinge(a,b,h);
    assert(r.accepted()&&r.positiveCorrectionWork<=1.);
}
static void scaled(){
    // Geometric similarity: mass s^3, inertia s^5, linear speeds s,
    // angular speeds invariant; impulse caps scale s^4/s^5 accordingly.
    for(double f:{.001,.01,1.,40.,100.}){
        const double m=f*f*f,j=m*f*f;
        auto a=segment(2*m,{-.5*f,0,0},{j,j,j});
        auto b=segment(m,{.5*f,0,0},{.25*j,.25*j,.25*j});
        a.body.velocity={0,4*f,f};b.angularMomentum=Vec{.1,.2,1}*j;
        const auto p=jointMomentum(a,b),l=jointAngularMomentum(a,b);
        auto h=configuration();
        h.anchor.localA=h.anchor.localA*f;h.anchor.localB=h.anchor.localB*f;
        h.anchor.maxCorrectionSpeed*=f;h.anchor.maxImpulse*=m*f;
        h.alignment.maxImpulse*=j;h.stop.maxImpulse*=j;
        h.linearTolerance*=f;
        auto r=solveBoundedHinge(a,b,h);
        assert(r.accepted()&&r.linearResidual<=h.linearTolerance&&r.alignmentResidual<=h.angularTolerance);
        const double pe=length(jointMomentum(a,b)-p)/(m*f);
        const double le=length(jointAngularMomentum(a,b)-l)/j;
        assert(pe<1e-10&&le<1e-10);
        std::cout<<"scale="<<f<<" sweeps="<<r.sweeps<<" normalized_linear_m_s="<<r.linearResidual/f
                 <<" normalized_P_error="<<pe<<" normalized_L_error="<<le<<"\n";
    }
}

int main(){
    std::cout<<std::setprecision(12);
    rejection();stopAndEnergy();scaled();
    auto a=replay(72),b=replay(90),c=replay(120);
    assert(same(a.a,b.a)&&same(b.a,c.a)&&same(a.b,b.b)&&same(b.b,c.b));
    assert(a.rows==b.rows&&b.rows==c.rows);
    std::cout<<"PASS bounded hinge aggregate impulse, rollback, residual and cadence\n";
}

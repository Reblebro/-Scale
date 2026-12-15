// Exact W08 #116 header is staged only in CI. Both runs use identical
// production source and inputs; only public rate-envelope configuration differs.
#include "../src/leviathan-dynamic-tail.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
struct Result{unsigned ticks{};bool invalid{},rejected{};double peak{},p{},l{},e{},work{},gain{},thrust{};Vec displacement{};};
static Result run(Species s,double effort,double bend,double phase,double current,bool cap){
    LocalWater w(10.,{-60,-110,-60});w.velocity.fill({current,0,0});
    DynamicTail a(s,{0,-40,0});a.phase=phase;
    if(cap)a.stop.maxRelativeRate=s.maxJointRate;
    const Vec origin=a.center(),p0=a.momentum()+w.momentum(),l0=a.angularMomentum()+angularMomentumWater(w);
    const double e0=a.energy()+w.kineticEnergy();
    Result o;
    for(;o.ticks<720;++o.ticks){
        const auto before=a;const auto field=w.velocity;
        const auto z=a.step(w,{effort,bend});
        if(!z.accepted){
            assert(a.center()==before.center()&&a.momentum()==before.momentum()&&a.phase==before.phase&&w.velocity==field);
            o.rejected=true;break;
        }
        o.peak=std::max(o.peak,std::abs(z.rate)/s.maxJointRate);
        o.p=std::max(o.p,length(a.momentum()+w.momentum()-p0));
        o.l=std::max(o.l,length(a.angularMomentum()+angularMomentumWater(w)-l0));
        o.work+=z.motorWork+z.thrustWork;o.gain+=z.constraintGain;o.thrust+=z.thrustImpulse;
        if(std::abs(z.rate)>s.maxJointRate*1.05+1e-8||z.gap>=.01*s.length||
           std::abs(z.angle)>s.amplitude+.005||z.tilt>=.05||
           z.motorWork+z.thrustWork>s.power*effort*Step+1e-7){
            o.invalid=true;break;
        }
    }
    o.displacement=a.center()-origin;o.e=a.energy()+w.kineticEnergy()-e0-o.work-o.gain;
    assert(o.p<1e-7*std::max(1.,o.thrust)+1e-5);
    assert(o.l<1e-7*std::max(1.,o.thrust*s.length)+1e-4);
    assert(o.e<1e-7*std::max(1.,o.work+o.gain)+1e-4);
    std::cout<<std::setprecision(12)<<"W09_RATE cap="<<cap<<" length="<<s.length<<" effort="<<effort
             <<" phase="<<phase<<" bend="<<bend<<" current="<<current<<" ticks="<<o.ticks
             <<" peak_ratio="<<o.peak<<" invalid="<<o.invalid<<" rejected="<<o.rejected
             <<" P="<<o.p<<" L="<<o.l<<" Eupper="<<o.e<<'\n';
    return o;
}
struct Counts{unsigned cases{},complete{},rejected{},invalid{},mirror{};double peak{},p{},l{},e{};};
static Counts matrix(bool cap){
    Counts n;
    auto record=[&](Result a){
        ++n.cases;n.complete+=a.ticks==720&&!a.invalid&&!a.rejected;
        n.rejected+=a.rejected;n.invalid+=a.invalid;n.peak=std::max(n.peak,a.peak);
        n.p=std::max(n.p,a.p);n.l=std::max(n.l,a.l);n.e=std::max(n.e,a.e);
    };
    for(auto s:{ReefFish,Leviathan}){
        for(double effort:{.6,1.})for(double phase:{0.,Pi*.5,Pi,Pi*1.5}){
            const auto a=run(s,effort,.8,phase,0,cap);
            const auto b=run(s,effort,-.8,std::remainder(phase+Pi,2*Pi),0,cap);
            record(a);record(b);
            n.mirror+=a.ticks!=b.ticks||std::abs(a.displacement.x+b.displacement.x)>1e-6*s.length||
                std::abs(a.displacement.z-b.displacement.z)>1e-6*s.length;
        }
        for(double bend:{-.8,0.,.8})record(run(s,.6,bend,0,.3,cap));
        const auto idle=run(s,0,0,0,0,cap);
        record(idle);assert(idle.ticks==720&&idle.work==0&&length(idle.displacement)<1e-9);
    }
    std::cout<<"W09_RATE_SUMMARY cap="<<cap<<" cases="<<n.cases<<" completed="<<n.complete<<" rejected="<<n.rejected
             <<" accepted_invalid="<<n.invalid<<" mirror_failures="<<n.mirror<<" max_rate_ratio="<<n.peak
             <<" max_P="<<n.p<<" max_L="<<n.l<<" max_positive_Eupper="<<n.e<<std::endl;
    return n;
}
int main(){
    const auto baseline=matrix(false),candidate=matrix(true);
    assert(baseline.cases==40&&candidate.cases==40);
    // Preserve independent W04 original anatomical tolerances and matched
    // phase controls. Do not assert baseline failure: #116 may fix some cases.
    assert(candidate.invalid==0&&candidate.complete==40&&candidate.mirror==0);
}

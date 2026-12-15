#include "../src/leviathan-hinge-solve.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static RigidSwimBody body(double mass,Vec pos,Vec inertia){
    RigidSwimBody b;b.body.mass=mass;b.body.position=pos;b.inertia=inertia;return b;
}
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum&&
        a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
int main(){
    std::cout<<std::setprecision(12);
    for(double sign:{-1.,1.}){
        auto a=body(2,{0,0,0},{1,1,1}),b=body(1,{0,0,0},{.25,.25,.25});
        b.angularMomentum={0,0,sign*2};
        auto originalA=a,originalB=b;
        HingeSolve h;h.stop.maxRelativeRate=3.;h.stop.minimum=-.5;h.stop.maximum=.5;
        const auto l=jointAngularMomentum(a,b);
        const auto e=a.energy()+b.energy();
        const auto result=solveBoundedHinge(a,b,h);
        assert(result.accepted()&&std::abs(dot(b.omega()-a.omega(),{0,0,1})-sign*3)<1e-12);
        assert(length(jointAngularMomentum(a,b)-l)<1e-12&&a.energy()+b.energy()<e);
        assert(std::abs(result.stopImpulse-1.)<1e-12);
        std::cout<<"rate_sign="<<sign<<" stop_impulse_Nms="<<result.stopImpulse
                 <<" kinetic_change_J="<<result.kineticChange<<" residual="<<result.stopResidual<<'\n';
        a=originalA;b=originalB;h.stop.maxImpulse=.1;
        auto fail=solveBoundedHinge(a,b,h);
        assert(fail.status==HingeStatus::Unconverged&&same(a,originalA)&&same(b,originalB));
        assert(fail.stopImpulse<=.1+1e-14&&fail.stopResidual>4.);
        h.stop.maxImpulse=10;h.stop.maxRelativeRate=-1;
        assert(solveBoundedHinge(a,b,h).status==HingeStatus::Invalid&&same(a,originalA)&&same(b,originalB));
        // Predictive stop is tighter than rate cap near the end of travel.
        h.stop.maxRelativeRate=3;
        b.orientation={0,0,std::sin(sign*.49/2),std::cos(.49/2)};
        auto near=solveBoundedHinge(a,b,h);
        assert(near.accepted()&&std::abs(dot(b.omega()-a.omega(),{0,0,1}))<=1.2+1e-12);
        assert(a.advance(Step)&&b.advance(Step));
        auto after=solveHingeStop(a,b,h.stop);
        assert(after.accepted&&std::abs(after.angle)<=.5+1e-12);
    }
    // Off-centre anchors: enforce the rate after interacting anchor rows,
    // not just after the motor; keep actual row expenditure bounded.
    auto a=body(2,{-.5,0,0},{1,1,1}),b=body(1,{.5,0,0},{.25,.25,.25});
    HingeSolve h;h.anchor.localA={.5,0,0};h.anchor.localB={-.5,0,0};
    h.stop.maxRelativeRate=1.5;h.maxSweeps=64;
    b.body.velocity={0,4,0};b.angularMomentum={0,0,2};
    auto p=jointMomentum(a,b),l=jointAngularMomentum(a,b);
    const auto z=solveBoundedHinge(a,b,h);
    assert(z.accepted()&&z.linearResidual<=h.linearTolerance&&z.stopResidual<=h.angularTolerance);
    assert(std::abs(dot(b.omega()-a.omega(),{0,0,1}))<=1.5+h.angularTolerance);
    assert(length(jointMomentum(a,b)-p)<1e-10&&length(jointAngularMomentum(a,b)-l)<1e-10);
    std::cout<<"coupled_rows="<<z.sweeps<<" final_rate="<<dot(b.omega()-a.omega(),{0,0,1})
             <<" linear_residual="<<z.linearResidual<<" stop_residual="<<z.stopResidual<<'\n';
    std::cout<<"PASS passive hinge rate/angle envelope and rollback\n";
}

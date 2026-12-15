#include "../src/leviathan-flow.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace leviathan;
int main(){
    LocalWater initial(.25,{-1,-2,-3});initial.velocity.fill({.3,-.2,.1});
    WaterFlow flow;flow.pressureImpulse.fill(.125);const auto pressure=flow.pressureImpulse;
    auto rejected=[&](LocalWater w){
        auto before=w.velocity;
        assert(!w.validMetadata()&&!WaterFlow::valid(w));
        assert(!w.sample({0,-1,-2}));
        assert(!flow.project(w).accepted&&flow.pressureImpulse==pressure);
        const auto r=flow.advance(w);
        assert(!r.accepted&&r.failure==WaterFlow::Failure::InvalidInput&&r.advancedSeconds==0);
        assert(!flow.step(w)&&!flow.transport(w,Step));
        assert(w.velocity==before&&flow.pressureImpulse==pressure);
        Body body;body.position={0,-1,-2};body.velocity={1,0,0};
        const Vec v=body.velocity;
        assert(dragImpulse(body,w,Step)==Vec{}&&body.velocity==v&&w.velocity==before);
        assert(poweredImpulse(body,w,body.position,{1,0,0},1,1)==0&&body.velocity==v);
    };
    constexpr double nan=std::numeric_limits<double>::quiet_NaN();
    constexpr double inf=std::numeric_limits<double>::infinity();
    int cases=0;
    for(double bad:{nan,inf,-inf,0.,-1.}){
        auto w=initial;w.cellSize=bad;rejected(w);++cases;
        w=initial;w.density=bad;rejected(w);++cases;
        w=initial;w.cellMass=bad;rejected(w);++cases;
    }
    for(int axis=0;axis<3;++axis)for(double bad:{nan,inf,-inf}){
        auto w=initial;w.origin[axis]=bad;rejected(w);++cases;
    }
    auto mismatch=initial;mismatch.cellMass*=1.001;rejected(mismatch);++cases;
    auto overflow=initial;overflow.cellSize=1e200;rejected(overflow);++cases;
    auto underflow=initial;underflow.cellSize=1e-200;rejected(underflow);++cases;
    // W12's independent discriminator: representable mass is not sufficient
    // if its reciprocal overflows. Both pressure and sampling must refuse it.
    LocalWater extreme(1e-100,{},1e-10);assert(extreme.cellMass>0.);
    assert(!std::isfinite(1./extreme.cellMass));rejected(extreme);++cases;
    // Finite but extreme coordinates may overflow the world-to-grid quotient.
    LocalWater huge(.25,{1e308,0,0});assert(!huge.sample({-1e308,0,0}));
    // A bad velocity inside the interpolation stencil must not escape to an actuator.
    auto broken=initial;broken.velocity[0].x=nan;
    assert(!broken.sample(broken.origin+Vec{.125,.125,.125}));
    assert(!WaterFlow::valid(broken));
    // Legitimate scales and fluid densities, including arbitrary constructor
    // densities used by the new profiled water adapter, remain valid.
    int valid=0;
    for(double dx:{.001,.25,2.,8.,1000.})for(double rho:{997.,1025.,1040.}){
        LocalWater w(dx,{-dx,-dx,-dx},rho);w.velocity.fill({.3,-.2,.1});
        auto sample=w.sample(w.origin+Vec{dx,dx,dx});
        assert(w.validMetadata()&&WaterFlow::valid(w)&&sample&&sample->inverseMass>0);
        assert(length(sample->velocity-Vec{.3,-.2,.1})<1e-14);
        WaterFlow test;assert(test.advance(w).accepted);++valid;
    }
    std::cout<<"PASS metadata rejected="<<cases<<" valid_scale_density_cases="<<valid
        <<" nonfinite sample stencil and finite-coordinate overflow rejected; original field/pressure/body unchanged\n";
}

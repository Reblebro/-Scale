// Independent table and fixed-surface shear reference. No drag calibration.
// MIT Seawater Property Tables, 9 Dec 2023, printed page 3:
// https://web.mit.edu/seawater/2017_MIT_Seawater_Property_Tables_r2b_2023c.pdf
// Nayar et al. 2016 doi:10.1016/j.desal.2016.02.024;
// Sharqawy et al. 2010 doi:10.5004/dwt.2010.1079.
#include "../src/leviathan-water-properties.hpp"
#include <iostream>
#include <iomanip>
using namespace leviathan;
namespace {
void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void near(double a,double b,double tol,const char* why){need(std::isfinite(a)&&std::abs(a-b)<=tol,why);}
void table(){
    // Published kinematic viscosity, in 1e-7 m^2/s, atmospheric pressure.
    const double t[]{0,20,40},s[]{0,35,50};
    const double nu[3][3]={{17.92,18.54,18.90},{10.04,10.50,10.75},{6.58,6.95,7.12}};
    double maxRelative=0;
    for(int i=0;i<3;++i)for(int j=0;j<3;++j){
        auto p=nearSurfaceWater(t[i],s[j]);need(bool(p),"property unavailable");
        const double ref=nu[i][j]*1e-7;
        const double error=std::abs(p->kinematicViscosity-ref)/ref;
        maxRelative=std::max(maxRelative,error);
        // Cross-correlation tolerance, not claimed measurement uncertainty.
        need(error<.002,"kinematic viscosity cross-correlation disagreement");
        auto f=molecularDiffusionFraction(t[i],s[j],1,Step);
        auto fine=molecularDiffusionFraction(t[i],s[j],.5,Step);
        auto coarse=molecularDiffusionFraction(t[i],s[j],2,Step);
        need(f&&fine&&coarse,"valid molecular stencil rejected");
        near(*fine/(*f),4,1e-12,"fine grid scaling");
        near(*coarse/(*f),.25,1e-12,"coarse grid scaling");
        near(*f,p->kinematicViscosity*Step,1e-20,"SI conversion");
    }
    std::cout<<"TABLE cases=9 max_relative_nu_error="<<maxRelative<<"\n";
}
struct Trial {RigidSwimBody body;LocalWater water;Vec impulse{};double loss{};};
Trial run(double t,double s,int pieces,Vec boost){
    auto w=makeNearSurfaceWater(1.5,{-9,-18,-9},t,s);need(bool(w),"patch construction");
    Trial v{RigidSwimBody{},*w};
    v.body.body.position={0,-10,0};v.body.body.velocity=Vec{2,.2,0}+boost;
    v.water.velocity.fill(boost);
    // One fixed point, normal and pose; no integration, no other forces.
    // Layer thickness deliberately chosen as a mathematical test parameter,
    // not a physical swimmer boundary-layer calibration.
    const ShearSurface face{{0,.4,0},{0,1,0},.8,.75,0.,.0001};
    auto geometry=std::span<const ShearSurface>(&face,1);
    auto p0=v.body.body.momentum()+v.water.momentum();
    auto e0=v.body.energy()+v.water.kineticEnergy();
    for(int i=0;i<pieces;++i){
        auto r=applyProfiledSurfaceShear(v.body,v.water,t,s,geometry,Step/pieces);
        need(r.accepted&&r.applied==1,"profiled shear rejected");
        v.impulse+=r.bodyImpulse;v.loss+=r.dissipated;
    }
    need(v.impulse.x<0&&v.loss>0,"dissipation absent");
    near(v.body.body.velocity.y,.2+boost.y,1e-12,"normal force manufactured");
    near(length(v.body.body.momentum()+v.water.momentum()-p0),0,1e-6,"linear momentum");
    near(e0-v.body.energy()-v.water.kineticEnergy(),v.loss,1e-6,"energy loss ledger");
    return v;
}
void shear(){
    double maxSplit=0,maxBoost=0,maxField=0;
    for(double t:{0.,20.,40.})for(double s:{0.,35.,50.}){
        auto a=run(t,s,1,{}),b=run(t,s,8,{}),g=run(t,s,1,{.3,0,-.2});
        maxSplit=std::max(maxSplit,length(a.impulse-b.impulse));
        maxBoost=std::max(maxBoost,length(a.impulse-g.impulse));
        for(int i=0;i<LocalWater::Count;++i)
            maxField=std::max(maxField,length(a.water.velocity[i]-b.water.velocity[i]));
        near(length(a.body.body.velocity-b.body.body.velocity),0,1e-12,"fixed point subdivision velocity");
        near(length(a.body.angularMomentum-b.body.angularMomentum),0,1e-11,"fixed point subdivision torque");
        near(a.loss,b.loss,1e-11,"fixed point subdivision work");
    }
    near(maxSplit,0,1e-11,"fixed point subdivision impulse");
    near(maxBoost,0,1e-11,"Galilean shear impulse");
    near(maxField,0,1e-12,"fixed point subdivision water");
    std::cout<<"SHEAR profiles=9 max_split_impulse_Ns="<<maxSplit<<" max_boost_impulse_Ns="<<maxBoost<<" max_field_error_mps="<<maxField<<"\n";
}
}
int main(){try{
    std::cout<<std::setprecision(12);table();shear();
    std::cout<<"PASS published kinematic viscosity, SI grid scaling, fixed-pose shear subdivision and boost invariance\n";
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}

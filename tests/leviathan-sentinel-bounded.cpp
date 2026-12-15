// Independent W7 advanced-water oracle, compiled against the pinned W7 candidate.
// The baseline does not provide WaterFlow::advance; never silently skip that test.
#include "../src/leviathan-flow.hpp"
#include <iostream>
#include <iomanip>
using namespace leviathan;
namespace {
unsigned checks=0;
void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
void near(double actual,double expected,double tol,const char* why){
    if(!std::isfinite(actual)||std::abs(actual-expected)>tol){
        std::cerr<<why<<" actual="<<actual<<" expected="<<expected<<" tolerance="<<tol<<"\n";
        check(false,why);
    }
    ++checks;
}
void substepAndRollback(){
    LocalWater water(.1);
    water.velocity.fill({30,0,0});
    const auto original=water.velocity;
    WaterFlow flow;
    flow.pressureImpulse[0]=.125;
    const auto priorPressure=flow.pressureImpulse;
    auto rejected=flow.advance(water,Step,0,1);
    check(!rejected.accepted&&rejected.failure==WaterFlow::Failure::SubstepBudget,"one-substep budget must reject");
    near(rejected.advancedSeconds,0,0,"rejected tick must not advance time");
    check(water.velocity==original,"rejected substep changed water");
    check(flow.pressureImpulse==priorPressure,"rejected substep changed committed pressure");
    const auto accepted=flow.advance(water,Step,0,16);
    check(accepted.accepted,"adequately budgeted current rejected");
    near(accepted.advancedSeconds,1./120.,1e-15,"accepted elapsed seconds");
    // Current is uniform, so exact time coverage needs ceil(2.5/.79)=4 substeps.
    check(accepted.substeps==4,"unexpected uniform-current substep count");
    check(accepted.maxCfl<=.8,"CFL bound violated");
    check(water.velocity==original,"uniform current changed");
    near(length(accepted.momentumResidual),0,1e-9,"uniform-current momentum");
    std::cout<<"SUBSTEPS count="<<accepted.substeps<<" max_cfl="<<accepted.maxCfl
             <<" advanced_s="<<accepted.advancedSeconds<<" rejected_time_s="<<rejected.advancedSeconds<<"\n";
}
void pressureRollback(){
    LocalWater water;
    const double k=2*Pi/LocalWater::Side;
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x)
        water.velocity[LocalWater::index(x,y,z)]={.3*std::sin(k*x),.17*std::cos(2*k*y),.11*std::sin(3*k*z)};
    WaterFlow flow;
    flow.pressureImpulse[0]=.125;
    const auto initial=water.velocity;
    const auto pressure=flow.pressureImpulse;
    const auto rejected=flow.advance(water,Step,0,16,1,1e-8);
    check(!rejected.accepted&&rejected.failure==WaterFlow::Failure::Projection,"underconverged pressure tick must reject");
    near(rejected.advancedSeconds,0,0,"rejected pressure advanced time");
    check(water.velocity==initial,"underconverged pressure changed committed water");
    check(flow.pressureImpulse==pressure,"underconverged pressure changed committed pressure");
    const auto accepted=flow.advance(water,Step,0,16,128,1e-8);
    check(accepted.accepted,"fully budgeted projection rejected");
    check(accepted.maxResidual<=1e-8,"accepted pressure residual exceeded tolerance");
    check(accepted.after<=1e-8,"accepted divergence exceeded tolerance");
    std::cout<<"ROLLBACK rejected_residual_s_inv="<<rejected.maxResidual
             <<" accepted_max_residual_s_inv="<<accepted.maxResidual<<" accepted_divergence_s_inv="<<accepted.after<<"\n";
}
void shearDiffusion(){
    constexpr double viscosity=.1,spacing=.25,amplitude=.3;
    const double k=2*Pi/LocalWater::Side;
    LocalWater water(spacing);
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x)
        water.velocity[LocalWater::index(x,y,z)]={amplitude*std::sin(k*y),0,0};
    const auto initial=water.velocity;
    WaterFlow flow;
    const auto r=flow.advance(water,Step,viscosity);
    check(r.accepted&&r.substeps==1,"small single-step shear rejected");
    const double factor=1-4*viscosity*Step/(spacing*spacing)*std::pow(std::sin(k/2),2);
    const double continuum=std::exp(-viscosity*std::pow(k/spacing,2)*Step);
    double discreteError=0,continuumError=0;
    for(int i=0;i<LocalWater::Count;++i){
        discreteError=std::max(discreteError,length(water.velocity[i]-initial[i]*factor));
        continuumError=std::max(continuumError,length(water.velocity[i]-initial[i]*continuum));
    }
    near(discreteError,0,1e-12,"exact discrete diffusion eigenmode");
    check(r.energyAfter<r.energyBefore,"viscous shear failed to dissipate energy");
    near(r.after,0,1e-12,"shear divergence");
    near(length(r.momentumResidual),0,1e-9,"shear momentum");
    std::cout<<"SHEAR factor="<<factor<<" continuum_factor="<<continuum
             <<" discrete_error_m_s="<<discreteError<<" continuum_error_m_s="<<continuumError<<"\n";
}
}
int main(){
    try{
        std::cout<<std::setprecision(12);
        substepAndRollback();pressureRollback();shearDiffusion();
        std::cout<<"PASS advanced water independent checks="<<checks<<"\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}

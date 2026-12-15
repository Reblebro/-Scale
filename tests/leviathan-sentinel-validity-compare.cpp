// Comparative diagnostic: one common water metadata contract, no production edit.
#include "../src/leviathan-flow.hpp"
#include <iostream>
#include <iomanip>
#include <limits>
using namespace leviathan;
namespace {
struct Case {const char* label;LocalWater water;bool expect;};
void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
bool examine(Case c){
    WaterFlow flow;flow.pressureImpulse[0]=.25;
    auto original=c.water.velocity;
    auto pressure=flow.pressureImpulse;
    const bool valid=WaterFlow::valid(c.water);
    const auto sample=c.water.sample(c.water.origin+Vec{6,6,6}*c.water.cellSize);
    const auto report=flow.project(c.water);
    if(!report.accepted)require(c.water.velocity==original&&flow.pressureImpulse==pressure,"rejected projection mutated state");
    std::cout<<"METADATA case="<<c.label<<" expected="<<c.expect<<" valid="<<valid
             <<" sampled="<<bool(sample)<<" projected="<<report.accepted<<"\n";
    return valid==c.expect&&bool(sample)==c.expect&&report.accepted==c.expect;
}
}
int main(){
    try{
        std::cout<<std::setprecision(12);
        bool all=true;
        for(double cell:{.001,1.,2.,40.})for(double density:{998.,1025.}){
            Case c{"physical",LocalWater(cell,{-6,-6,-6},density),true};
            require(examine(c),"normal physical patch rejected");
        }
        LocalWater w;
        auto zero=w;zero.density=0;
        auto badOrigin=w;badOrigin.origin.x=std::numeric_limits<double>::quiet_NaN();
        auto badMass=w;badMass.cellMass*=1.01;
        require(examine({"zero_density",zero,false}),"zero density accepted");
        require(examine({"nan_origin",badOrigin,false}),"NaN origin accepted");
        require(examine({"mass_mismatch",badMass,false}),"wrong mass accepted");
        // A finite but subnormal cell mass may have an infinite inverse.
        // A shared valid field must support the paired body/sample operations.
        const LocalWater tiny(1.,{-6,-6,-6},1e-310);
        require(!std::isfinite(1./tiny.cellMass),"fixture inverse did not overflow");
        all=examine({"nonrepresentable_inverse_mass",tiny,false})&&all;
        return all?0:2;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}

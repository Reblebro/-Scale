#include "vr-world.hpp"
#include "vr-fractal-bridge.hpp"
#include <iostream>
int main(){
    scalevr::LabWorld w{true};
    const auto& l=scalevr::QuestMiniatureLocations;
    unsigned valid=0;
    for(unsigned i=0;i<l.size();++i){auto p=l[i];auto y=w.height(p);bool landing=w.landing(p);
        auto site=fractal::conform({fractal::Kind(i),p,8265+i},[&](double x,double z){return w.height({x,0,z}).value_or(std::numeric_limits<double>::quiet_NaN());});
        auto child=site?fractal::nest(*site):std::nullopt;
        std::cout<<i<<" "<<p.x<<","<<p.z<<" terrain="<<y.value_or(-99)<<" landing="<<landing<<" parent="<<bool(site)<<" nested="<<bool(child)<<"\n";
        valid+=landing&&site&&child;
    }
    return valid==3?0:1;
}

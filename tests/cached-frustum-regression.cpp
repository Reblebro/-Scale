#include "../src/view-visibility.hpp"
#include <chrono>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>
using namespace viewvisibility;
void check(bool test,const char* msg){if(!test)throw std::runtime_error(msg);}
// Reference equations from the renderer before preparing the planes once
// per frame. Kept independent so comparison detects a changed decision.
bool reference(Sphere sphere,Vec eye,Vec forward,Vec right,Vec up,
               double fov,double aspect,double near,double far,double playerScale){
    if(!sphere.valid||fov<=0||aspect<=0||far<=near||!std::isfinite(fov)||!std::isfinite(aspect))return true;
    const Vec d=sphere.center-eye;
    if(!std::isfinite(d.x)||!std::isfinite(d.y)||!std::isfinite(d.z))return true;
    if(length(d)<=sphere.radius+2.5*std::max(.001,playerScale))return true;
    const double r=sphere.radius+std::max(.02*length(d),.05*std::max(1.,playerScale));
    const double depth=dot(d,forward);
    if(depth+r<near||depth-r>far)return false;
    for(const auto p:{forward*(aspect/fov)+right,forward*(aspect/fov)-right,forward/fov+up,forward/fov-up})
        if(dot(d,p)+r*length(p)<0)return false;
    return true;
}
int main(){
    std::vector<Sphere> objects;
    objects.reserve(310'000);
    for(int i=0;i<300'000;++i)
        objects.push_back({{std::sin(i*.43)*311,std::cos(i*.31)*211,std::sin(i*.0215)*266},
                          .1+(i%131)*.3,true});
    objects.push_back({{},3,false});
    objects.push_back({{std::numeric_limits<double>::infinity(),0,0},.3,true});
    int accepted=0,rejected=0;
    for(double aspect:{.42,1.,16./9.,4.,0.})
    for(double scale:{.00025,1.,8.}){
        const Vec eye{3.,2.,-4.},forward=unit(Vec{.64,-.13,.51});
        const Vec right=unit(cross(forward,{0,1,0})),up=cross(right,forward);
        const auto c=prepare(eye,forward,right,up,1.2,aspect,.025*scale,186.,scale);
        for(const auto o:objects){
            const bool now=visible(o,c);
            check(now==reference(o,eye,forward,right,up,1.2,aspect,.025*scale,186.,scale),
                  "cached planes changed a culling decision");
            if(now)++accepted;else ++rejected;
        }
    }
    check(accepted>0&&rejected>0,"geometry fixture did not exercise both paths");
    std::cout<<"PASS: "<<accepted+rejected<<" identical frustum decisions at portrait, square, wide and invalid aspect ratios, across three player scales\n";
}

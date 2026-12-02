#include "../src/contact-rig.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(){
    using namespace contact;
    unsigned long frames=0, independentlyMoving=0, allSupported=0, removals=0;
    for(double scale:{.001,.1,1.,3.})
    for(int hz:{30,60,120}){
        Rig rig;
        bool removed=false;
        Vec hole{};
        Queries scene;
        scene.cast=[&](Vec from,Vec dir,double reach)->std::optional<Surface>{
            if(dir.y>=-1e-9 || from.y<=0)return {};
            const double t=-from.y/dir.y;
            if(t<0 || t>reach)return {};
            Vec p=from+dir*t;
            if(removed && std::hypot(p.x-hole.x,p.z-hole.z)<.22*scale)return {};
            return Surface{p,{0,1,0},{}};
        };
        scene.follow=[](Surface&){return true;};
        const double dt=1./hz;
        for(int i=0;i<hz*3;i++)rig.update({{},scale,0},true,false,false,{},5.1,dt,scene);
        for(auto& l:rig.limbs)require(l.phase==Phase::Stance,"initial four-point stance missing");
        hole=rig.limbs[2].support.point;
        removed=true;
        rig.update({{},scale,0},true,false,false,{},5.1,dt,scene);
        require(rig.limbs[2].phase!=Phase::Stance ||
            length(rig.limbs[2].support.point-hole)>=.22*scale,"destroyed contact remains planted");
        ++removals;
        removed=false;
        for(int i=0;i<hz*8;i++){
            const double time=i*dt;
            Vec pos{.06*scale*std::sin(time),0,.75*scale*time};
            rig.update({pos,scale,.12*std::sin(time)},true,false,false,{},5.1,dt,scene);
            int swing=0,planted=0;
            for(int j=0;j<4;j++){
                const auto& l=rig.limbs[j];
                const auto& c=j<2?rig.pose.legs[j]:rig.pose.arms[j-2];
                const auto bones=j<2?rig.anatomy.leg:rig.anatomy.arm;
                require(std::abs(length(c.root-c.joint)-bones.upper)<1e-7,"upper bone stretch");
                require(std::abs(length(c.joint-c.tip)-bones.lower)<1e-7,"lower bone stretch");
                if(l.phase==Phase::Swing)++swing;
                if(c.planted){
                    ++planted;
                    const Vec end=l.support.point+l.support.normal*(c.pad*scale);
                    require(length(rig.frame.point(c.tip)-end)<.02*scale+1e-12,"planted tip slides");
                }
            }
            independentlyMoving+=swing==1&&planted>=2;
            allSupported+=planted==4;
            ++frames;
        }
        rig.update({{0,0,6*scale},scale,0},true,false,true,{},5.1,dt,scene);
        for(auto& l:rig.limbs)require(l.phase==Phase::Free,"airborne limb falsely supported");
    }
    require(independentlyMoving>0,"no independent weight-transfer frames");
    require(allSupported>0,"no four-point support frames");
    std::cout<<"PASS anatomy: "<<frames<<" frames; "<<removals<<" destroyed contacts released; "
             <<independentlyMoving<<" independent supported swing frames; "<<allSupported<<" four-contact frames\n";
}

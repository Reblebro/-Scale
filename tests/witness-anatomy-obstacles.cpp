// Additional deterministic terrain fixture; NOT proof of in-engine wall traversal.
#include "../src/contact-rig.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
struct Obstacle { Vec lo,hi; bool active=true; };
int main(){
    using namespace contact;
    unsigned frames=0, wallFrames=0, released=0, stairFrames=0;
    for(double scale:{.001,.1,1.,3.})for(int hz:{30,60,120}){
        std::array<Obstacle,3> obstacles={{{{-4,-1,-4},{4,0,5},true},
            {{-2,0,1.7},{2,3.2,2.6},true},
            {{-2,0,-1.55},{-.05,.28,-.55},false}}};
        Queries scene;
        scene.cast=[&](Vec from,Vec dir,double reach)->std::optional<Surface>{
            std::optional<Surface> best;
            double nearest=reach;
            for(const auto& box:obstacles){
                if(!box.active)continue;
                // World space rays against body-scale solid boxes.
                double enter=0,leave=nearest;Vec normal{};
                bool miss=false;
                for(int axis=0;axis<3;++axis){
                    const double lo=box.lo[axis]*scale,hi=box.hi[axis]*scale;
                    if(std::abs(dir[axis])<1e-12){
                        if(from[axis]<lo || from[axis]>hi){miss=true;break;}
                        continue;
                    }
                    double a=(lo-from[axis])/dir[axis],b=(hi-from[axis])/dir[axis];
                    double sign=-1;
                    if(a>b){std::swap(a,b);sign=1;}
                    if(a>enter){enter=a;normal={};normal[axis]=sign;}
                    leave=std::min(leave,b);
                    if(leave<enter){miss=true;break;}
                }
                if(!miss && length(normal)>.5 && enter>=0 && enter<=nearest){
                    nearest=enter;best=Surface{from+dir*enter,normal,{}};
                }
            }
            return best;
        };
        scene.follow=[](Surface&){return true;};
        Rig rig;
        const double dt=1./hz;
        unsigned localWall=0;
        auto wallContact=[&](const Limb& l){
            return l.phase==Phase::Stance && l.support.normal.z<-.5 &&
                std::abs(l.support.point.z/scale-1.7)<1e-7;
        };
        for(int i=0;i<hz*3;++i){
            // Prescribed body motion, so only contact acquisition is evaluated.
            const double y=.2+std::min(1.,i*dt*.5);
            rig.update({{0,y*scale,0},scale,0},true,true,false,{0,0,1},5.1,dt,scene);
            bool any=false;
            for(int j=2;j<4;++j)any|=wallContact(rig.limbs[j]);
            localWall+=any;++frames;
        }
        wallFrames+=localWall;
        check(localWall>0,"no wall handhold at tested scale/frequency");
        // Let the wall vanish while the body is still in climbing mode.
        obstacles[1].active=false;
        rig.update({{0,1.2*scale,0},scale,0},true,true,false,{0,0,1},5.1,dt,scene);
        for(const auto& limb:rig.limbs)check(!wallContact(limb),"destroyed vertical face still supports limb");
        ++released;
        // An asymmetric step under one rear foot must not change bone lengths.
        obstacles[2].active=true;rig={};
        for(int i=0;i<hz*3;++i){
            rig.update({{},scale,0},true,false,false,{},5.1,dt,scene);
            for(int j=0;j<4;++j){
                const auto& c=j<2?rig.pose.legs[j]:rig.pose.arms[j-2];
                const auto b=j<2?rig.anatomy.leg:rig.anatomy.arm;
                check(std::abs(length(c.root-c.joint)-b.upper)<1e-7 &&
                      std::abs(length(c.joint-c.tip)-b.lower)<1e-7,"uneven terrain stretched bones");
            }
            if(rig.limbs[0].phase==Phase::Stance &&
               rig.limbs[1].phase==Phase::Stance &&
               std::abs(rig.limbs[0].support.point.y-rig.limbs[1].support.point.y)>.2*scale)++stairFrames;
        }
    }
    check(stairFrames>0,"asymmetric step did not produce different rear support heights");
    std::cout<<"PASS obstacle fixture: wall frames="<<wallFrames<<"/"<<frames
             <<" destroyed wall scenarios="<<released<<" asymmetric rear support frames="<<stairFrames<<"\n";
}

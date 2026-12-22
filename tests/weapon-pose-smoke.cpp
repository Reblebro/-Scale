#include "../src/weapon-pose.hpp"
#include <iostream>
#include <stdexcept>
static void check(bool pass,const char* msg){if(!pass)throw std::runtime_error(msg);}
int main(){
    using namespace weaponpose;
    unsigned long cases=0;
    double worstOld=0,worstNew=0,minClearance=1.;
    for(double yaw:{-Pi,-1.7,0.,.73,Pi})
    for(double pitch:{-1.54,-1.2,-.5,0.,.5,1.2,1.54})
    for(double size:{1e-7,1e-5,.001,.1,1.,2.})
    for(double recoil:{0.,.25,.77,1.})
    for(double sway:{0.,1.})
    for(double cycle:{0.,1.5,3.,4.5})
    for(bool ads:{false,true}){
        const Vec eye{.125,-.25,.5};
        const Vec f=viewDirection(yaw,pitch),r{std::cos(yaw),0,std::sin(yaw)},u=cross(r,f);
        const double near=std::max(2e-7,.034*size);
        const auto p=make(eye,yaw,pitch,size,near,ads,recoil,sway,cycle);
        const auto barrel=unit(p.point({0,0,1})-p.origin);
        const double error=std::acos(std::clamp(dot(barrel,f),-1.,1.));
        check(error<=.06*recoil+1e-7,"weapon pitch must follow camera");
        if(recoil==0){
            const Vec old=viewDirection(yaw,-pitch);
            worstOld=std::max(worstOld,std::acos(std::clamp(dot(old,f),-1.,1.)));
            worstNew=std::max(worstNew,error);
        }
        const Vec center=p.point(OpticCenter)-eye;
        if(ads){
            check(std::abs(dot(center,r))/size<1e-8,"ADS optic horizontal drift");
            check(std::abs(dot(center,u))/size<1e-8,"ADS optic vertical drift");
        }
        for(double x:{-.45,.45})for(double y:{-.65,UpperY})for(double z:{RearZ,1.18}){
            const double depth=dot(p.point({x,y,z})-eye,f);
            minClearance=std::min(minClearance,(depth-near)/size);
            check(depth>=near+Clearance*size-1e-12,"near-plane clearance");
        }
        const Vec muzzle=p.point({0,0,1.18});
        check(dot(unit(muzzle-p.origin),barrel)>.999999999,"muzzle flash transform mismatch");
        // Camera-space projections must be identical at all world pitches.
        const auto flat=make(eye,0,0,size,near,ads,recoil,sway,cycle);
        for(double aspect:{.75,1.,4./3.,16./9.,21./9.,32./9.})
        for(double fov:{.833333,1.,1.25,1.6,2.2}){
            for(Vec sample:{Vec{0,0,-.96},OpticCenter,Vec{0,0,1.168}}){
                const auto q=p.point(sample)-eye, q0=flat.point(sample)-eye;
                const double depth=dot(q,f);
                const double nx=dot(q,r)*fov/(aspect*depth),ny=dot(q,u)*fov/depth;
                check(std::abs(nx-q0.x*fov/(aspect*-q0.z))<1e-7,"horizontal pitch/yaw projection drift");
                check(std::abs(ny-q0.y*fov/-q0.z)<1e-7,"vertical pitch/yaw projection drift");
                ++cases;
            }
        }
    }
    const auto at = [](int hz, int frames, bool aiming, double start){
        double aim=start, remaining=1.;
        for(int i=0;i<frames;++i){
            aim=advanceAim(aim,aiming,1./hz);
            remaining=std::max(0.,remaining-4./hz);
        }
        return std::pair{easeAim(aim),visualKick(remaining)};
    };
    for(bool target:{false,true})for(int tick:{1,2,3,4,5,8}){
        const auto a=at(30,tick,target,target?0.:1.);
        for(int factor:{2,4}){
            const auto b=at(30*factor,tick*factor,target,target?0.:1.);
            check(std::abs(a.first-b.first)<1e-12 && std::abs(a.second-b.second)<1e-12,
                  "visual transition must agree at 30/60/120 Hz");
        }
    }
    check(advanceAim(0,true,.04)>0 && advanceAim(0,true,.04)<1,"no ADS snap");
    check(advanceAim(1,false,.105)==0,"aim exit reaches hip");
    check(visualKick(1)==1 && visualKick(0)==0,"kick follows seconds and recovers");
    std::cout<<"PASS: "<<cases<<" projected samples; idle worst angular error degrees "<<worstOld*180/Pi<<" -> "<<worstNew*180/Pi<<"; minimum near clearance/body "<<minClearance<<"\n";
}

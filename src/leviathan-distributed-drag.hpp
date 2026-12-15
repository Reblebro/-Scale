#pragma once
#include "leviathan-physics.hpp"

namespace leviathan {
// Reduced-order form drag of a long animal. Spread its existing frontal
// area across wet hull stations instead of multiplying the force or adding a
// second center force. This is not a moving solid-boundary fluid solver.
struct HullDragReport { unsigned wetStations{}; double activeArea{}; Vec impulse{}; };
inline HullDragReport distributedHullDrag(const Swimmer& swimmer,Body& body,LocalWater& water,double dt){
    HullDragReport report;
    if(!body.valid()||!std::isfinite(swimmer.yaw)||!std::isfinite(swimmer.species.length)||
       swimmer.species.length<=0.||!std::isfinite(dt)||dt<=0.||dt>Step)return report;
    const double wet=body.submerged();
    if(wet<=0.||body.area<=0.||body.drag<=0.)return report;
    const double lengthM=swimmer.species.length;
    const Vec axis=swimmer.forward(), side{-axis.z,0,axis.x};
    const double beam=std::sqrt(body.volume/(lengthM*(2.*Pi/3.)));
    if(!std::isfinite(beam))return report;
    constexpr std::array<double,5> along{-.36,-.18,0.,.18,.36};
    constexpr std::array<double,5> fraction{.12,.22,.32,.22,.12};
    for(std::size_t i=0;i<along.size();++i)for(int sign:{-1,1}){
        const Vec station=body.position+axis*(lengthM*along[i])+side*(sign*.65*beam);
        if(station.y>0.)continue;
        auto sample=water.sample(station);
        if(!sample)continue;
        const double area=body.area*wet*fraction[i]*.5;
        ++report.wetStations;
        report.activeArea+=area;
        // Re-read body and local water velocity at each station because
        // neighboring contacts may share water cells.
        const Vec slip=body.velocity-sample->velocity;
        const double speed=length(slip);
        if(!std::isfinite(speed)||speed<1e-10)continue;
        const double inverse=1./body.mass+sample->inverseMass;
        const double impulse=std::min(.5*water.density*body.drag*area*speed*speed*dt,speed/inverse);
        const Vec j=slip*(-impulse/speed);
        if(!finite(j))continue;
        exchangeImpulse(body,water,*sample,j);
        report.impulse+=j;
    }
    return report;
}
inline double stepLongSwimmer(Swimmer& swimmer,LocalWater& water,SwimCommand input,double dt=Step){
    return swimmer.stepWithBodyDrag(water,input,dt,[](const Swimmer& shape,Body& body,LocalWater& w,double t){
        distributedHullDrag(shape,body,w,t);
    });
}
}

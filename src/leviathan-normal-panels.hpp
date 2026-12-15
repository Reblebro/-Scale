#pragma once
#include "leviathan-water-properties.hpp"

namespace leviathan {
// Passive windward normal-resistance closure for oriented wetted panels.
// Cn is an explicit calibrated NORMAL coefficient, not total drag Cd.
// This is not the resolved surface pressure field: no suction, separation,
// added mass, lift or wake pressure recovery. Do not stack with resolved
// pressure or inclusive form drag on the same surface.
struct NormalPanel {
    Vec localOffset{},localNormal{};
    double wettedArea{},normalCoefficient{};
};
struct NormalPanelReport {
    bool accepted{};
    unsigned applied{};
    Vec bodyImpulse{},bodyAngularImpulse{};
    double dissipated{};
};
inline NormalPanelReport applyNormalPanels(RigidSwimBody& body,LocalWater& water,
    double temperature,double salinity,std::span<const NormalPanel> panels,double dt=Step){
    const auto p=nearSurfaceWater(temperature,salinity);
    if(!p||!body.valid()||!std::isfinite(dt)||dt<=0||dt>Step||
       !std::isfinite(water.cellSize)||water.cellSize<=0||!finite(water.origin)||
       water.density!=p->density||
       water.cellMass!=p->density*water.cellSize*water.cellSize*water.cellSize||
       !std::isfinite(water.cellMass)||water.cellMass<=0||panels.size()>128)return {};
    for(Vec v:water.velocity)if(!finite(v))return {};
    auto b=body;auto w=water;
    NormalPanelReport out;
    for(const auto& s:panels){
        const double nl=length(s.localNormal);
        if(!finite(s.localOffset)||!finite(s.localNormal)||!std::isfinite(nl)||nl<=1e-10||
           !std::isfinite(s.wettedArea)||s.wettedArea<0||
           !std::isfinite(s.normalCoefficient)||s.normalCoefficient<0)return {};
        if(s.wettedArea==0||s.normalCoefficient==0)continue;
        const Vec n=unit(scalevr::rotate(b.orientation,s.localNormal/nl));
        const Vec offset=scalevr::rotate(b.orientation,s.localOffset);
        if(!finite(n)||length(n)<.5||!finite(offset))return {};
        const auto sample=w.sample(b.body.position+offset);
        if(!sample||!finite(sample->velocity)||!std::isfinite(sample->inverseMass)||
           sample->inverseMass<=0)return {};
        const double u=dot(b.pointVelocity(offset)-sample->velocity,n);
        if(!std::isfinite(u))return {};
        if(u<=1e-12)continue; // tangential and leeward motion: no windward load
        const Vec lever=cross(offset,n);
        const double inv=1./b.body.mass+sample->inverseMass+dot(lever,b.inverseInertia(lever));
        const double k=.5*p->density*s.wettedArea*s.normalCoefficient;
        if(!std::isfinite(inv)||inv<=0||!std::isfinite(k)||k<0)return {};
        // Frozen direction/effective mass: du/dt = -inv*k*u^2.
        // Exact scalar integration, not a frame-dependent speed multiplier.
        const double x=k*inv*u*dt;
        if(!std::isfinite(x)||x<0)return {};
        const double requested=(u/inv)*(x/(1.+x));
        if(!std::isfinite(requested)||requested<0)return {};
        if(requested==0)continue;
        const auto r=pointImpulse(b,w,offset,n*(-1.),requested,0.);
        if(!std::isfinite(r.impulse)||r.impulse<=0)return {};
        const Vec j=n*(-r.impulse);
        out.bodyImpulse+=j;out.bodyAngularImpulse+=cross(offset,j);
        out.dissipated+=r.impulse*(u-.5*r.impulse*inv);
        ++out.applied;
        if(!b.valid()||!finite(out.bodyImpulse)||!finite(out.bodyAngularImpulse)||
           !std::isfinite(out.dissipated)||out.dissipated<0)return {};
    }
    for(Vec v:w.velocity)if(!finite(v))return {};
    body=b;water=w;out.accepted=true;return out;
}
}

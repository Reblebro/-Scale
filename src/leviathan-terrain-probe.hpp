#pragma once
#include "vr-water-cells.hpp"
#include "leviathan-quest-swim.hpp"
#include "leviathan-face-coupling.hpp"
#include "leviathan-canonical-wet-domain.hpp"
namespace leviathan {
// Experimental terrain-coupled probe. Only wholly wet cells participate.
// All other cells and the outer halo are sealed NUMERICAL barriers, not a
// claim of exact physical walls, free surface, open water or cut-cell flow.
// Uses world coordinates throughout; no changes to the saved terrain.
class TerrainWaterProbe {
public:
    enum class Reject {None,Geometry,Input,Support,Force,Transport,Pressure,Accounting};
    LocalWater water;
    CanonicalWetDomain domain;
    RigidSwimBody probe;
    OceanClock clock;
    scalevr::WetFootprint footprint;
    Reject lastReject=Reject::None;
    double work{},dissipation{},pressureLoss{},peakDivergence{};
    Vec anchorReaction{};
    unsigned wetCells{};
    static constexpr double Radius=.08;
    const FaceMask& blocked()const{return domain.excluded();}
    static std::optional<TerrainWaterProbe> create(const scalevr::LabWorld& world,
            const scalevr::WetFootprint& wet,LocalWater patch){
        TerrainWaterProbe s{patch,{}, {},{},wet};
        const auto g=s.domain.initialize(world,wet,patch);
        if(g.status!=CanonicalWetDomain::Status::Accepted)return {};
        s.wetCells=g.admitted;
        s.probe.body.volume=4.*Pi*Radius*Radius*Radius/3.;
        s.probe.body.mass=patch.density*s.probe.body.volume;
        s.probe.body.area=Pi*Radius*Radius;
        const double I=.4*s.probe.body.mass*Radius*Radius;
        s.probe.inertia={I,I,I};
        for(int y=2;y<10;++y)for(int z=2;z<10;++z)for(int x=2;x<10;++x){
            const Vec p=patch.origin+Vec{x+.5,y+.5,z+.5}*patch.cellSize;
            s.probe.body.position=p;
            if(s.support(world,p,p))return s;
        }
        return {};
    }
    // Locate a small, feasible patch in the existing seeded pool rather
    // than flattening the bed or expanding the water footprint.
    static std::optional<TerrainWaterProbe> seeded(const scalevr::LabWorld& world){
        WaterArea a(world);
        scalevr::WetFootprint wet{WaterArea::MinX,WaterArea::MaxX,WaterArea::MinZ,WaterArea::MaxZ,a.surface};
        for(double y:{-1.75,-2.25,-1.25})for(double z:{-8.75,-7.25,-5.75})for(double x:{-2.75,-1.25,.25}){
            auto s=create(world,wet,LocalWater(.25,{x,a.surface+y,z}));
            if(s)return s;
        }
        return {};
    }
    bool support(const scalevr::LabWorld& world,Vec from,Vec to)const{
        const Vec d{Radius,Radius,Radius};
        const Vec lo{std::min(from.x,to.x),std::min(from.y,to.y),std::min(from.z,to.z)};
        const Vec hi{std::max(from.x,to.x),std::max(from.y,to.y),std::max(from.z,to.z)};
        if(!scalevr::wetClearance(world,footprint,{lo-d,hi+d}).clear())return false;
        // All corners of the swept conservative envelope require actual
        // mask-aware component stencils, not just the body's centre.
        for(unsigned i=0;i<8;++i){
            Vec p{(i&1)?hi.x+d.x:lo.x-d.x,(i&2)?hi.y+d.y:lo.y-d.y,(i&4)?hi.z+d.z:lo.z-d.z};
            if(!FaceCoupling::sample(water,p,blocked()))return false;
        }
        return true;
    }
    OceanClock::Result advance(const scalevr::LabWorld& world,std::chrono::nanoseconds elapsed,Vec command){
        return clock.advance(elapsed,[&](auto,double dt){
            auto fail=[&](Reject r){lastReject=r;return OceanClock::TickDecision::Reject;};
            if(!finite(command)||length(command)>1.)return fail(Reject::Input);
            if(!support(world,probe.body.position,probe.body.position))return fail(Reject::Support);
            auto w=water;auto b=probe;
            const auto start=domain.account(w);
            const Vec p0=start.momentum+b.body.momentum();
            const double e0=start.energy+b.energy();
            double supplied=0,dragLoss=0;
            auto sample=FaceCoupling::sample(w,b.body.position,blocked());
            if(!sample)return fail(Reject::Support);
            Vec slip=b.body.velocity-sample->velocity;
            double speed=length(slip);
            if(speed>1e-10){
                auto drag=FaceCoupling::point(b,w,{},slip*(-1./speed),
                    .5*w.density*b.body.drag*b.body.area*speed*speed*dt,0.,blocked());
                if(!drag.accepted)return fail(Reject::Force);
                dragLoss=drag.dissipated;
            }
            double effort=length(command);
            if(effort>1e-12){
                auto thrust=FaceCoupling::point(b,w,{},command,2.*effort*dt,.5*effort*dt,blocked());
                if(!thrust.accepted)return fail(Reject::Force);
                supplied=thrust.work;
                dragLoss+=thrust.dissipated;
            }
            if(!b.advance(dt)||!support(world,probe.body.position,b.body.position))return fail(Reject::Support);
            // W07/W10 own the canonical mask and both pressure solves.
            // All body and field changes remain staged until this accepts.
            auto field=domain.advance(world,w,dt,.000001,256);
            if(field.status==CanonicalWetDomain::Status::GeometryChanged)return fail(Reject::Geometry);
            if(field.status==CanonicalWetDomain::Status::Transport)return fail(Reject::Transport);
            if(field.status!=CanonicalWetDomain::Status::Accepted)return fail(Reject::Pressure);
            const auto end=domain.account(w);
            Vec anchor=field.wallImpulse*(-1.);
            double loss=field.pressureLoss;
            const auto residual=end.momentum+b.body.momentum()+anchor-p0;
            const double energyEnd=end.energy+b.energy();
            if(!finite(anchor)||!std::isfinite(loss)||loss< -1e-9||
               length(residual)>1e-8||energyEnd>e0+supplied+1e-9||
               !std::isfinite(work+supplied)||!finite(anchorReaction+anchor))
                return fail(Reject::Accounting);
            water=w;probe=b;work+=supplied;dissipation+=dragLoss;
            pressureLoss+=std::max(0.,loss);anchorReaction+=anchor;
            peakDivergence=std::max(peakDivergence,std::max(field.before.after,field.after.after));lastReject=Reject::None;
            return OceanClock::TickDecision::Commit;
        });
    }
};
}

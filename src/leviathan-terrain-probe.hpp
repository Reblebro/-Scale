#pragma once
#include "vr-water-cells.hpp"
#include "leviathan-quest-swim.hpp"
#include "leviathan-face-coupling.hpp"
#include "leviathan-solid-water.hpp"
#include "leviathan-masked-transport.hpp"
namespace leviathan {
// Experimental terrain-coupled probe. Only wholly wet cells participate.
// All other cells and the outer halo are sealed NUMERICAL barriers, not a
// claim of exact physical walls, free surface, open water or cut-cell flow.
// Uses world coordinates throughout; no changes to the saved terrain.
class TerrainWaterProbe {
public:
    enum class Reject {None,Geometry,Input,Support,Force,Transport,Pressure,Accounting};
    LocalWater water;
    FaceMask blocked{};
    RigidSwimBody probe;
    OceanClock clock;
    scalevr::WetFootprint footprint;
    Reject lastReject=Reject::None;
    double work{},dissipation{},pressureLoss{},peakDivergence{};
    Vec anchorReaction{};
    unsigned wetCells{};
    static constexpr double Radius=.08;
    static FaceMask sealed(const scalevr::WaterCellGeometry& g){
        FaceMask m{};
        for(int z=0;z<12;++z)for(int y=0;y<12;++y)for(int x=0;x<12;++x){
            int i=LocalWater::index(x,y,z);
            m[i]=x==0||y==0||z==0||x==11||y==11||z==11||
                g.cells[i]!=scalevr::WaterCellKind::Wet;
        }
        return m;
    }
    static std::optional<TerrainWaterProbe> create(const scalevr::LabWorld& world,
            const scalevr::WetFootprint& wet,LocalWater patch){
        auto g=scalevr::classifyWaterCells(world,wet,patch,{});
        if(!g.valid||!WaterFlow::valid(patch))return {};
        TerrainWaterProbe s{patch,{}, {},{},wet};
        s.blocked=sealed(g);s.wetCells=unsigned(std::count(s.blocked.begin(),s.blocked.end(),false));
        if(!s.wetCells)return {};
        // Fresh isolated experiment only: never discard an existing field.
        for(auto v:patch.velocity)if(v!=Vec{})return {};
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
            if(!FaceCoupling::sample(water,p,blocked))return false;
        }
        return true;
    }
    OceanClock::Result advance(const scalevr::LabWorld& world,std::chrono::nanoseconds elapsed,Vec command){
        auto geometry=scalevr::classifyWaterCells(world,footprint,water,{});
        const bool same=geometry.valid&&sealed(geometry)==blocked;
        return clock.advance(elapsed,[&](auto,double dt){
            auto fail=[&](Reject r){lastReject=r;return OceanClock::TickDecision::Reject;};
            if(!same)return fail(Reject::Geometry);
            if(!finite(command)||length(command)>1.)return fail(Reject::Input);
            if(!support(world,probe.body.position,probe.body.position))return fail(Reject::Support);
            auto w=water;auto b=probe;
            const auto start=MaskedTransport::account(w,blocked,{});
            const Vec p0=start.momentum+b.body.momentum();
            const double e0=start.energy+b.energy();
            double supplied=0,dragLoss=0;
            auto sample=FaceCoupling::sample(w,b.body.position,blocked);
            if(!sample)return fail(Reject::Support);
            Vec slip=b.body.velocity-sample->velocity;
            double speed=length(slip);
            if(speed>1e-10){
                auto drag=FaceCoupling::point(b,w,{},slip*(-1./speed),
                    .5*w.density*b.body.drag*b.body.area*speed*speed*dt,0.,blocked);
                if(!drag.accepted)return fail(Reject::Force);
                dragLoss=drag.dissipated;
            }
            double effort=length(command);
            if(effort>1e-12){
                auto thrust=FaceCoupling::point(b,w,{},command,2.*effort*dt,.5*effort*dt,blocked);
                if(!thrust.accepted)return fail(Reject::Force);
                supplied=thrust.work;
                dragLoss+=thrust.dissipated;
            }
            if(!b.advance(dt)||!support(world,probe.body.position,b.body.position))return fail(Reject::Support);
            // Fixed mask transport first; then enforce stationary-wall
            // pressure using the existing projector. Strict residual is
            // additional to the legacy projector's own acceptance gate.
            auto transport=MaskedTransport::advance(w,blocked,{},dt,.000001);
            if(!transport.accepted)return fail(Reject::Transport);
            auto before=MaskedTransport::account(w,blocked,{});
            SolidWater projector;
            if(!projector.setStationaryMask(blocked))return fail(Reject::Pressure);
            auto pressure=projector.project(w,256,1e-8);
            if(!pressure.accepted||pressure.after>1e-8||pressure.wallError!=0)return fail(Reject::Pressure);
            const auto end=MaskedTransport::account(w,blocked,{});
            Vec anchor=before.momentum-end.momentum;
            double loss=before.energy-end.energy;
            const auto residual=end.momentum+b.body.momentum()+anchor-p0;
            const double energyEnd=end.energy+b.energy();
            if(!finite(anchor)||!std::isfinite(loss)||loss< -1e-9||
               length(residual)>1e-8||energyEnd>e0+supplied+1e-9||
               !std::isfinite(work+supplied)||!finite(anchorReaction+anchor))
                return fail(Reject::Accounting);
            water=w;probe=b;work+=supplied;dissipation+=dragLoss;
            pressureLoss+=std::max(0.,loss);anchorReaction+=anchor;
            peakDivergence=std::max(peakDivergence,pressure.after);lastReject=Reject::None;
            return OceanClock::TickDecision::Commit;
        });
    }
};
}

#pragma once
#include "leviathan-face-tail-loads.hpp"
#include "leviathan-face-coupling.hpp"
#include "leviathan-clock.hpp"
#include "leviathan-quest-swim.hpp"
#include "vr-water-cells.hpp"
#include "leviathan-terrain-water-mask.hpp"
#include "leviathan-stationary-water.hpp"

namespace leviathan {
// Bounded, sealed whole-wet voxel domain in real canonical terrain.
// Mixed/dry and outer shell cells are numerical barriers, not exact solid
// geometry or a free-surface solution. No world edits or mask remap.
// The authorized water surface is fixed for this experimental session.
enum class ReefReject {None,Geometry,Support,Animal,Field,Input};
struct ReefReport {double work{},thrust{},divergence{};};
struct CanonicalReef {
    scalevr::WetFootprint footprint;
    LocalWater water;
    TerrainWaterMask mask;
    SolidWater terrain;
    DynamicTail animal;
    OceanClock clock;
    ReefReport last{};
    ReefReject rejection=ReefReject::None;
    double totalWork{},maxMomentumResidual{},pressureLoss{};
    Vec anchorReaction{};
    std::uint64_t geometryGeneration{},loadGeneration{};
    CanonicalReef(scalevr::WetFootprint wet,LocalWater w,Vec center,TerrainWaterMask m):
        footprint(wet),water(w),mask(m),animal(ReefFish,center){}
    Vec worldOffset()const{return {0,footprint.surface,0};}
    Vec worldCenter()const{return animal.center()+worldOffset();}
    static Box segmentSweep(const RigidSwimBody& a,const RigidSwimBody& b,double len){
        // RigidSwimBody::advance uses a straight COM trajectory. An
        // orientation-independent enclosing sphere covers the entire rotation.
        const double axial=len*.5;
        const double minor=std::sqrt(3*a.body.volume/(4*Pi*axial));
        const double r=std::max({axial,minor,a.body.radius()});
        Box box;
        for(int k=0;k<3;++k){
            box.lo[k]=std::min(a.body.position[k],b.body.position[k])-r;
            box.hi[k]=std::max(a.body.position[k],b.body.position[k])+r;
        }
        return box;
    }
    bool supported(const DynamicTail& before,const DynamicTail& after,
                   const LocalWater& w,const scalevr::LabWorld& world)const{
        const std::array bounds{
            segmentSweep(before.torso,after.torso,ReefFish.length-before.tailLength),
            segmentSweep(before.tail,after.tail,before.tailLength)};
        for(auto b:bounds){
            if(!scalevr::wetClearance(world,footprint,{b.lo+worldOffset(),b.hi+worldOffset()}).clear())return false;
            for(unsigned c=0;c<8;++c){
                const Vec p{c&1?b.hi.x:b.lo.x,c&2?b.hi.y:b.lo.y,c&4?b.hi.z:b.lo.z};
                if(!FaceCoupling::sample(w,p,mask.solid))return false;
            }
        }
        return true;
    }
    bool geometryCurrent(const scalevr::LabWorld& world)const{
        auto current=terrainWaterMask(world,footprint,water,worldOffset());
        return current&&terrainMaskUnchanged(mask,*current);
    }
    static std::optional<CanonicalReef> create(const scalevr::LabWorld& world){
        const WaterArea area(world);
        const scalevr::WetFootprint wet{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
        DynamicTail probe(ReefFish,{});
        auto offsets=segmentSweep(probe.torso,probe.torso,ReefFish.length-probe.tailLength);
        auto t=segmentSweep(probe.tail,probe.tail,probe.tailLength);
        for(int i=0;i<3;++i){offsets.lo[i]=std::min(offsets.lo[i],t.lo[i]);offsets.hi[i]=std::max(offsets.hi[i],t.hi[i]);}
        // Search actual admissible actor clearance first; the field may
        // include dry/solid/mixed cells, but only whole-wet interior cells
        // can participate in the stationary pressure/transport solver.
        for(double h:{.15,.16,.18,.20,.14,.13,.125,.12,.115}){
            const double half=LocalWater::Side*h*.5;
            for(double z=wet.minZ+1;z<=wet.maxZ-1;z+=.25)
                for(double x=wet.minX+1;x<=wet.maxX-1;x+=.25){
                    const auto band=scalevr::wetPlacementBand(world,wet,{x,0,z},offsets,.02);
                    if(!band.valid||!band.available)continue;
                    const Vec c{x,(band.minY+band.maxY)*.5-wet.surface,z};
                    LocalWater w(h,c-Vec{half,half,half-.06});
                    auto m=terrainWaterMask(world,wet,w,{0,wet.surface,0});
                    if(!m||!m->fluid||!m->geometryBlocked)continue;
                    const auto geometry=scalevr::classifyWaterCells(world,wet,w,{0,wet.surface,0});
                    if(!geometry.valid||!geometry.count(scalevr::WaterCellKind::Solid))continue;
                    CanonicalReef scene(wet,w,c,*m);
                    if(!scene.terrain.setStationaryMask(m->solid)||
                       !scene.supported(scene.animal,scene.animal,w,world))continue;
                    scene.geometryGeneration=world.saveGeneration;scene.loadGeneration=world.loadGeneration;
                    return scene;
                }
        }
        return {};
    }
    // Use the accepted W07 wrapper (which delegates to W10 and checks
    // actual kinetic accounting) for both powered and passive impulses.
    struct Loads {
        const FaceMask& solid;
        std::optional<ImpulseReport> thrust(RigidSwimBody& b,LocalWater& w,Vec at,Vec n,double j,double budget)const{
            auto q=FaceCoupling::point(b,w,at,n,j,budget,solid);
            if(!q.accepted)return {};
            return ImpulseReport{length(q.impulse),q.work};
        }
        bool resist(RigidSwimBody& b,LocalWater& w,double len,double dt)const{
            if(b.body.position.y+std::max(len*.5,b.body.radius())>=0)return false;
            auto s=FaceCoupling::sample(w,b.body.position,solid);if(!s)return false;
            const Vec v=b.body.velocity-s->velocity;const double speed=length(v);
            if(!std::isfinite(speed))return false;
            if(speed<1e-10)return true;
            const auto q=FaceCoupling::point(b,w,{},v*(-1/speed),
                .5*w.density*b.body.drag*b.body.area*speed*speed*dt,0.,solid);
            return q.accepted&&q.work==0.;
        }
    };
    ReefReject step(const scalevr::LabWorld& world,TailIntent input,int limit=256){
        if(!std::isfinite(input.effort)||input.effort<0||input.effort>1||
           !std::isfinite(input.bend)||input.bend<-1||input.bend>1)return ReefReject::Input;
        // Canonical edits and reloads invalidate prior admission. A changed
        // but still wholly wet patch may continue; no field reset.
        if((world.saveGeneration!=geometryGeneration||world.loadGeneration!=loadGeneration)&&!geometryCurrent(world))
            return ReefReject::Geometry;
        if(!supported(animal,animal,water,world))return ReefReject::Support;
        auto a=animal;auto w=water;
        const auto before=MaskedTransport::account(w,mask.solid,{});
        const Vec p0=before.momentum+a.momentum();
        const double e0=before.energy+a.energy();
        const auto r=a.stepWithLoads(w,input,Loads{mask.solid});
        if(!r.accepted)return ReefReject::Animal;
        if(!supported(animal,a,w,world))return ReefReject::Support;
        const auto q=advanceStationaryWater(terrain,w,Step,1e-6,limit);
        if(!q.accepted)return ReefReject::Field;
        const auto end=MaskedTransport::account(w,mask.solid,{});
        const double residual=length(end.momentum+a.momentum()+q.anchorImpulse-p0);
        const double work=r.motorWork+r.thrustWork;
        // Static geometry contributes an external reaction, not lost
        // water momentum. Neutral fully submerged segments have zero
        // net hydrostatic impulse; numerical correction work is separate.
        if(!std::isfinite(work)||work<0||!std::isfinite(totalWork+work)||
           !std::isfinite(residual)||residual>1e-8||
           end.energy+a.energy()>e0+work+r.constraintGain+1e-8||
           !finite(anchorReaction+q.anchorImpulse))return ReefReject::Animal;
        for(int i=0;i<LocalWater::Count;++i)for(int c=0;c<3;++c)
            if(!MaskedTransport::freeFace(mask.solid,i,c)&&w.velocity[i][c]!=0.)return ReefReject::Field;
        animal=a;water=w;last={work,r.thrustImpulse,q.final.projection.after};totalWork+=work;
        anchorReaction+=q.anchorImpulse;maxMomentumResidual=std::max(maxMomentumResidual,residual);
        pressureLoss+=std::max(0.,q.energyBefore-q.energyAfter);
        geometryGeneration=world.saveGeneration;loadGeneration=world.loadGeneration;
        return ReefReject::None;
    }
    OceanClock::Result advance(const scalevr::LabWorld& world,std::chrono::nanoseconds elapsed,TailIntent input,int limit=256){
        return clock.advance(elapsed,[&](std::uint64_t,double){
            rejection=step(world,input,limit);
            return rejection==ReefReject::None?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
        });
    }
};
}

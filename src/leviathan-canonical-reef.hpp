#pragma once
#include "leviathan-face-tail-loads.hpp"
#include "leviathan-face-coupling.hpp"
#include "leviathan-clock.hpp"
#include "leviathan-quest-swim.hpp"
#include "vr-water-cells.hpp"

namespace leviathan {
// Bounded interior periodic patch in real canonical terrain. This is not
// a wall-pressure solver: no dry, mixed or solid cells enter the field.
// No world edits, automatic teleport, cut cells or region relocation.
// The authorized water surface is fixed for this experimental session.
enum class ReefReject {None,Geometry,Support,Animal,Field,Input};
struct ReefReport {double work{},thrust{},divergence{};};
struct CanonicalReef {
    scalevr::WetFootprint footprint;
    LocalWater water;
    WaterFlow flow;
    DynamicTail animal;
    OceanClock clock;
    ReefReport last{};
    ReefReject rejection=ReefReject::None;
    double totalWork{};
    std::uint64_t geometryGeneration{},loadGeneration{};
    CanonicalReef(scalevr::WetFootprint wet,LocalWater w,Vec center):
        footprint(wet),water(w),animal(ReefFish,center){}
    Vec worldOffset()const{return {0,footprint.surface,0};}
    Vec worldCenter()const{return animal.center()+worldOffset();}
    static scalevr::Box segmentSweep(const RigidSwimBody& a,const RigidSwimBody& b,double len){
        // RigidSwimBody::advance uses a straight COM trajectory. An
        // orientation-independent enclosing sphere covers the entire rotation.
        const double axial=len*.5;
        const double minor=std::sqrt(3*a.body.volume/(4*Pi*axial));
        const double r=std::max({axial,minor,a.body.radius()});
        scalevr::Box box;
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
                if(!FaceCoupling::sample(w,p))return false;
            }
        }
        return true;
    }
    bool whollyWet(const scalevr::LabWorld& world)const{
        const auto g=scalevr::classifyWaterCells(world,footprint,water,worldOffset());
        return g.valid&&g.count(scalevr::WaterCellKind::Wet)==LocalWater::Count;
    }
    static std::optional<CanonicalReef> create(const scalevr::LabWorld& world){
        const WaterArea area(world);
        const scalevr::WetFootprint wet{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
        // Bounded deterministic search of the existing footprint. Larger
        // valid patches first; the selected extent is reported, not hidden.
        for(double h:{.15,.14,.13,.125,.12,.115,.11,.105,.10}){
            const double half=LocalWater::Side*h*.5;
            for(double z=wet.minZ+1;z<=wet.maxZ-1;z+=.25)
                for(double x=wet.minX+1;x<=wet.maxX-1;x+=.25){
                    const scalevr::Box offsets{{-half,-half,-half},{half,half,half}};
                    const auto band=scalevr::wetPlacementBand(world,wet,{x,0,z},offsets,.02);
                    if(!band.valid||!band.available)continue;
                    const Vec c{x,(band.minY+band.maxY)*.5-wet.surface,z};
                    LocalWater w(h,c-Vec{half,half,half});
                    CanonicalReef scene(wet,w,c+Vec{0,0,-.04});
                    if(!scene.whollyWet(world)||!scene.supported(scene.animal,scene.animal,w,world))continue;
                    scene.geometryGeneration=world.saveGeneration;scene.loadGeneration=world.loadGeneration;
                    return scene;
                }
        }
        return {};
    }
    // Use the accepted W07 wrapper (which delegates to W10 and checks
    // actual kinetic accounting) for both powered and passive impulses.
    struct Loads {
        std::optional<ImpulseReport> thrust(RigidSwimBody& b,LocalWater& w,Vec at,Vec n,double j,double budget)const{
            auto q=FaceCoupling::point(b,w,at,n,j,budget);
            if(!q.accepted)return {};
            return ImpulseReport{length(q.impulse),q.work};
        }
        bool resist(RigidSwimBody& b,LocalWater& w,double len,double dt)const{
            if(b.body.position.y+std::max(len*.5,b.body.radius())>=0)return false;
            auto s=FaceCoupling::sample(w,b.body.position);if(!s)return false;
            const Vec v=b.body.velocity-s->velocity;const double speed=length(v);
            if(!std::isfinite(speed))return false;
            if(speed<1e-10)return true;
            const auto q=FaceCoupling::point(b,w,{},v*(-1/speed),
                .5*w.density*b.body.drag*b.body.area*speed*speed*dt,0.);
            return q.accepted&&q.work==0.;
        }
    };
    ReefReject step(const scalevr::LabWorld& world,TailIntent input,int limit=64){
        if(!std::isfinite(input.effort)||input.effort<0||input.effort>1||
           !std::isfinite(input.bend)||input.bend<-1||input.bend>1)return ReefReject::Input;
        // Canonical edits and reloads invalidate prior admission. A changed
        // but still wholly wet patch may continue; no field reset.
        if((world.saveGeneration!=geometryGeneration||world.loadGeneration!=loadGeneration)&&!whollyWet(world))
            return ReefReject::Geometry;
        if(!supported(animal,animal,water,world))return ReefReject::Support;
        auto a=animal;auto w=water;auto f=flow;
        const auto r=a.stepWithLoads(w,input,Loads{});
        if(!r.accepted)return ReefReject::Animal;
        if(!supported(animal,a,w,world))return ReefReject::Support;
        // The periodic domain is wholly wet but has no modeled physical
        // boundary traction. Do not apply unmasked projection to cut cells.
        const auto q=f.advance(w,Step,.04,16,limit);
        if(!q.accepted||q.advancedSeconds!=Step)return ReefReject::Field;
        const double work=r.motorWork+r.thrustWork;
        if(!std::isfinite(work)||work<0||!std::isfinite(totalWork+work))return ReefReject::Animal;
        animal=a;water=w;flow=f;last={work,r.thrustImpulse,q.after};totalWork+=work;
        geometryGeneration=world.saveGeneration;loadGeneration=world.loadGeneration;
        return ReefReject::None;
    }
    OceanClock::Result advance(const scalevr::LabWorld& world,std::chrono::nanoseconds elapsed,TailIntent input,int limit=64){
        return clock.advance(elapsed,[&](std::uint64_t,double){
            rejection=step(world,input,limit);
            return rejection==ReefReject::None?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
        });
    }
};
}

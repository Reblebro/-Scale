#pragma once
// Shared physical miniature-room adapter for headset and headless runtime.
// Site geometry, collision and scale thresholds are the desktop game's own
// fractal definitions, not a separate collision mesh or teleport destination.
#include "fractal-nested.hpp"
#include "vr-rig.hpp"
#include "vr-terrain.hpp"
namespace scalevr {
inline constexpr std::array<Vec,3> QuestMiniatureLocations{{{1.5,0,-2.},{-2.,0,-3.},{2.5,0,1.}}};
inline Box avatarHull(Vec feet,double size){
    const double r=.24*size;return {feet-Vec{r,0,r},feet+Vec{r,1.5*size,r}};
}
struct FractalResidence {
    std::optional<fractal::Site> parent;
    std::optional<fractal::Nested> child;
    bool parentActive{},childActive{},parentFound{},childFound{};
    fractal::Journal parentJournal,childJournal;
    fractal::Deferred parentDeferred{},childDeferred{};
    unsigned revision{};
    void admit(fractal::Site site){
        parent=std::move(site);child=fractal::nest(*parent);parentActive=childActive=false;
        parentFound=parentJournal.contains(parent->anchor);childFound=child&&childJournal.contains(child->chamber.anchor);
        parentDeferred.reset();childDeferred.reset();++revision;
    }
    void clear(){parent.reset();child.reset();parentActive=childActive=parentFound=childFound=false;parentDeferred.reset();childDeferred.reset();++revision;}
    double minimum(Vec feet)const{
        if(parentActive&&child&&child->near(feet,childActive?fractal::NestedLeave:fractal::NestedEnter))return fractal::NestedSize;
        if(parent&&parent->near(feet,fractal::LeaveRadius))return fractal::RevealSize;
        return .125;
    }
    void refresh(Vec feet,double size){
        const bool p=parent&&fractal::collisionTier(size)&&parent->near(feet,parentActive?fractal::LeaveRadius:fractal::EnterRadius);
        const bool c=p&&child&&fractal::nestedCollisionTier(size)&&child->near(feet,childActive?fractal::NestedLeave:fractal::NestedEnter);
        const auto hull=avatarHull(feet,size);
        auto pd=parentDeferred,cd=childDeferred;
        if(p){const auto occupied=fractal::occupiedParts(*parent,hull,parentFound);pd=parentActive?pd&occupied:occupied;}
        else pd.reset();
        if(c){const auto occupied=fractal::occupiedParts(child->chamber,hull,childFound);cd=childActive?cd&occupied:occupied;}
        else cd.reset();
        if(p!=parentActive||c!=childActive||pd!=parentDeferred||cd!=childDeferred)++revision;
        parentActive=p;childActive=c;parentDeferred=pd;childDeferred=cd;
    }
    bool collision(Vec feet,double size,bool growing=false)const{
        if(!parentActive||!parent)return false;
        const auto hull=avatarHull(feet,size);
        // Growing reintroduces every parent solid, including the carved altar.
        // Never make an overlapping player "safe" by masking that restored host.
        const auto mask=fractal::parentMask(parentDeferred,child,childActive,size);
        if(fractal::overlaps(*parent,hull,parentFound,&mask))return true;
        if(childActive&&child&&fractal::nestedCollisionTier(size)&&
           fractal::overlaps(child->chamber,hull,childFound,&childDeferred))return true;
        if(growing&&childActive&&child&&!fractal::nestedCollisionTier(size)&&child->host.intersects(hull))return true;
        return false;
    }
    double sweep(Vec feet,double size,int axis,double amount)const{
        if(!parentActive||!parent)return amount;
        const auto hull=avatarHull(feet,size);
        const auto mask=fractal::parentMask(parentDeferred,child,childActive,size);
        double d=fractal::sweep(*parent,hull,axis,amount,size,parentFound,&mask);
        if(childActive&&child)d=fractal::sweep(child->chamber,hull,axis,d,size,childFound,&childDeferred);
        return d;
    }
    template<class Visit> void visible(Visit visit)const{
        if(!parentActive||!parent)return;
        const auto mask=fractal::parentMask(parentDeferred,child,childActive,childActive?fractal::NestedSize:fractal::RevealSize);
        for(std::size_t i=0;i<parent->count;++i)if(!mask.test(i)&&fractal::visiblePart(parent->parts[i],parentFound))visit(fractal::global(*parent,parent->parts[i]),parent->parts[i].material);
        if(childActive&&child)for(std::size_t i=0;i<child->chamber.count;++i)if(!childDeferred.test(i)&&fractal::visiblePart(child->chamber.parts[i],childFound))
            visit(fractal::global(child->chamber,child->chamber.parts[i]),child->chamber.parts[i].material);
    }
    struct Contact {double distance{};bool relic{},nested{};};
    std::optional<Contact> rayContact(Vec origin,Vec direction,double reach)const{
        if(!parentActive||!parent||!finite(origin)||!finite(direction)||reach<=0||!std::isfinite(reach))return {};
        direction=unit(direction);if(length(direction)<.5)return {};
        const auto mask=fractal::parentMask(parentDeferred,child,childActive,childActive?fractal::NestedSize:fractal::RevealSize);
        auto p=fractal::ray(*parent,origin,direction,reach,parentFound,&mask);
        auto c=childActive&&child?fractal::ray(child->chamber,origin,direction,reach,childFound,&childDeferred):std::nullopt;
        if(c&&(!p||c->first<p->first))return Contact{c->first,c->second,true};
        if(p)return Contact{p->first,p->second,false};
        return {};
    }
    bool interact(Vec origin,Vec direction,double reach){
        const auto hit=rayContact(origin,direction,reach);if(!hit||!hit->relic)return false;
        if(hit->nested){childFound=true;childJournal.discover(child->chamber.anchor);}
        else {parentFound=true;parentJournal.discover(parent->anchor);}
        ++revision;return true;
    }
    // Highest physical surface under the player that is reachable from the
    // current stance. Roof/terrain value comes from the host runtime.
    double support(Vec feet,double size,double terrain)const{
        double floor=terrain;const double r=.20*size,step=.65*size;
        visible([&](Box b,int){
            if(feet.x+r>b.lo.x&&feet.x-r<b.hi.x&&feet.z+r>b.lo.z&&feet.z-r<b.hi.z&&
               b.hi.y<=feet.y+step)floor=std::max(floor,b.hi.y);
        });
        return floor;
    }
    // Actual model coordinates remain double; only GPU vertex transport is
    // float. Every emitted box is the same authoritative collision body.
    std::vector<TerrainVertex> mesh(Vec origin={})const{
        std::vector<TerrainVertex> out;
        visible([&](Box b,int material){
            const auto lo=b.lo-origin,hi=b.hi-origin;
            const std::array<Vec,8> v{{{lo.x,lo.y,lo.z},{hi.x,lo.y,lo.z},{hi.x,hi.y,lo.z},{lo.x,hi.y,lo.z},
                {lo.x,lo.y,hi.z},{hi.x,lo.y,hi.z},{hi.x,hi.y,hi.z},{lo.x,hi.y,hi.z}}};
            constexpr int face[6][6]={{0,2,1,0,3,2},{4,5,6,4,6,7},{0,1,5,0,5,4},{3,7,6,3,6,2},{0,4,7,0,7,3},{1,2,6,1,6,5}};
            const std::array<float,3> color=material==Quartz?std::array<float,3>{.35f,.92f,.9f}:
                material==Copper?std::array<float,3>{.72f,.40f,.14f}:
                material==Timber?std::array<float,3>{.36f,.21f,.09f}:
                material==Leaves?std::array<float,3>{.18f,.50f,.19f}:std::array<float,3>{.47f,.53f,.55f};
            constexpr float light[]{.72f,.82f,.55f,1.f,.77f,.91f};
            for(unsigned f=0;f<6;++f)for(int i:face[f])out.push_back({float(v[i].x),float(v[i].y),float(v[i].z),
                color[0]*light[f],color[1]*light[f],color[2]*light[f]});
        });return out;
    }
};
inline bool fractalScale(TrackingRig& rig,FractalResidence& world,Vec head,double floor,bool shrink,bool grow){
    if(shrink==grow||!finite(head)||!std::isfinite(floor))return false;
    const auto eye=rig.toWorld({head,{}}).position;Vec feet{eye.x,floor,eye.z};
    const double minimum=world.minimum(feet);
    const double next=shrink?std::max(minimum,rig.scale*.5):std::min(1.,rig.scale*2.);
    if(next==rig.scale||(!grow&&next>=rig.scale)||world.collision(feet,next,grow))return false;
    auto candidate=rig;
    if(!candidate.rescaleBounded(next,head,floor,fractal::NestedSize,1.))return false;
    rig=candidate;world.refresh(feet,rig.scale);return true;
}
// A step is a three-sweep transaction: up within the same locomotion budget,
// horizontal travel, then down onto the actual physical surface.
inline Vec stepHorizontal(const FractalResidence& world,Vec feet,double size,int axis,double distance,double terrain){
    if(axis==1||axis<0||axis>2||!std::isfinite(distance)||!std::isfinite(terrain))return {};
    Vec result{};result[axis]=world.sweep(feet,size,axis,distance);
    if(std::abs(result[axis])+1e-10>=std::abs(distance))return result;
    const double up=world.sweep(feet,size,1,.65*size);
    if(up<=1e-9)return result;
    Vec raised=feet+Vec{0,up,0};
    const double progress=world.sweep(raised,size,axis,distance);
    if(std::abs(progress)<=std::abs(result[axis])+1e-10)return result;
    raised[axis]+=progress;
    const double floor=world.support(raised,size,terrain);
    const double down=world.sweep(raised,size,1,std::max(-up,floor-raised.y));
    if(floor>raised.y+1e-9)return result;
    result[axis]=progress;result.y=up+down;return result;
}
// Gravity integrates once per accepted stereo pair; the actual contact sweep
// stops at real parent/child architecture. No change of the tracked head pose.
inline double settleFeet(const FractalResidence& world,Vec feet,double size,double terrain,double dt,double& velocity){
    if(!std::isfinite(terrain)||!std::isfinite(dt)||dt<=0||size<=0){velocity=0;return 0;}
    dt=std::min(dt,.05);
    const double floor=world.support(feet,size,terrain);
    if(floor>feet.y){
        const auto lift=std::min(floor-feet.y,.65*size);
        if(!world.collision(feet+Vec{0,lift,0},size)){velocity=0;return lift;}
        return 0;
    }
    velocity=std::max(-2.5*size,velocity-9.81*size*dt);
    const double desired=std::max(floor-feet.y,velocity*dt);
    const double allowed=world.sweep(feet,size,1,desired);
    if(allowed>desired+1e-10||feet.y+allowed<=floor+1e-9)velocity=0;
    return allowed;
}
// Each controller sample produces at most one simulation update, never once
// per eye. Thumbstick displacement is in body-scaled world units.
inline Vec locomotion(double x,double y,double yaw,double size,double dt){
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(yaw)||!std::isfinite(size)||!std::isfinite(dt)||size<=0||dt<=0)return {};
    const double len=std::hypot(x,y);if(len<=.18)return {};
    const double strength=std::clamp((len-.18)/.82,0.,1.);
    const Vec local{x/len,0,-y/len};
    return rotate({0,std::sin(yaw*.5),0,std::cos(yaw*.5)},local)*(strength*1.7*size*std::min(dt,.05));
}
}

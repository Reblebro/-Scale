#pragma once
#include "leviathan-swim3d.hpp"
#include "leviathan-human-mesh.hpp"
#include "vr-rig.hpp"
#include "vr-world.hpp"
#include "leviathan-swim-contact.hpp"
#include "leviathan-native-wet.hpp"
#include "leviathan-clock.hpp"
#include "leviathan-face-coupling.hpp"
#include "leviathan-canonical-wet-domain.hpp"

namespace leviathan {
// One bounded sandbox water volume, independent of saves and arena mode.
// Coordinates are metres; water's local Y=0 is the visible surface.
struct WaterArea {
    static constexpr double MinX=-4,MaxX=4,MinZ=-10,MaxZ=-2,EyeOffset=.65;
    double surface{};
    explicit WaterArea(const scalevr::LabWorld& world){
        surface=-1e30;
        for(int z=int(MinZ);z<=int(MaxZ);++z)for(int x=int(MinX);x<=int(MaxX);++x)
            surface=std::max(surface,world.base[(z+scalevr::TerrainRadius)*scalevr::GridStride+x+scalevr::TerrainRadius]);
        surface+=1.35;
    }
    bool inside(Vec p)const{return finite(p)&&p.x>=MinX&&p.x<=MaxX&&p.z>=MinZ&&p.z<=MaxZ;}
    bool immersed(Vec center,bool already)const{return inside(center)&&center.y<surface+(already?.15:-.04);}
    Vec local(Vec p)const{p.y-=surface;return p;}
    Vec world(Vec p)const{p.y+=surface;return p;}
};
struct TrackedPalm {Vec offset,normal,trackingPosition;};
using TrackedPalms=std::array<std::optional<TrackedPalm>,2>;
inline bool validPalm(const TrackedPalm& h){return finite(h.offset)&&finite(h.normal)&&finite(h.trackingPosition)&&length(h.normal)>.5&&length(h.offset)<=1.4;}
inline Vec capped(Vec v,double limit){double n=length(v);return n>limit?v*(limit/n):v;}
inline TrackedPalm boundedPalm(TrackedPalm h,Orientation yaw,size_t i){
    Vec root=scalevr::rotate(yaw,{i?.21:-.21,.42,0});
    h.offset=root+capped(h.offset-root,.57);h.normal=unit(h.normal);return h;
}
// Fit the existing Lab 4 kinematic arm to the measured hand. Only the
// measured displacement drives active propulsion; pose fitting itself never does.
inline Joint3 fitArm(const HumanDimensions& h,size_t i,Vec target,Vec normal){
    const double side=i?1.:-1.;
    Vec root{side*h.shoulderWidth*.5,.42,0};Vec delta=target-root;
    double reach=std::clamp(length(delta),.04,h.upperArm+h.forearm);
    double bend=std::acos(std::clamp((reach*reach-h.upperArm*h.upperArm-h.forearm*h.forearm)/(2*h.upperArm*h.forearm),-1.,1.));
    double spread=std::asin(std::clamp(side*delta.x/reach,0.,1.));
    double swing=std::atan2(-delta.z,-delta.y)-std::atan2(h.forearm*std::sin(bend),h.upperArm+h.forearm*std::cos(bend));
    Joint3 j=anatomical({swing,spread,bend,0},true);
    auto p=paddle(h,i,j);Vec axis=unit(p.limb.end-p.limb.joint);
    Vec alternate=unit(cross(axis,p.normal));
    j.feather=std::clamp(std::atan2(dot(normal,alternate),dot(normal,p.normal)),-Pi/2,Pi/2);
    return j;
}
// Caller owns the body, shared field, accepted tick and rollback. This
// phase applies impulses only: no pose integration, clock, or diffusion.
// Inputs are the bounded palm offsets/normals and mean tracking-space sweep
// already converted to world axes by the tracked input path. Fixed Step SI.
// Hydrostatic loads are external in the reduced-order impulse ledger.
struct TrackedWaterLoads {
    double work{},wetFraction{};
    Vec hydrostaticImpulse{},hydrostaticTorqueImpulse{};
};
inline TrackedWaterLoads applyTrackedWaterLoads(RigidSwimBody& b,LocalWater& water,
    const WaterArea& area,const TrackedPalms& hands,const std::array<Vec,2>& sweep,
    const scalevr::LabWorld* terrain=nullptr){
    TrackedWaterLoads report;
    for(size_t i=0;i<2;++i)if(hands[i]){
        const auto& h=*hands[i];Vec offset=h.offset;
        double fraction=palmImmersion(b.body.position+offset,area.MinX,area.MaxX,area.MinZ,area.MaxZ);
        if(terrain){
            const Vec p=b.body.position+offset;
            const double edge=std::min({p.x-area.MinX,area.MaxX-p.x,p.z-area.MinZ,area.MaxZ-p.z});
            fraction=std::clamp(edge/.05,0.,1.)*canonicalSectionWet(*terrain,area.world(p),.05,area.surface);
        }
        if(fraction<=0)continue;
        double budget=length(sweep[i])>1e-7?Swim3D::Power*Step/2.:0.;
        auto component=[&](Vec axis,double area){
            auto s=water.sample(b.body.position+offset);if(!s)return;
            double speed=dot(b.pointVelocity(offset)+sweep[i]-s->velocity,axis);
            double requested=.5*water.density*1.1*area*speed*speed*fraction*Step;
            auto r=pointImpulse(b,water,offset,axis*(speed>0?-1.:1.),requested,budget);
            budget=std::max(0.,budget-r.work);report.work+=r.work;
        };
        Vec n=unit(h.normal),t=unit(cross(n,{0,1,0}));if(length(t)<.5)t=unit(cross(n,{1,0,0}));
        component(n,.018);component(t,.018*.15);component(unit(cross(n,t)),.018*.15);
    }
    auto wet=immersion(b,water.density,[&](Vec p){return area.inside(p);});
    if(terrain){
        wet={};
        for(auto section:HumanVolume){
            const Vec r=scalevr::rotate(b.orientation,{0,section.y,0});
            const Vec p=b.body.position+r;
            if(!area.inside(p))continue;
            const double displaced=section.fraction*canonicalSectionWet(*terrain,area.world(p),section.radius,area.surface);
            wet.fraction+=displaced;
            wet.torque+=cross(r,{0,water.density*Gravity*b.body.volume*displaced,0});
        }
        wet.fraction=std::clamp(wet.fraction,0.,1.);
    }
    report.wetFraction=wet.fraction;
    // Use distributed displacement for gravity/buoyancy, and scale
    // the existing quadratic drag kernel by the immersed fraction.
    double originalArea=b.body.area;
    const double spherical=b.body.submerged();
    if(spherical>1e-6&&(!terrain||canonicalSectionWet(*terrain,area.world(b.body.position),.05,area.surface)>0.)){
        b.body.area=originalArea*wet.fraction/spherical;
        dragImpulse(b.body,water,Step);
        b.body.area=originalArea;
    }
    const double hydrostaticDelta=Gravity*(water.density*b.body.volume*wet.fraction/b.body.mass-1.)*Step;
    b.body.velocity.y+=hydrostaticDelta;
    report.hydrostaticImpulse={0,b.body.mass*hydrostaticDelta,0};
    report.hydrostaticTorqueImpulse=wet.torque*Step;
    b.angularMomentum+=report.hydrostaticTorqueImpulse;
    return report;
}
// Native and shared scene call the SAME force-only phase; transaction owner
// retains validation and pose advancement. No additional field transport.
inline bool trackedPhysicalTick(Swim3D& swimmer,LocalWater& water,const WaterArea& area,
                                const TrackedPalms& hands,const std::array<Vec,2>& sweep,
                                double& work,double& wetFraction,const scalevr::LabWorld* terrain=nullptr){
    auto& b=swimmer.rigid;
    if(!b.valid()||(terrain&&!water.validMetadata()))return false;
    for(size_t i=0;i<2;++i)
        if(!finite(sweep[i])||length(sweep[i])>3.500000001||(hands[i]&&!validPalm(*hands[i])))return false;
    const auto loads=applyTrackedWaterLoads(b,water,area,hands,sweep,terrain);
    work=loads.work;wetFraction=loads.wetFraction;
    if(!b.advance(Step)||!std::isfinite(work)||!std::isfinite(wetFraction)||
       !finite(loads.hydrostaticImpulse)||!finite(loads.hydrostaticTorqueImpulse))return false;
    return std::all_of(water.velocity.begin(),water.velocity.end(),[](Vec v){return finite(v);});
}
enum class NativeMaskedSwimReject {None,Geometry,Support,Force,Pressure,Accounting};
struct NativeMaskedSwimField {
    CanonicalWetDomain domain;
    LocalWater water{.25,{-2.75,-1.75,-8.75}};
    bool attempted{},active{};
    unsigned ticks{},admittedCells{},unsupportedPalmSamples{},unsupportedBodySamples{},handoffs{};
    double cellSize{},lastWork{},totalWork{},lastWetFraction{},dissipation{},pressureLoss{},peakDivergence{};
    double maxMomentumResidual{};
    Vec anchorReaction{},externalImpulse{},contactReaction{},trackingImpulse{};
    NativeMaskedSwimReject lastReject=NativeMaskedSwimReject::None;

    void reset(){
        domain=CanonicalWetDomain{};
        water=LocalWater(.25,{-2.75,-1.75,-8.75});
        attempted=active=false;ticks=admittedCells=unsupportedPalmSamples=unsupportedBodySamples=handoffs=0;
        cellSize=lastWork=totalWork=lastWetFraction=dissipation=pressureLoss=peakDivergence=maxMomentumResidual=0.;
        anchorReaction=externalImpulse=contactReaction=trackingImpulse=externalAngularImpulse={};
        lastReject=NativeMaskedSwimReject::None;
    }
    bool fits(const WaterArea& area,Vec localCenter,const LocalWater& field)const{
        if(!field.validMetadata())return false;
        const Vec worldOrigin=field.origin+Vec{0,area.surface,0};
        const Vec extent{LocalWater::Side*field.cellSize,LocalWater::Side*field.cellSize,LocalWater::Side*field.cellSize};
        const Box inner{worldOrigin+Vec{field.cellSize,field.cellSize,field.cellSize},
                        worldOrigin+extent-Vec{field.cellSize,field.cellSize,field.cellSize}};
        const Box body=swimBounds(area.world(localCenter));
        for(int a=0;a<3;++a)if(body.lo[a]<inner.lo[a]||body.hi[a]>inner.hi[a])return false;
        return true;
    }
    bool initialize(const scalevr::LabWorld& world,const WaterArea& area,const RigidSwimBody& body){
        if(attempted)return active;
        attempted=true;
        const scalevr::WetFootprint wet{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
        const std::array<double,3> shifts{0.,-.25,.25};
        const std::array<double,3> vertical{.25,0.,-.25};
        for(double h:{.25,.20,.15}){
            const double side=LocalWater::Side*h;
            for(double dy:vertical)for(double dz:shifts)for(double dx:shifts){
                const Vec origin{body.body.position.x-side*.5+dx,
                    body.body.position.y-side*.55+dy,
                    body.body.position.z-side*.5+dz};
                LocalWater candidate(h,origin);
                CanonicalWetDomain candidateDomain;
                const auto admission=candidateDomain.initialize(world,wet,candidate,{0,area.surface,0});
                if(admission.status!=CanonicalWetDomain::Status::Accepted||admission.admitted<32||
                   !fits(area,body.body.position,candidate))continue;
                bool sampled=false;
                for(const auto section:HumanVolume){
                    const Vec offset=scalevr::rotate(body.orientation,{0,section.y,0});
                    const Vec p=body.body.position+offset;
                    if(!area.inside(p))continue;
                    if(canonicalSectionWet(world,area.world(p),section.radius,area.surface)<=0.)continue;
                    if(FaceCoupling::sample(candidate,p,candidateDomain.excluded())){sampled=true;break;}
                }
                if(!sampled)continue;
                water=candidate;domain=candidateDomain;cellSize=h;admittedCells=admission.admitted;
                active=true;lastReject=NativeMaskedSwimReject::None;return true;
            }
        }
        lastReject=NativeMaskedSwimReject::Support;
        return false;
    }
    void deactivate(NativeMaskedSwimReject why){
        if(active){active=false;++handoffs;}
        lastReject=why;
    }
    void recordTrackingImpulse(Vec impulse,Vec angular={}){
        if(!finite(impulse)||!finite(angular))return;
        externalImpulse+=impulse;trackingImpulse+=impulse;externalAngularImpulse+=angular;
    }
    void recordContactImpulse(Vec impulse){
        if(!finite(impulse))return;
        externalImpulse+=impulse;contactReaction=contactReaction-impulse;
    }
    Vec externalAngularImpulse{};

    NativeMaskedSwimReject advance(const scalevr::LabWorld& world,const WaterArea& area,
            RigidSwimBody& body,const TrackedPalms& hands,const std::array<Vec,2>& sweep){
        if(!active){lastReject=NativeMaskedSwimReject::Support;return lastReject;}
        if(!fits(area,body.body.position,water)){lastReject=NativeMaskedSwimReject::Support;return lastReject;}
        lastReject=NativeMaskedSwimReject::None;
        for(const auto& v:sweep)if(!finite(v)||length(v)>3.500000001){lastReject=NativeMaskedSwimReject::Force;return lastReject;}
        auto b=body;auto w=water;
        const auto start=domain.account(w);
        const Vec p0=start.momentum+b.body.momentum();
        const double e0=start.energy+b.energy();
        double powered=0.,lost=0.,wetFraction=0.;
        Immersion wet{};
        std::array<double,HumanVolume.size()> sectionWet{};
        std::array<Vec,HumanVolume.size()> sectionOffset{};
        for(size_t k=0;k<HumanVolume.size();++k){
            const auto section=HumanVolume[k];
            const Vec offset=scalevr::rotate(b.orientation,{0,section.y,0});
            const Vec p=b.body.position+offset;sectionOffset[k]=offset;
            if(!area.inside(p))continue;
            sectionWet[k]=section.fraction*canonicalSectionWet(world,area.world(p),section.radius,area.surface);
            wetFraction+=sectionWet[k];
            wet.torque+=cross(offset,{0,w.density*Gravity*b.body.volume*sectionWet[k],0});
        }
        wetFraction=std::clamp(wetFraction,0.,1.);
        const auto& mask=domain.excluded();
        for(size_t i=0;i<2;++i)if(hands[i]){
            const auto& hand=*hands[i];const Vec offset=hand.offset,p=b.body.position+offset;
            const double edge=std::min({p.x-area.MinX,area.MaxX-p.x,p.z-area.MinZ,area.MaxZ-p.z});
            const double fraction=std::clamp(edge/.05,0.,1.)*
                canonicalSectionWet(world,area.world(p),.05,area.surface);
            if(fraction<=0.)continue;
            if(!FaceCoupling::sample(w,p,mask)){++unsupportedPalmSamples;continue;}
            double budget=length(sweep[i])>1e-7?Swim3D::Power*Step/2.:0.;
            const Vec n=unit(hand.normal);
            Vec tangent=unit(cross(n,{0,1,0}));
            if(length(tangent)<.5)tangent=unit(cross(n,{1,0,0}));
            auto component=[&](Vec axis,double areaSize){
                const auto sample=FaceCoupling::sample(w,p,mask);if(!sample)return false;
                const double speed=dot(b.pointVelocity(offset)+sweep[i]-sample->velocity,axis);
                const double requested=.5*w.density*1.1*areaSize*speed*speed*fraction*Step;
                if(requested<=1e-12)return true;
                const auto q=FaceCoupling::point(b,w,offset,axis*(speed>0.?-1.:1.),requested,budget,mask);
                if(!q.accepted)return false;
                budget=std::max(0.,budget-q.work);powered+=q.work;lost+=q.dissipated;
                return true;
            };
            if(!component(n,.018)||!component(tangent,.018*.15)||
               !component(unit(cross(n,tangent)),.018*.15)){lastReject=NativeMaskedSwimReject::Force;return lastReject;}
        }
        // Distributed passive torso drag uses only admissible staggered
        // stencils. Surface/mixed cells are explicitly unresolved, never
        // renormalized into dry or solid faces.
        for(size_t k=0;k<HumanVolume.size();++k){
            const double fraction=sectionWet[k];if(fraction<=0.)continue;
            const Vec offset=sectionOffset[k],p=b.body.position+offset;
            const auto sample=FaceCoupling::sample(w,p,mask);
            if(!sample){++unsupportedBodySamples;continue;}
            const Vec slip=b.pointVelocity(offset)-sample->velocity;
            const double speed=length(slip);
            if(!std::isfinite(speed)){lastReject=NativeMaskedSwimReject::Force;return lastReject;}
            if(speed<=1e-10)continue;
            const double areaSize=b.body.area*fraction;
            const double requested=.5*w.density*b.body.drag*areaSize*speed*speed*Step;
            if(requested<=1e-12)continue;
            const auto q=FaceCoupling::point(b,w,offset,slip*(-1./speed),requested,0.,mask);
            if(!q.accepted){lastReject=NativeMaskedSwimReject::Force;return lastReject;}
            lost+=q.dissipated;
        }
        // Background hydrostatics remain an explicit external field load;
        // the staggered field handles hand/torso exchange and pressure.
        const double beforeHydro=b.energy();
        const double hydroDelta=Gravity*(w.density*b.body.volume*wetFraction/b.body.mass-1.)*Step;
        b.body.velocity.y+=hydroDelta;
        const Vec hydroImpulse{0,b.body.mass*hydroDelta,0};
        const Vec hydroTorque=wet.torque*Step;
        b.angularMomentum+=hydroTorque;
        const double hydroWork=b.energy()-beforeHydro;
        if(!b.advance(Step)||!fits(area,b.body.position,w)){lastReject=NativeMaskedSwimReject::Support;return lastReject;}
        const auto fluid=domain.advance(world,w,Step,1e-6,256);
        if(fluid.status==CanonicalWetDomain::Status::GeometryChanged){lastReject=NativeMaskedSwimReject::Geometry;return lastReject;}
        if(fluid.status!=CanonicalWetDomain::Status::Accepted||fluid.advancedSeconds!=Step){lastReject=NativeMaskedSwimReject::Pressure;return lastReject;}
        const auto end=domain.account(w);
        const Vec anchor=fluid.wallImpulse*(-1.);
        const Vec residual=end.momentum+b.body.momentum()+anchor-p0-hydroImpulse;
        const double endEnergy=end.energy+b.energy();
        if(!finite(anchor)||!finite(residual)||length(residual)>1e-8||
           length(fluid.momentumResidual)>1e-8||!std::isfinite(hydroWork)||
           !std::isfinite(endEnergy)||endEnergy>e0+powered+hydroWork+1e-8){
            lastReject=NativeMaskedSwimReject::Accounting;return lastReject;
        }
        for(int i=0;i<LocalWater::Count;++i)for(int c=0;c<3;++c)
            if(!MaskedTransport::freeFace(mask,i,c)&&w.velocity[i][c]!=0.)
                return NativeMaskedSwimReject::Accounting;
        body=b;water=w;++ticks;lastWork=powered;totalWork+=powered;lastWetFraction=wetFraction;
        dissipation+=lost;pressureLoss+=std::max(0.,fluid.pressureLoss);
        peakDivergence=std::max(peakDivergence,std::max(fluid.before.after,fluid.after.after));
        maxMomentumResidual=std::max(maxMomentumResidual,length(residual));
        anchorReaction+=anchor;externalImpulse+=hydroImpulse;externalAngularImpulse+=hydroTorque;
        lastReject=NativeMaskedSwimReject::None;
        return NativeMaskedSwimReject::None;
    }
};

struct TrackedSwimmer {
    Swim3D swimmer;
    NativeMaskedSwimField maskedField;
    LocalWater water{1.5,{-9,-15,-15}};
    bool wet=false;
    std::optional<std::int64_t> lastTime;
    TrackedPalms previous{};
    OceanClock clock;
    // Measured capped palm displacement awaiting the next complete tick.
    std::array<Vec,2> pendingSweep{};
    static_assert(Step==OceanClock::Dt);
    unsigned ticks{},dropped{},contacts{},terrainTicks{};
    double work{},wetFraction{};
    void clearSamples(){lastTime.reset();previous={};clock.discardFraction();pendingSweep={};work=0;}
    // Tracking interruptions freeze inertial movement deliberately. Never
    // interpret a reappearing hand or a skipped frame as a stroke.
    void suspend(){
        clearSamples();
        if(maskedField.active){
            maskedField.recordTrackingImpulse(swimmer.rigid.body.momentum()*-1.,swimmer.rigid.angularMomentum*-1.);
        }
        swimmer.rigid.body.velocity={};swimmer.rigid.angularMomentum={};
    }
    void leave(){suspend();wet=false;maskedField.deactivate(NativeMaskedSwimReject::Support);}
    bool syncRegion(const WaterArea& area,Vec center,Orientation yaw,bool enabled,const scalevr::LabWorld* terrain=nullptr){
        bool next=enabled&&area.immersed(center,wet)&&(!terrain||canonicalWaterColumn(*terrain,center,area.surface));
        if(next&&!wet){
            suspend();swimmer=Swim3D{};swimmer.rigid.body.position=area.local(center);
            swimmer.rigid.orientation=yaw;wet=true;
            maskedField.reset();
            if(terrain)maskedField.initialize(*terrain,area,swimmer.rigid);
        }else if(!next&&wet)leave();
        return wet;
    }
    void fit(const TrackedPalms& hands){
        for(size_t i=0;i<2;++i)if(hands[i]){
            auto& h=*hands[i];auto q=swimmer.rigid.orientation;
            swimmer.joints[i]=fitArm(swimmer.dimensions,i,inverseRotate(q,h.offset),inverseRotate(q,h.normal));
        }
    }
    // Use Lab 4's directional paddle and rotational point-impulse kernel,
    // with measured palm sweep in world axes rather than scripted joint deltas.
    bool tick(const WaterArea& area,const TrackedPalms& hands,const std::array<Vec,2>& sweep,const scalevr::LabWorld* terrain=nullptr){
        auto trial=swimmer;
        if(maskedField.active&&terrain){
            const auto rejected=maskedField.advance(*terrain,area,trial.rigid,hands,sweep);
            if(rejected==NativeMaskedSwimReject::None){
                swimmer=trial;work=maskedField.lastWork;wetFraction=maskedField.lastWetFraction;
                ticks=static_cast<unsigned>(clock.ticks()+1);++terrainTicks;fit(hands);return true;
            }
            if(rejected!=NativeMaskedSwimReject::Geometry&&rejected!=NativeMaskedSwimReject::Support)
                return false;
            // The fixed local domain has no moving-mask remap. Preserve its
            // last accepted snapshot and explicitly hand off to the legacy
            // terrain-clipped path rather than reusing a stale mask.
            maskedField.deactivate(rejected);
        }
        auto legacyField=water;double nextWork{},nextWet{};
        if(!trackedPhysicalTick(trial,legacyField,area,hands,sweep,nextWork,nextWet,terrain))return false;
        swimmer=trial;water=legacyField;work=nextWork;wetFraction=nextWet;
        ticks=static_cast<unsigned>(clock.ticks()+1);
        if(terrain)++terrainTicks;
        if(ticks%4==0)water.diffuse(.035);
        fit(hands);return true;
    }
    // Pose samples are time-stamped once per stereo frame. Integrate only
    // complete 120 Hz ticks, linearly interpolating hand locations within
    // each measured interval. No backlog after >50 ms or invalid samples.
    template<class Floor,class Obstacle=NoSwimObstacle>
    Vec frame(const WaterArea& area,Vec center,Orientation yaw,TrackedPalms hands,std::int64_t time,bool enabled,Floor&& floor,Obstacle&& blocked={},const scalevr::LabWorld* terrain=nullptr){
        if(!syncRegion(area,center,yaw,enabled,terrain))return {};
        auto& b=swimmer.rigid;
        b.body.position=area.local(center); // include real room-scale translation
        for(size_t i=0;i<2;++i){
            if(!hands[i]||!validPalm(*hands[i])){
                if(lastTime && time>*lastTime)
                    clock.discardElapsed(std::uint64_t(time)-std::uint64_t(*lastTime));
                suspend();return {};
            }
            hands[i]=boundedPalm(*hands[i],yaw,i);
        }
        if(!lastTime){previous=hands;lastTime=time;fit(hands);return {};}
        // Unsigned subtraction after monotonic validation avoids signed
        // overflow even if the tracking time origin changes dramatically.
        const auto elapsed=time>*lastTime?std::uint64_t(time)-std::uint64_t(*lastTime):0;
        if(!elapsed||elapsed>50'000'000){
            clock.discardElapsed(elapsed);
            ++dropped;suspend();previous=hands;lastTime=time;fit(hands);return {};
        }
        const double dt=double(elapsed)*1e-9;
        std::array<Vec,2> speed{};
        for(size_t i=0;i<2;++i){
            // Real controller translation in tracking space; head motion and
            // virtual origin changes must not manufacture a stroke.
            speed[i]=(hands[i]->trackingPosition-previous[i]->trackingPosition)/dt;
            if(!finite(speed[i])||length(speed[i])>6.){
                clock.discardElapsed(elapsed);
                ++dropped;suspend();previous=hands;lastTime=time;fit(hands);return {};
            }
            speed[i]=capped(speed[i],3.5);
        }
        const auto first=OceanClock::UnitsPerTick-clock.fractionUnits();
        const auto frameUnits=elapsed*OceanClock::Rate;
        std::uint64_t count=0,consumed=0;
        const auto timing=clock.advance(std::chrono::nanoseconds(elapsed),[&](std::uint64_t,double){
            const auto endpoint=first+count*OceanClock::UnitsPerTick;
            const double f=std::clamp(double(endpoint)/double(frameUnits),0.,1.);
            TrackedPalms sample;
            for(size_t i=0;i<2;++i){
                auto a=*previous[i],c=*hands[i];Vec normal=unit(a.normal*(1-f)+c.normal*f);
                if(length(normal)<.5)normal=c.normal;
                sample[i]=TrackedPalm{a.offset*(1-f)+c.offset*f,normal,a.trackingPosition*(1-f)+c.trackingPosition*f};
            }
            // Integer clock endpoints partition this frame's measured motion.
            // Use the tick-mean sweep; do not solve sub-tick fluid motion.
            const auto units=endpoint-consumed;
            std::array<Vec,2> sweep{};
            for(size_t i=0;i<2;++i){
                pendingSweep[i]+=speed[i]*(Step*double(units)/OceanClock::UnitsPerTick);
                sweep[i]=pendingSweep[i]/Step;
            }
            consumed=endpoint;pendingSweep={};
            const Vec before=b.body.position;
            if(!tick(area,sample,sweep,terrain))return OceanClock::TickDecision::Reject;
            const Vec desired=b.body.position;
            const Vec velocityBeforeContact=b.body.velocity;
            b.body.position=area.local(clipSwimMotion(area.world(before),area.world(desired),b.body.velocity,blocked));
            if(length(b.body.position-desired)>1e-7)++contacts;
            // Physical crouching is not an artificial downward movement. If
            // already below our coarse clearance proxy, stop further simulated
            // descent instead of popping the camera upward. Reject a rising bed
            // that would require an abrupt artificial step.
            // The canonical swept obstacle owns bed contact when supplied.
            // Do not subsequently impose a second, incompatible floor proxy.
            if constexpr(!requires { blocked.bedClear(swimBounds(center)); }){
            auto y=terrain?canonicalSwimBed(*terrain,area.world(before),area.world(b.body.position)):
                floor(area.world(b.body.position));
            if(terrain&&!y){
                // Unknown swept terrain: no artificial translation into it.
                b.body.position=before;b.body.velocity={};
            }
            if(y){
                const double minimum=*y-area.surface+.92;
                if(b.body.position.y<minimum){
                    const auto prior=terrain?canonicalSwimBed(*terrain,area.world(before),area.world(before)):std::optional<double>{};
                    if(minimum>before.y+.04&&(!terrain||!prior||*y>*prior+1e-9)){
                        b.body.position.x=before.x;b.body.position.z=before.z;
                        b.body.velocity.x=b.body.velocity.z=0;
                    }
                    b.body.position.y=std::max(b.body.position.y,std::min(before.y,minimum));
                    if(b.body.position.y<=before.y)b.body.velocity.y=std::max(0.,b.body.velocity.y);
                }
            }
            }
            if(maskedField.active)
                maskedField.recordContactImpulse((b.body.velocity-velocityBeforeContact)*b.body.mass);
            ++count;
            const Vec endpointWorld=area.world(b.body.position);
            return area.immersed(endpointWorld,true)&&(!terrain||canonicalWaterColumn(*terrain,endpointWorld,area.surface))?
                OceanClock::TickDecision::Commit:OceanClock::TickDecision::CommitStop;
        });
        // The accepted interval is at most 50ms, hence at most six ticks.
        // A callback may stop at water exit; never retain dropped whole ticks.
        if(timing.rejected){++dropped;clock.discardFraction();pendingSweep={};}
        const auto tail=timing.rejected?0:std::min(frameUnits-consumed,clock.fractionUnits());
        for(size_t i=0;i<2;++i)
            pendingSweep[i]+=speed[i]*(Step*double(tail)/OceanClock::UnitsPerTick);
        previous=hands;lastTime=time;
        Vec delta=area.world(b.body.position)-center;
        if(!finite(delta)){suspend();return {};}
        if(!area.immersed(center+delta,true)||(terrain&&!canonicalWaterColumn(*terrain,center+delta,area.surface)))leave();
        return delta;
    }
};
inline Orientation between(Vec a,Vec b){
    a=unit(a);b=unit(b);double c=std::clamp(dot(a,b),-1.,1.);
    if(c>1-1e-10)return {};
    if(c< -1+1e-10){Vec axis=unit(cross(a,{1,0,0}));if(length(axis)<.5)axis=unit(cross(a,{0,0,1}));return {axis.x,axis.y,axis.z,0};}
    Vec v=cross(a,b);return scalevr::normalized({v.x,v.y,v.z,1+c});
}
// Rigid weights from John's existing mesh. Per-part matrices transform
// rest geometry without rebuilding/uploading the 11,520 triangles per frame.
inline scalevr::Pose proxyPart(const Swim3D& s,Vec center,int bone){
    Orientation local{};Vec rest{},now{};
    if(bone>=4&&bone<16){
        size_t i=size_t((bone-4)/3);int part=(bone-4)%3;
        auto a=limb(s.dimensions,i,{}),b=paddle(s.dimensions,i,s.joints[i]).limb;
        if(part==0){rest=a.root;now=b.root;local=between(a.joint-a.root,b.joint-b.root);}
        else if(part==1){rest=a.joint;now=b.joint;local=between(a.end-a.joint,b.end-b.joint);}
        else{rest=a.end;now=b.end;local=between(a.end-a.joint,b.end-b.joint);}
    }
    auto orientation=multiplyQ(s.rigid.orientation,local);
    return {center+scalevr::rotate(s.rigid.orientation,now)-scalevr::rotate(orientation,rest),orientation};
}
}

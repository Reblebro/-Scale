#pragma once
#include "leviathan-swim3d.hpp"
#include "leviathan-human-mesh.hpp"
#include "vr-rig.hpp"
#include "vr-world.hpp"
#include "leviathan-swim-contact.hpp"
#include "leviathan-native-wet.hpp"
#include "leviathan-cut-face-geometry.hpp"
#include "leviathan-canonical-wet-domain.hpp"
#include "leviathan-palm-wet-admission.hpp"
#include "leviathan-clock.hpp"
#include "leviathan-dynamic-autonomy-stage.hpp"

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
    double work{},wetFraction{},hydrostaticWork{};
    Vec hydrostaticImpulse{},hydrostaticTorqueImpulse{};
    bool accepted{true};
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
    const double beforeHydrostatic=b.energy();
    const double hydrostaticDelta=Gravity*(water.density*b.body.volume*wet.fraction/b.body.mass-1.)*Step;
    b.body.velocity.y+=hydrostaticDelta;
    report.hydrostaticImpulse={0,b.body.mass*hydrostaticDelta,0};
    report.hydrostaticTorqueImpulse=wet.torque*Step;
    b.angularMomentum+=report.hydrostaticTorqueImpulse;
    report.hydrostaticWork=b.energy()-beforeHydrostatic;
    return report;
}
// Same tracked human loads, now coupled to the canonical terrain mask and
// W07 staggered face exchange. A palm without eight supported face samples
// receives no impulse; no blocked face is renormalized or treated as water.
inline TrackedWaterLoads applyTrackedSharedWaterLoads(RigidSwimBody& b,LocalWater& water,
    const WaterArea& area,const TrackedPalms& hands,const std::array<Vec,2>& sweep,
    const scalevr::LabWorld& terrain,const FaceMask& solid,
    const std::array<double,2>* exactPalmWet=nullptr,
    const CutFaceGeometry* cutGeometry=nullptr){
    TrackedWaterLoads report;
    const auto sampleAt=[&](Vec point){
        return cutGeometry?FaceCoupling::sample(water,point,solid,*cutGeometry):
                           FaceCoupling::sample(water,point,solid);
    };
    const auto pointAt=[&](Vec offset,Vec direction,double requested,double budget){
        return cutGeometry?FaceCoupling::point(b,water,offset,direction,requested,budget,solid,*cutGeometry):
                           FaceCoupling::point(b,water,offset,direction,requested,budget,solid);
    };
    for(size_t i=0;i<2;++i)if(hands[i]){
        const Vec offset=hands[i]->offset;
        const Vec p=b.body.position+offset;
        const double edge=std::min({p.x-area.MinX,area.MaxX-p.x,p.z-area.MinZ,area.MaxZ-p.z});
        double fraction=std::clamp(edge/.05,0.,1.)*
            canonicalSectionWet(terrain,area.world(p),.05,area.surface);
        if(exactPalmWet)fraction=std::clamp((*exactPalmWet)[i],0.,1.);
        if(fraction<=0)continue;
        if(!sampleAt(p)){report.accepted=false;return report;}
        double budget=length(sweep[i])>1e-7?Swim3D::Power*Step/2.:0.;
        auto component=[&](Vec axis,double projectedArea){
            const auto sample=sampleAt(p);
            if(!sample){report.accepted=false;return;}
            const double speed=dot(b.pointVelocity(offset)+sweep[i]-sample->velocity,axis);
            const double requested=.5*water.density*1.1*projectedArea*speed*speed*fraction*Step;
            const auto q=pointAt(offset,axis*(speed>0?-1.:1.),requested,budget);
            if(!q.accepted){report.accepted=false;return;}
            budget=std::max(0.,budget-q.work);report.work+=q.work;
        };
        const Vec n=unit(hands[i]->normal);
        Vec t=unit(cross(n,{0,1,0}));if(length(t)<.5)t=unit(cross(n,{1,0,0}));
        component(n,.018);if(!report.accepted)return report;
        component(t,.018*.15);if(!report.accepted)return report;
        component(unit(cross(n,t)),.018*.15);if(!report.accepted)return report;
    }
    Immersion wet;
    for(auto section:HumanVolume){
        const Vec r=scalevr::rotate(b.orientation,{0,section.y,0});
        const Vec p=b.body.position+r;
        if(!area.inside(p))continue;
        const double displaced=section.fraction*canonicalSectionWet(terrain,area.world(p),section.radius,area.surface);
        wet.fraction+=displaced;
        wet.torque+=cross(r,{0,water.density*Gravity*b.body.volume*displaced,0});
    }
    wet.fraction=std::clamp(wet.fraction,0.,1.);
    report.wetFraction=wet.fraction;
    // Passive torso resistance uses the same mask-aware face sample and
    // cannot add kinetic energy. Near a cut-cell boundary it is omitted.
    if(wet.fraction>1e-6){
        const auto sample=sampleAt(b.body.position);
        if(sample){
            const Vec relative=b.body.velocity-sample->velocity;
            const double speed=length(relative);
            if(!std::isfinite(speed)){report.accepted=false;return report;}
            if(speed>1e-10){
                const double requested=.5*water.density*b.body.drag*b.body.area*speed*speed*Step;
                const auto q=pointAt({},relative*(-1./speed),requested,0.);
                if(!q.accepted){report.accepted=false;return report;}
            }
        }
    }
    const double beforeHydrostatic=b.energy();
    const double hydrostaticDelta=Gravity*(water.density*b.body.volume*wet.fraction/b.body.mass-1.)*Step;
    b.body.velocity.y+=hydrostaticDelta;
    report.hydrostaticImpulse={0,b.body.mass*hydrostaticDelta,0};
    report.hydrostaticTorqueImpulse=wet.torque*Step;
    b.angularMomentum+=report.hydrostaticTorqueImpulse;
    report.hydrostaticWork=b.energy()-beforeHydrostatic;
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
// Read-only support certificate for the reduced-order human fluid loads.
// Every wet COM sample along the accepted trajectory must have the complete
// masked three-axis face stencil consumed by the passive torso drag kernel.
struct NativeHumanFaceSupport {
    bool supported{};
    double wetFraction{};
    unsigned sampledPoses{},wetSections{},missingCenters{};
    Vec firstUnsupported{};
};
inline Orientation supportNlerp(Orientation a,Orientation b,double t){
    const double d=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;
    if(d<0.)b={-b.x,-b.y,-b.z,-b.w};
    Orientation q{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,
                  a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t};
    const double n=std::hypot(std::hypot(q.x,q.y),std::hypot(q.z,q.w));
    return n>1e-12&&std::isfinite(n)?Orientation{q.x/n,q.y/n,q.z/n,q.w/n}:a;
}
inline NativeHumanFaceSupport nativeHumanFaceSupport(
    const RigidSwimBody& before,const RigidSwimBody& after,
    const LocalWater& water,const WaterArea& area,const scalevr::LabWorld& world,
    const FaceMask& solid,const CutFaceGeometry* cutGeometry=nullptr){
    NativeHumanFaceSupport out;
    if(!before.valid()||!after.valid()||!WaterFlow::valid(water)||
       !std::isfinite(area.surface)||(cutGeometry&&!cutGeometry->matchesField(water)))return out;
    for(double t:{0.,.5,1.}){
        RigidSwimBody pose=before;
        pose.body.position=before.body.position*(1.-t)+after.body.position*t;
        pose.orientation=supportNlerp(before.orientation,after.orientation,t);
        if(!pose.valid()||!finite(pose.body.position))return out;
        ++out.sampledPoses;
        double wet{};
        for(const auto section:HumanVolume){
            const Vec offset=scalevr::rotate(pose.orientation,{0,section.y,0});
            const Vec p=pose.body.position+offset;
            if(!area.inside(p))continue;
            const double displaced=section.fraction*
                canonicalSectionWet(world,area.world(p),section.radius,area.surface);
            wet+=displaced;if(displaced>1e-8)++out.wetSections;
        }
        out.wetFraction=std::max(out.wetFraction,wet);
        const auto support=cutGeometry?FaceCoupling::sample(water,pose.body.position,solid,*cutGeometry):
                                        FaceCoupling::sample(water,pose.body.position,solid);
        if(wet>1e-6&&!support){
            ++out.missingCenters;
            if(out.firstUnsupported==Vec{})out.firstUnsupported=pose.body.position;
        }
    }
    out.supported=out.missingCenters==0;
    return out;
}
struct TrackedSwimmer {
    Swim3D swimmer;
    LocalWater water{1.5,{-9,-15,-15}};
    // Optional native Quest path: same tracked human, but a fine fixed field
    // whose free face DOFs are admitted by actual canonical terrain.
    CanonicalWetDomain sharedDomain;
    CutFaceGeometry sharedCutGeometry;
    scalevr::WetFootprint sharedFootprint{};
    Vec sharedWorldOffset{};
    std::optional<DynamicTail> autonomousAnimal;
    behavior::Memory autonomyMemory{96.};
    Vec autonomyGoal{0.,-1.,-7.5},autonomySpawn{};
    bool autonomyEnabled{};
    unsigned autonomyTicks{},autonomyRejected{},autonomyDeferredTurns{},autonomyRouteQueries{},autonomyRouteCells{};
    double autonomyLastBend{};
    unsigned autonomyInitialSupportRejects{},autonomyDecisionRejects{},autonomyActuatorRejects{};
    unsigned autonomyPostSupportRejects{},autonomySettlementRejects{};
    double autonomyReservedWork{},autonomyRefundedWork{},autonomyActualWork{},
        autonomyMotorWork{},autonomyThrustWork{};
    bool sharedTerrainRequired{},sharedTerrainReady{},sharedTerrainInvalid{};
    unsigned sharedAdmittedCells{},sharedDomainTicks{};
    unsigned sharedSupportRejects{},sharedSupportMissingCenters{};
    Vec sharedSupportFirstUnsupported{};
    unsigned sharedPalmAdmitted{},sharedPalmGeometryBlocked{},sharedPalmNoImmersion{};
    unsigned sharedPalmStencilRejects{},sharedPalmGeometryChanged{},sharedPalmInvalidRejects{};
    Vec sharedPalmFirstUnsupported{};
    double sharedDomainMilliseconds{};
    bool wet=false;
    std::optional<std::int64_t> lastTime;
    TrackedPalms previous{};
    OceanClock clock;
    // Measured capped palm displacement awaiting the next complete tick.
    std::array<Vec,2> pendingSweep{};
    static_assert(Step==OceanClock::Dt);
    unsigned ticks{},dropped{},contacts{},terrainTicks{};
    double work{},wetFraction{};
    bool enableSharedTerrainWater(const scalevr::LabWorld& world,const WaterArea& area,bool enableAutonomy=false){
        sharedTerrainRequired=true;
        if(sharedTerrainReady||sharedTerrainInvalid||wet||ticks||clock.ticks())return false;
        constexpr double h=.30,phase=.15;
        const double width=LocalWater::Side*h;
        LocalWater candidate(h,{(area.MinX+area.MaxX-width)*.5,phase-width,
                                (area.MinZ+area.MaxZ-width)*.5});
        CanonicalWetDomain domain;
        const scalevr::WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
        const Vec worldOffset{0.,area.surface,0.};
        const auto admission=domain.initialize(world,footprint,candidate,worldOffset);
        if(admission.status!=CanonicalWetDomain::Status::Accepted||admission.admitted<300||
           std::any_of(admission.freeFaces.begin(),admission.freeFaces.end(),[](unsigned n){return n==0;})){
            sharedTerrainInvalid=true;return false;
        }
        if(!domain.maskCache().ready()||domain.watchedPageCount()==0){sharedTerrainInvalid=true;return false;}
        auto cutGeometry=measureCutFaceGeometry(world,footprint,candidate,worldOffset);
        if(!cutGeometry.valid||!cutGeometry.matches(world,footprint,candidate,worldOffset)){
            sharedTerrainInvalid=true;return false;
        }
        unsigned openCutFaces=0;
        for(int axis=0;axis<3;++axis)for(int i=0;i<LocalWater::Count;++i)
            openCutFaces+=cutGeometry.faceOpen(axis,i)?1u:0u;
        if(openCutFaces==0){sharedTerrainInvalid=true;return false;}
        std::optional<DynamicTail> creature;
        Vec selectedGoal{};
        if(enableAutonomy){
            try{
                bool found=false;
                const double width=LocalWater::Side*candidate.cellSize;
                // Search from the center outward. A spawn that only fits its
                // initial heading can become permanently unsteerable when the
                // articulated tail sweeps beyond the local face-sample stencil.
                const std::array<double,7> offsets{{
                    width*.5,width*.5-.30,width*.5+.30,width*.5-.60,
                    width*.5+.60,width*.5-.90,width*.5+.90}};
                for(double y=candidate.origin.y+1.15;y<=-.40&&!found;y+=.15)
                    for(double zOffset:offsets)for(double xOffset:offsets){
                        if(found)break;
                        const double x=candidate.origin.x+xOffset;
                        const double z=candidate.origin.z+zOffset;
                        DynamicTail candidateAnimal(ReefFish,{x,y,z});
                        if(!behavior::orientDynamicTail(candidateAnimal,{0,0,-1})||
                           !behavior::dynamicTailWetSupported(candidateAnimal,candidateAnimal,candidate,
                               domain.excluded(),world,footprint,worldOffset,&cutGeometry))continue;
                        bool lateralSupport=true;
                        for(const Vec heading:std::array<Vec,2>{{{1,0,0},{-1,0,0}}}){
                            auto rotated=candidateAnimal;
                            if(!behavior::orientDynamicTail(rotated,heading)||
                               !behavior::dynamicTailWetSupported(rotated,rotated,candidate,
                                   domain.excluded(),world,footprint,worldOffset,&cutGeometry)){
                                lateralSupport=false;break;
                            }
                        }
                        if(!lateralSupport)continue;
                        behavior::DynamicWetRouteSensor route{world,footprint,candidate,
                            domain.excluded(),candidateAnimal,worldOffset,&cutGeometry};
                        const auto clear=route(candidateAnimal.center(),{0,0,-1},1.25,behavior::Reef.envelopeRadius);
                        if(!clear||*clear<1.0)continue;
                        selectedGoal=candidateAnimal.center()+Vec{0,0,-.8};
                        creature=std::move(candidateAnimal);found=true;
                    }
                if(!found){sharedTerrainInvalid=true;return false;}
            }catch(...){sharedTerrainInvalid=true;return false;}
        }
        water=std::move(candidate);sharedDomain=std::move(domain);
        sharedCutGeometry=std::move(cutGeometry);
        sharedFootprint=footprint;sharedWorldOffset=worldOffset;
        autonomousAnimal=std::move(creature);autonomyEnabled=enableAutonomy;
        autonomyMemory=behavior::Memory{96.};autonomyGoal=enableAutonomy?selectedGoal:Vec{};
        autonomySpawn=autonomousAnimal?autonomousAnimal->center():Vec{};
        autonomyTicks=autonomyRejected=autonomyDeferredTurns=autonomyRouteQueries=autonomyRouteCells=0;
        autonomyReservedWork=autonomyRefundedWork=autonomyActualWork=0.;
        autonomyMotorWork=autonomyThrustWork=autonomyLastBend=0.;
        autonomyInitialSupportRejects=autonomyDecisionRejects=autonomyActuatorRejects=0;
        autonomyPostSupportRejects=autonomySettlementRejects=0;
        sharedAdmittedCells=admission.admitted;sharedTerrainReady=true;return true;
    }
    void clearSamples(){lastTime.reset();previous={};clock.discardFraction();pendingSweep={};work=0;}
    // Tracking interruptions freeze inertial movement deliberately. Never
    // interpret a reappearing hand or a skipped frame as a stroke.
    void suspend(){clearSamples();swimmer.rigid.body.velocity={};swimmer.rigid.angularMomentum={};}
    void leave(){suspend();wet=false;}
    bool syncRegion(const WaterArea& area,Vec center,Orientation yaw,bool enabled,const scalevr::LabWorld* terrain=nullptr){
        bool next=enabled&&area.immersed(center,wet)&&(!terrain||canonicalWaterColumn(*terrain,center,area.surface));
        if(next&&!wet){
            suspend();swimmer=Swim3D{};swimmer.rigid.body.position=area.local(center);
            swimmer.rigid.orientation=yaw;wet=true;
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
        // Native shared-field transaction: palm impulse, body advance,
        // stationary pressure and masked transport commit as one tick.
        if(sharedTerrainRequired){
            if(!sharedTerrainReady||sharedTerrainInvalid||!terrain)return false;
            auto trial=swimmer;auto field=water;
            auto fishTrial=autonomousAnimal;
            behavior::DynamicAutonomyTrial autonomyTrial;
            DynamicTailReport fishReport;
            unsigned routeQueries{},routeCells{};
            const scalevr::WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
            const Vec worldOffset{0.,area.surface,0.};
            if(!sharedCutGeometry.matches(*terrain,sharedFootprint,field,sharedWorldOffset)){
                ++sharedPalmGeometryChanged;sharedTerrainInvalid=true;return false;
            }
            const auto before=sharedDomain.account(field);
            const auto bodyBefore=trial.rigid;
            Vec p0=before.momentum+trial.rigid.body.momentum();
            double e0=before.energy+trial.rigid.energy();
            double totalMass=before.mass+trial.rigid.body.mass;
            if(autonomyEnabled){
                if(!fishTrial||!behavior::dynamicTailWetSupported(*fishTrial,*fishTrial,field,
                    sharedDomain.excluded(),*terrain,footprint,worldOffset,&sharedCutGeometry)){
                    ++autonomyRejected;++autonomyInitialSupportRejects;return false;
                }
                p0+=fishTrial->momentum();e0+=fishTrial->energy();totalMass+=fishTrial->species.mass;
            }
            PalmWetAdmission palmAdmission(*terrain,sharedFootprint,field,sharedDomain,
                                            sharedDomain.maskCache(),sharedWorldOffset);
            TrackedPalms forceHands=hands;
            std::array<double,2> palmWet{};
            for(size_t i=0;i<2;++i)if(hands[i]){
                const Vec end=area.world(trial.rigid.body.position+hands[i]->offset);
                const Vec start=end-sweep[i]*Step;
                const auto admitted=palmAdmission.inspect(start,end);
                switch(admitted.status){
                case PalmWetAdmission::Status::Accepted:
                    palmWet[i]=admitted.wetFraction;++sharedPalmAdmitted;break;
                case PalmWetAdmission::Status::Geometry:
                    forceHands[i].reset();++sharedPalmGeometryBlocked;break;
                case PalmWetAdmission::Status::NoImmersion:
                    forceHands[i].reset();++sharedPalmNoImmersion;break;
                case PalmWetAdmission::Status::GeometryChanged:
                    ++sharedPalmGeometryChanged;sharedTerrainInvalid=true;return false;
                case PalmWetAdmission::Status::Stencil:
                    ++sharedPalmStencilRejects;sharedPalmFirstUnsupported=end;return false;
                case PalmWetAdmission::Status::Invalid:
                    ++sharedPalmInvalidRejects;sharedPalmFirstUnsupported=end;return false;
                }
            }
            auto loads=applyTrackedSharedWaterLoads(trial.rigid,field,area,forceHands,sweep,*terrain,
                sharedDomain.excluded(),&palmWet,&sharedCutGeometry);
            if(!loads.accepted||!trial.rigid.advance(Step))return false;
            if(autonomyEnabled){
                behavior::DynamicWetRouteSensor clearance{*terrain,footprint,field,
                    sharedDomain.excluded(),*fishTrial,worldOffset,&sharedCutGeometry};
                autonomyTrial=behavior::stageDynamicAutonomy(*fishTrial,field,sharedDomain.excluded(),
                    autonomyMemory,sharedDomainTicks+1,autonomyGoal,clearance,behavior::Reef,.5,&sharedCutGeometry);
                routeQueries=clearance.queries;routeCells=clearance.inspectedCells;
                if(!autonomyTrial.valid){++autonomyRejected;++autonomyDecisionRejects;return false;}
                behavior::SharedFaceTailLoads fishLoads{sharedDomain.excluded(),&sharedCutGeometry};
                fishReport=fishTrial->stepWithLoads(field,autonomyTrial.actuator,fishLoads,Step);
                if(!fishReport.accepted){++autonomyRejected;++autonomyActuatorRejects;return false;}
                if(!behavior::dynamicTailWetSupported(*autonomousAnimal,*fishTrial,
                    field,sharedDomain.excluded(),*terrain,footprint,worldOffset,&sharedCutGeometry)){
                    ++autonomyRejected;++autonomyPostSupportRejects;return false;
                }
                if(!behavior::settleDynamicAutonomy(autonomyTrial,fishReport.motorWork+fishReport.thrustWork)){
                    ++autonomyRejected;++autonomySettlementRejects;return false;
                }
            }
            const auto humanSupport=nativeHumanFaceSupport(bodyBefore,trial.rigid,field,area,*terrain,
                                                            sharedDomain.excluded(),&sharedCutGeometry);
            if(!humanSupport.supported){
                ++sharedSupportRejects;sharedSupportMissingCenters=humanSupport.missingCenters;
                sharedSupportFirstUnsupported=humanSupport.firstUnsupported;return false;
            }
            const auto start=std::chrono::steady_clock::now();
            const auto q=sharedDomain.advance(*terrain,field,Step,1e-6,256,192,1e-8);
            sharedDomainMilliseconds+=std::chrono::duration<double,std::milli>(
                std::chrono::steady_clock::now()-start).count();
            if(q.status==CanonicalWetDomain::Status::GeometryChanged){sharedTerrainInvalid=true;return false;}
            if(q.status!=CanonicalWetDomain::Status::Accepted||q.advancedSeconds!=Step)return false;
            const auto after=sharedDomain.account(field);
            const Vec fishMomentum=autonomyEnabled?fishTrial->momentum():Vec{};
            const Vec fishHydrostatic=autonomyEnabled?fishReport.hydrostaticImpulse:Vec{};
            const Vec residual=after.momentum+trial.rigid.body.momentum()+fishMomentum-p0-
                q.wallImpulse-loads.hydrostaticImpulse-fishHydrostatic;
            const double momentumScale=std::sqrt(2.*std::max(0.,e0))*std::sqrt(totalMass);
            const double e1=after.energy+trial.rigid.energy()+
                (autonomyEnabled?fishTrial->energy():0.);
            const double fishEnergyAllowance=autonomyEnabled?
                fishReport.motorWork+fishReport.thrustWork+fishReport.constraintGain+
                std::max(0.,fishReport.hydrostaticWork):0.;
            const double energyLimit=e0+loads.work+std::max(0.,loads.hydrostaticWork)+
                fishEnergyAllowance+1e-8*std::max(1.,e0);
            if(!finite(residual)||!std::isfinite(momentumScale)||
               length(residual)>1e-9*std::max(1.,momentumScale)||
               !std::isfinite(e1)||e1>energyLimit)return false;
            swimmer=trial;water=field;work=loads.work;wetFraction=loads.wetFraction;
            if(autonomyEnabled){
                *autonomousAnimal=std::move(*fishTrial);autonomyMemory=autonomyTrial.memory;
                ++autonomyTicks;if(autonomyTrial.deferredTurn)++autonomyDeferredTurns;
                autonomyReservedWork+=autonomyTrial.reservedWork;
                autonomyRefundedWork+=autonomyTrial.refundedWork;
                autonomyActualWork+=autonomyTrial.actualWork;
                autonomyMotorWork+=fishReport.motorWork;autonomyThrustWork+=fishReport.thrustWork;
                autonomyLastBend=autonomyTrial.actuator.bend;
                autonomyRouteQueries+=routeQueries;autonomyRouteCells+=routeCells;
            }
            ticks=static_cast<unsigned>(clock.ticks()+1);++terrainTicks;++sharedDomainTicks;
            fit(hands);return true;
        }
        // Original reduced-order sandbox path remains available to non-Quest
        // callers; the native app explicitly requires the shared terrain field.
        auto trial=swimmer;auto field=water;
        double nextWork{},nextWet{};
        if(!trackedPhysicalTick(trial,field,area,hands,sweep,nextWork,nextWet,terrain))return false;
        swimmer=trial;water=field;work=nextWork;wetFraction=nextWet;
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
        if(sharedTerrainRequired&&(!sharedTerrainReady||sharedTerrainInvalid)){suspend();return {};}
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
            ++count;
            const Vec endpointWorld=area.world(b.body.position);
            return area.immersed(endpointWorld,true)&&(!terrain||canonicalWaterColumn(*terrain,endpointWorld,area.surface))?
                OceanClock::TickDecision::Commit:OceanClock::TickDecision::CommitStop;
        });
        // The accepted interval is at most 50ms, hence at most six ticks.
        // A callback may stop at water exit; never retain dropped whole ticks.
        if(timing.rejected){++dropped;clock.discardFraction();pendingSweep={};}
        // A changed canonical mask invalidates the active field. Clear
        // tracking history immediately after the rejected callback so the
        // next frame cannot reuse a pre-edit hand sample as a new stroke.
        if(sharedTerrainInvalid){suspend();return {};}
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

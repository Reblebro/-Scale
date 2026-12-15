#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-cut-face-geometry.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>

using namespace leviathan;

static bool sameRigid(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.mass==b.body.mass&&a.body.volume==b.body.volume&&
        a.body.area==b.body.area&&a.body.drag==b.body.drag&&
        a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&
        a.inertia==b.inertia&&a.angularMomentum==b.angularMomentum&&
        a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&
        a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
static bool sameAnimal(const DynamicTail& a,const DynamicTail& b){
    return sameRigid(a.torso,b.torso)&&sameRigid(a.tail,b.tail)&&
        a.phase==b.phase&&a.tailLength==b.tailLength&&a.maxTorque==b.maxTorque;
}
static bool sameWater(const LocalWater& a,const LocalWater& b){
    return a.cellSize==b.cellSize&&a.density==b.density&&a.cellMass==b.cellMass&&
        a.origin==b.origin&&a.velocity==b.velocity;
}
static Vec cutMomentum(const LocalWater& water,const CutFaceGeometry& geometry){
    Vec p{};
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(geometry.faceOpen(a,i))p[a]+=geometry.faceMass(a,i)*water.velocity[i][a];
    return p;
}
static double cutEnergy(const LocalWater& water,const CutFaceGeometry& geometry){
    double e=0.;
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(geometry.faceOpen(a,i)){
            const double v=water.velocity[i][a];
            e+=.5*geometry.faceMass(a,i)*v*v;
        }
    return e;
}
static Vec totalMomentum(const DynamicTail& fish,const LocalWater& water,
                         const CutFaceGeometry& geometry){
    return fish.momentum()+cutMomentum(water,geometry);
}
// Independent MAC angular-momentum witness. The stored velocity component
// is carried by its staggered dual volume, so its momentum arm is the exact
// world-space dualVolumeCentroid, converted back into the actor/water local
// frame. It must not use apertureCentroid, dualBoundaryCentroid or the primal
// face center: those are different geometric measures.
struct DualCentroidAudit {
    unsigned invalid{};
    int firstAxis{-1},firstFace{-1};
    double firstVolume{};
    Vec firstCentroid{},firstLo{},firstHi{};
};
// Independent MAC angular-momentum witness. The stored velocity component
// is carried by its staggered dual volume, so its momentum arm is the exact
// world-space dualVolumeCentroid, converted back into the actor/water local
// frame. It must not use apertureCentroid, dualBoundaryCentroid or the primal
// face center: those are different geometric measures.
static Vec cutAngularMomentum(const LocalWater& water,const CutFaceGeometry& geometry,
        DualCentroidAudit* audit=nullptr,double* minOpenDualVolume=nullptr,
        double* maxCentroidOffset=nullptr){
    assert(geometry.matchesField(water));
    Vec result{};
    const double h=water.cellSize,half=h*.5,tolerance=1e-9*
        std::max({1.,std::abs(water.origin.x),std::abs(water.origin.y),
                     std::abs(water.origin.z),h});
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
        for(int x=0;x<LocalWater::Side;++x){
            const int i=LocalWater::index(x,y,z);
            const Vec cellCenter=water.origin+Vec{x+.5,y+.5,z+.5}*h;
            for(int a=0;a<3;++a){
                if(!geometry.faceOpen(a,i))continue;
                const double mass=geometry.faceMass(a,i);
                const double volume=geometry.dualVolume[a][i];
                assert(mass>0.&&volume>0.);
                if(minOpenDualVolume)*minOpenDualVolume=
                    std::min(*minOpenDualVolume,volume);
                Vec face=cellCenter;face[a]+=.5*h;
                const Vec centroid=geometry.dualVolumeCentroid[a][i];
                const Vec localCentroid=centroid-geometry.waterToWorld;
                const Vec lo=face-Vec{half,half,half},hi=face+Vec{half,half,half};
                const bool inside=finite(centroid)&&
                    localCentroid.x>=lo.x-tolerance&&localCentroid.x<=hi.x+tolerance&&
                    localCentroid.y>=lo.y-tolerance&&localCentroid.y<=hi.y+tolerance&&
                    localCentroid.z>=lo.z-tolerance&&localCentroid.z<=hi.z+tolerance;
                if(!inside){
                    if(audit){
                        if(audit->invalid==0){
                            audit->firstAxis=a;audit->firstFace=i;audit->firstVolume=volume;
                            audit->firstCentroid=centroid;audit->firstLo=lo;audit->firstHi=hi;
                        }
                        ++audit->invalid;
                    }
                    continue;
                }
                if(maxCentroidOffset)*maxCentroidOffset=
                    std::max(*maxCentroidOffset,length(localCentroid-face));
                Vec momentum{};momentum[a]=mass*water.velocity[i][a];
                result+=cross(localCentroid,momentum);
            }
        }
    return result;
}
static Vec totalAngularMomentum(const DynamicTail& fish,const LocalWater& water,
        const CutFaceGeometry& geometry,DualCentroidAudit* audit=nullptr,
        double* minOpenDualVolume=nullptr,double* maxCentroidOffset=nullptr){
    return fish.angularMomentum()+cutAngularMomentum(
        water,geometry,audit,minOpenDualVolume,maxCentroidOffset);
}
static Vec hydrostaticExternalAngularImpulse(const DynamicTail& fish,
        const LocalWater& water,double dt){
    auto torque=[&](const RigidSwimBody& body){
        const double impulseY=Gravity*(water.density*body.body.volume*
            body.body.submerged()-body.body.mass)*dt;
        return cross(body.body.position,Vec{0.,impulseY,0.});
    };
    return torque(fish.torso)+torque(fish.tail);
}
static Vec rigidAngularAboutOrigin(const RigidSwimBody& body){
    return body.angularMomentum+cross(body.body.position,body.body.velocity*body.body.mass);
}
template<class Sample>
static Vec predictedCentroidTorqueResidual(const Sample& sample,Vec point,Vec impulse,
        const CutFaceGeometry& geometry){
    Vec result{};
    for(int a=0;a<3;++a){
        Vec weightedCentroid{};double sum=0.;
        for(int k=0;k<8;++k){
            const double weight=sample.weight[a][k];
            if(weight==0.)continue;
            const int id=sample.id[a][k];
            weightedCentroid+=(geometry.dualVolumeCentroid[a][id]-geometry.waterToWorld)*weight;
            sum+=weight;
        }
        assert(std::abs(sum-1.)<1e-12);
        Vec axis{};if(a==0)axis.x=1.;else if(a==1)axis.y=1.;else axis.z=1.;
        result+=cross(point-weightedCentroid,axis)*impulse[a];
    }
    return result;
}
// Diagnostic wrapper around the production adapter. It attributes the exact
// dual-centroid angular change to thrust versus passive drag without changing
// the production impulses, weights, mass model or acceptance decision.
struct AngularAuditTailLoads {
    behavior::SharedFaceTailLoads delegate;
    const CutFaceGeometry& geometry;
    mutable Vec thrustAngularDelta{},resistAngularDelta{};
    mutable Vec thrustCentroidPrediction{},resistCentroidPrediction{};
    mutable unsigned thrustCalls{},resistCalls{};
    std::optional<ImpulseReport> thrust(RigidSwimBody& body,LocalWater& water,
        Vec at,Vec direction,double requested,double budget)const{
        const Vec point=body.body.position+at;
        const auto sample=FaceCoupling::sample(water,point,delegate.solid,geometry);
        assert(sample);
        const Vec oldVelocity=body.body.velocity;
        DualCentroidAudit beforeAudit{},afterAudit{};
        const Vec before=rigidAngularAboutOrigin(body)+
            cutAngularMomentum(water,geometry,&beforeAudit);
        assert(beforeAudit.invalid==0);
        ++thrustCalls;
        auto result=delegate.thrust(body,water,at,direction,requested,budget);
        const Vec after=rigidAngularAboutOrigin(body)+
            cutAngularMomentum(water,geometry,&afterAudit);
        assert(afterAudit.invalid==0);
        if(result){
            const Vec impulse=(body.body.velocity-oldVelocity)*body.body.mass;
            thrustAngularDelta+=after-before;
            thrustCentroidPrediction+=predictedCentroidTorqueResidual(
                *sample,point,impulse,geometry);
        }
        return result;
    }
    bool resist(RigidSwimBody& body,LocalWater& water,double lengthMetres,double dt)const{
        const Vec point=body.body.position;
        const auto sample=FaceCoupling::sample(water,point,delegate.solid,geometry);
        assert(sample);
        const Vec oldVelocity=body.body.velocity;
        DualCentroidAudit beforeAudit{},afterAudit{};
        const Vec before=rigidAngularAboutOrigin(body)+
            cutAngularMomentum(water,geometry,&beforeAudit);
        assert(beforeAudit.invalid==0);
        ++resistCalls;
        const bool accepted=delegate.resist(body,water,lengthMetres,dt);
        const Vec after=rigidAngularAboutOrigin(body)+
            cutAngularMomentum(water,geometry,&afterAudit);
        assert(afterAudit.invalid==0);
        if(accepted){
            const Vec impulse=(body.body.velocity-oldVelocity)*body.body.mass;
            resistAngularDelta+=after-before;
            resistCentroidPrediction+=predictedCentroidTorqueResidual(
                *sample,point,impulse,geometry);
        }
        return accepted;
    }
};

// Fault-injection wrapper only. All actual impulses still go through the
// production SharedFaceTailLoads and FaceCoupling implementation.
struct LateRejectCutFaceLoads {
    behavior::SharedFaceTailLoads delegate;
    const std::array<Vec,LocalWater::Count>& initialVelocity;
    mutable unsigned thrustCalls{},resistCalls{};
    mutable bool firstResistChanged{},sawPartialMutation{};

    std::optional<ImpulseReport> thrust(RigidSwimBody& body,LocalWater& water,
        Vec at,Vec direction,double requested,double budget)const{
        ++thrustCalls;
        return delegate.thrust(body,water,at,direction,requested,budget);
    }
    bool resist(RigidSwimBody& body,LocalWater& water,double lengthMetres,double dt)const{
        ++resistCalls;
        if(resistCalls==2){
            sawPartialMutation=water.velocity!=initialVelocity;
            return false;
        }
        const auto before=water.velocity;
        const bool accepted=delegate.resist(body,water,lengthMetres,dt);
        firstResistChanged=accepted&&water.velocity!=before;
        sawPartialMutation=water.velocity!=initialVelocity;
        return accepted;
    }
};
struct ObserveTailLoad {
    behavior::SharedFaceTailLoads delegate;
    mutable unsigned resistCalls{};
    mutable bool tailLoadChanged{};

    std::optional<ImpulseReport> thrust(RigidSwimBody& body,LocalWater& water,
        Vec at,Vec direction,double requested,double budget)const{
        return delegate.thrust(body,water,at,direction,requested,budget);
    }
    bool resist(RigidSwimBody& body,LocalWater& water,double lengthMetres,double dt)const{
        ++resistCalls;
        const auto before=water.velocity;
        const bool accepted=delegate.resist(body,water,lengthMetres,dt);
        if(resistCalls==2)tailLoadChanged=accepted&&water.velocity!=before;
        return accepted;
    }
};

int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    scalevr::LabWorld world(true);
    world.base.fill(-2.);
    const WaterArea area(world);
    const scalevr::WetFootprint footprint{
        area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const Vec worldOffset{0.,area.surface,0.};
    assert(std::abs(worldOffset.y)>1e-9);
    constexpr double h=.30,phase=.15;
    const double width=LocalWater::Side*h;
    LocalWater water(h,{(area.MinX+area.MaxX-width)*.5,phase-width,
                        (area.MinZ+area.MaxZ-width)*.5});
    const auto geometry=measureCutFaceGeometry(world,footprint,water,worldOffset);
    assert(geometry.valid&&geometry.matches(world,footprint,water,worldOffset));
    assert(geometry.wetCells>0&&geometry.partialCells>0&&geometry.partialFaces>0);
    const FaceMask zeroVolume=geometry.zeroVolumeCells();

    // The actor is wholly submerged and terrain-clear, but its interpolation
    // stencil reaches the partial free-surface row. This forces real dual masses.
    DynamicTail fish(ReefFish,{0.,-.27,-6.});
    assert(behavior::orientDynamicTail(fish,{0,0,-1}));
    assert(fish.torso.body.position.y+fish.torso.body.radius()<0.);
    assert(fish.tail.body.position.y+fish.tail.body.radius()<0.);
    assert(behavior::dynamicTailWetSupported(fish,fish,water,zeroVolume,
        world,footprint,worldOffset,&geometry));
    const auto torsoStencil=FaceCoupling::sample(
        water,fish.torso.body.position,zeroVolume,geometry);
    assert(torsoStencil);
    bool variableMassStencil=false;
    for(int a=0;a<3;++a)for(int k=0;k<8;++k)
        if(torsoStencil->weight[a][k]>0.&&
           geometry.faceMass(a,torsoStencil->id[a][k])<water.cellMass*(1.-1e-10))
            variableMassStencil=true;
    assert(variableMassStencil);

    fish.torso.body.velocity={.05,0,0};
    fish.tail.body.velocity={.05,0,0};
    const TailIntent intent{.08,.15};
    const auto originalFish=fish;
    const auto originalWater=water;
    const behavior::SharedFaceTailLoads baseLoads{zeroVolume,&geometry};
    const AngularAuditTailLoads loads{baseLoads,geometry};

    // Exercise the exact production load adapter used by TrackedSwimmer::tick.
    auto expectedFish=fish;
    auto expectedWater=water;
    const Vec p0=totalMomentum(expectedFish,expectedWater,geometry);
    double minOpenDualVolume=std::numeric_limits<double>::infinity(),maxCentroidOffset=0.;
    DualCentroidAudit initialCentroidAudit{},finalCentroidAudit{};
    const Vec l0=totalAngularMomentum(expectedFish,expectedWater,geometry,
        &initialCentroidAudit,&minOpenDualVolume,&maxCentroidOffset);
    const double e0=expectedFish.energy()+cutEnergy(expectedWater,geometry);
    const auto expected=expectedFish.stepWithLoads(expectedWater,intent,loads,Step);
    assert(expected.accepted&&expected.sweeps>0&&expected.motorWork>0.);
    assert(expectedWater.velocity!=water.velocity);
    assert(geometry.matches(world,footprint,expectedWater,worldOffset));
    assert(behavior::dynamicTailWetSupported(fish,expectedFish,expectedWater,zeroVolume,
        world,footprint,worldOffset,&geometry));
    const Vec p1=totalMomentum(expectedFish,expectedWater,geometry);
    const Vec l1=totalAngularMomentum(expectedFish,expectedWater,geometry,&finalCentroidAudit);
    const double e1=expectedFish.energy()+cutEnergy(expectedWater,geometry);
    const double allowedWork=expected.motorWork+expected.thrustWork+
        expected.constraintGain+std::max(0.,expected.hydrostaticWork);
    const double momentumError=length(p1-p0);
    const Vec angularResidual=l1-l0;
    const double angularError=length(angularResidual);
    const Vec hydrostaticExternalTorque=hydrostaticExternalAngularImpulse(
        originalFish,originalWater,Step);
    const Vec couplingAngularResidual=angularResidual-hydrostaticExternalTorque;
    const double couplingAngularError=length(couplingAngularResidual);
    const Vec measuredLoadAngularResidual=loads.thrustAngularDelta+loads.resistAngularDelta;
    const Vec predictedLoadAngularResidual=loads.thrustCentroidPrediction+
        loads.resistCentroidPrediction;
    const double loadTickAccountingError=length(
        measuredLoadAngularResidual-couplingAngularResidual);
    const double centroidPredictionError=length(
        measuredLoadAngularResidual-predictedLoadAngularResidual);
    assert(loadTickAccountingError<1e-9);
    assert(centroidPredictionError<1e-9);
    const double energyExcess=e1-e0-allowedWork;
    assert(momentumError<1e-8);
    assert(std::isfinite(angularError)); // Exact dual-volume first moment.
    assert(energyExcess<=1e-8*std::max(1.,e0));

    // Reject after the fin exchange and first segment's passive drag have
    // modified the trial. Neither the actor nor any variable-mass face commits.
    auto rejectedFish=originalFish;
    auto rejectedWater=originalWater;
    LateRejectCutFaceLoads fail{baseLoads,originalWater.velocity};
    const auto rejected=rejectedFish.stepWithLoads(rejectedWater,intent,fail,Step);
    assert(!rejected.accepted&&fail.thrustCalls==1&&fail.resistCalls==2);
    assert(fail.firstResistChanged&&fail.sawPartialMutation);
    assert(sameAnimal(rejectedFish,originalFish)&&sameWater(rejectedWater,originalWater));
    const auto retry=rejectedFish.stepWithLoads(rejectedWater,intent,baseLoads,Step);
    assert(retry.accepted&&sameAnimal(rejectedFish,expectedFish)&&
        sameWater(rejectedWater,expectedWater));

    // Force the actual second HingeSolve to exhaust its bounded anchor budget.
    // A localized, deliberately extreme current is fault injection, not a
    // physical-flow benchmark. The torso stencil sees still water; only the
    // tail's non-overlapping positive-weight x faces see the strong current.
    auto violentWater=originalWater;
    const auto originalTorsoSample=FaceCoupling::sample(
        violentWater,originalFish.torso.body.position,zeroVolume,geometry);
    const auto originalTailSample=FaceCoupling::sample(
        violentWater,originalFish.tail.body.position,zeroVolume,geometry);
    assert(originalTorsoSample&&originalTailSample);
    std::array<bool,LocalWater::Count> torsoXFaces{};
    for(int k=0;k<8;++k)if(originalTorsoSample->weight[0][k]>0.)
        torsoXFaces[originalTorsoSample->id[0][k]]=true;
    unsigned seededTailFaces=0;
    for(int k=0;k<8;++k)if(originalTailSample->weight[0][k]>0.){
        const int id=originalTailSample->id[0][k];
        if(torsoXFaces[id]||!geometry.faceOpen(0,id))continue;
        violentWater.velocity[id].x=250.;
        ++seededTailFaces;
    }
    assert(seededTailFaces>0);
    const auto highTailSample=FaceCoupling::sample(
        violentWater,originalFish.tail.body.position,zeroVolume,geometry);
    const auto stillTorsoSample=FaceCoupling::sample(
        violentWater,originalFish.torso.body.position,zeroVolume,geometry);
    assert(highTailSample&&stillTorsoSample&&highTailSample->velocity.x>100.);
    assert(std::abs(stillTorsoSample->velocity.x)<1e-12);
    const auto violentBefore=violentWater;
    auto jointRejectedFish=originalFish;
    ObserveTailLoad observe{baseLoads};
    const auto jointRejected=jointRejectedFish.stepWithLoads(
        violentWater,{0.,0.},observe,Step);
    assert(!jointRejected.accepted&&observe.resistCalls==2&&observe.tailLoadChanged);
    assert(jointRejected.sweeps>1||jointRejected.anchorImpulse>0.);
    assert(sameAnimal(jointRejectedFish,originalFish));
    assert(sameWater(violentWater,violentBefore));
    // Remove only the injected extreme current, then retry from the exact
    // rolled-back actor state. The accepted result must match the clean run.
    violentWater=originalWater;
    const auto hingeRetry=jointRejectedFish.stepWithLoads(
        violentWater,intent,baseLoads,Step);
    assert(hingeRetry.accepted&&sameAnimal(jointRejectedFish,expectedFish)&&
        sameWater(violentWater,expectedWater));

    // Interior control fixture: same articulated solver and same generated
    // geometry, but every positive-weight face in the actor's stencils must
    // retain the full dual mass. This protects the full-cell fallback while
    // the near-surface fixture above exercises partial dual masses.
    DynamicTail interiorFish(ReefFish,{0.,-.75,-6.});
    assert(behavior::orientDynamicTail(interiorFish,{0,0,-1}));
    assert(behavior::dynamicTailWetSupported(interiorFish,interiorFish,water,zeroVolume,
        world,footprint,worldOffset,&geometry));
    const Vec interiorFin=interiorFish.tail.body.position+
        scalevr::rotate(interiorFish.tail.orientation,{0,0,interiorFish.tailLength*.5});
    const auto interiorTorsoSample=FaceCoupling::sample(
        water,interiorFish.torso.body.position,zeroVolume,geometry);
    const auto interiorTailSample=FaceCoupling::sample(
        water,interiorFish.tail.body.position,zeroVolume,geometry);
    const auto interiorFinSample=FaceCoupling::sample(
        water,interiorFin,zeroVolume,geometry);
    assert(interiorTorsoSample&&interiorTailSample&&interiorFinSample);
    unsigned interiorFullMassDofs=0;
    for(const auto* sample:{&*interiorTorsoSample,&*interiorTailSample,&*interiorFinSample})
        for(int a=0;a<3;++a)for(int k=0;k<8;++k)if(sample->weight[a][k]>0.){
            const int id=sample->id[a][k];
            assert(geometry.faceOpen(a,id));
            assert(geometry.faceMass(a,id)>=water.cellMass*(1.-1e-10));
            ++interiorFullMassDofs;
        }
    assert(interiorFullMassDofs>0);

    interiorFish.torso.body.velocity={.05,0,0};
    interiorFish.tail.body.velocity={.05,0,0};
    const auto interiorOriginalFish=interiorFish;
    const auto interiorOriginalWater=water;
    auto interiorExpectedFish=interiorFish;
    auto interiorExpectedWater=water;
    const Vec interiorP0=totalMomentum(interiorExpectedFish,interiorExpectedWater,geometry);
    const Vec interiorL0=totalAngularMomentum(interiorExpectedFish,interiorExpectedWater,geometry);
    const double interiorE0=interiorExpectedFish.energy()+cutEnergy(interiorExpectedWater,geometry);
    const auto interiorExpected=interiorExpectedFish.stepWithLoads(
        interiorExpectedWater,intent,baseLoads,Step);
    assert(interiorExpected.accepted&&interiorExpected.sweeps>0&&interiorExpected.motorWork>0.);
    assert(interiorExpectedWater.velocity!=water.velocity);
    assert(geometry.matches(world,footprint,interiorExpectedWater,worldOffset));
    assert(behavior::dynamicTailWetSupported(interiorOriginalFish,interiorExpectedFish,
        interiorExpectedWater,zeroVolume,world,footprint,worldOffset,&geometry));
    const Vec interiorP1=totalMomentum(interiorExpectedFish,interiorExpectedWater,geometry);
    const Vec interiorL1=totalAngularMomentum(interiorExpectedFish,interiorExpectedWater,geometry);
    const double interiorE1=interiorExpectedFish.energy()+cutEnergy(interiorExpectedWater,geometry);
    const double interiorAllowedWork=interiorExpected.motorWork+interiorExpected.thrustWork+
        interiorExpected.constraintGain+std::max(0.,interiorExpected.hydrostaticWork);
    const double interiorMomentumError=length(interiorP1-interiorP0);
    const double interiorAngularError=length(interiorL1-interiorL0);
    const double interiorEnergyExcess=interiorE1-interiorE0-interiorAllowedWork;
    assert(interiorMomentumError<1e-8);
    assert(interiorAngularError<1e-7);
    assert(interiorEnergyExcess<=1e-8*std::max(1.,interiorE0));

    // The interior actor also has to recover exactly after a late second-
    // segment load rejection, not merely pass the near-surface stress case.
    auto interiorRejectedFish=interiorOriginalFish;
    auto interiorRejectedWater=interiorOriginalWater;
    LateRejectCutFaceLoads interiorFail{baseLoads,interiorOriginalWater.velocity};
    const auto interiorRejected=interiorRejectedFish.stepWithLoads(
        interiorRejectedWater,intent,interiorFail,Step);
    assert(!interiorRejected.accepted&&interiorFail.thrustCalls==1&&
        interiorFail.resistCalls==2&&interiorFail.firstResistChanged&&
        interiorFail.sawPartialMutation);
    assert(sameAnimal(interiorRejectedFish,interiorOriginalFish));
    assert(sameWater(interiorRejectedWater,interiorOriginalWater));
    const auto interiorRetry=interiorRejectedFish.stepWithLoads(
        interiorRejectedWater,intent,baseLoads,Step);
    assert(interiorRetry.accepted&&sameAnimal(interiorRejectedFish,interiorExpectedFish)&&
        sameWater(interiorRejectedWater,interiorExpectedWater));

    // Repeat the real bounded second-HingeSolve failure in the interior
    // full-mass control, using the same DynamicTail and the same production
    // adapter. Only the tail's non-overlapping x-face stencil is fault-seeded.
    auto interiorViolentWater=interiorOriginalWater;
    const auto interiorHingeTorsoSample=FaceCoupling::sample(
        interiorViolentWater,interiorOriginalFish.torso.body.position,zeroVolume,geometry);
    const auto interiorHingeTailSample=FaceCoupling::sample(
        interiorViolentWater,interiorOriginalFish.tail.body.position,zeroVolume,geometry);
    assert(interiorHingeTorsoSample&&interiorHingeTailSample);
    std::array<bool,LocalWater::Count> interiorTorsoXFaces{};
    for(int k=0;k<8;++k)if(interiorHingeTorsoSample->weight[0][k]>0.)
        interiorTorsoXFaces[interiorHingeTorsoSample->id[0][k]]=true;
    unsigned interiorSeededTailFaces=0;
    for(int k=0;k<8;++k)if(interiorHingeTailSample->weight[0][k]>0.){
        const int id=interiorHingeTailSample->id[0][k];
        if(interiorTorsoXFaces[id]||!geometry.faceOpen(0,id))continue;
        interiorViolentWater.velocity[id].x=250.;
        ++interiorSeededTailFaces;
    }
    assert(interiorSeededTailFaces>0);
    const auto interiorHighTailSample=FaceCoupling::sample(
        interiorViolentWater,interiorOriginalFish.tail.body.position,zeroVolume,geometry);
    const auto interiorStillTorsoSample=FaceCoupling::sample(
        interiorViolentWater,interiorOriginalFish.torso.body.position,zeroVolume,geometry);
    assert(interiorHighTailSample&&interiorStillTorsoSample&&
        interiorHighTailSample->velocity.x>100.);
    assert(std::abs(interiorStillTorsoSample->velocity.x)<1e-12);
    const auto interiorViolentBefore=interiorViolentWater;
    auto interiorJointRejectedFish=interiorOriginalFish;
    ObserveTailLoad interiorObserve{baseLoads};
    const auto interiorJointRejected=interiorJointRejectedFish.stepWithLoads(
        interiorViolentWater,{0.,0.},interiorObserve,Step);
    assert(!interiorJointRejected.accepted&&interiorObserve.resistCalls==2&&
        interiorObserve.tailLoadChanged);
    assert(interiorJointRejected.sweeps>1||interiorJointRejected.anchorImpulse>0.);
    assert(sameAnimal(interiorJointRejectedFish,interiorOriginalFish));
    assert(sameWater(interiorViolentWater,interiorViolentBefore));
    interiorViolentWater=interiorOriginalWater;
    const auto interiorHingeRetry=interiorJointRejectedFish.stepWithLoads(
        interiorViolentWater,intent,baseLoads,Step);
    assert(interiorHingeRetry.accepted&&
        sameAnimal(interiorJointRejectedFish,interiorExpectedFish)&&
        sameWater(interiorViolentWater,interiorExpectedWater));

    // Long-run hinge stability at the real 120 Hz physics cadence. This
    // uses the same single DynamicTail solver and cut-face adapter; no pose
    // animation or alternate articulation path is introduced.
    auto longFish=interiorOriginalFish;
    auto longWater=interiorOriginalWater;
    unsigned longRunAccepted=0;
    unsigned longRunFailureStage=0;
    double longRunMaxGap=0.,longRunMaxRate=0.,longRunMaxAngle=0.;
    double longRunMaxEnergyExcess=-std::numeric_limits<double>::infinity();
    unsigned longRunMaxSweeps=0;
    for(unsigned tick=0;tick<1200;++tick){
        if(!geometry.matches(world,footprint,longWater,worldOffset)){
            longRunFailureStage=1;break;
        }
        if(!behavior::dynamicTailWetSupported(longFish,longFish,longWater,zeroVolume,
            world,footprint,worldOffset,&geometry)){
            longRunFailureStage=2;break;
        }
        const double energyBefore=longFish.energy()+cutEnergy(longWater,geometry);
        const auto step=longFish.stepWithLoads(longWater,intent,baseLoads,Step);
        if(!step.accepted){longRunFailureStage=3;break;}
        const double energyAfter=longFish.energy()+cutEnergy(longWater,geometry);
        const double allowed=step.motorWork+step.thrustWork+step.constraintGain+
            std::max(0.,step.hydrostaticWork);
        const double excess=energyAfter-energyBefore-allowed;
        longRunMaxEnergyExcess=std::max(longRunMaxEnergyExcess,excess);
        longRunMaxGap=std::max(longRunMaxGap,step.gap);
        longRunMaxRate=std::max(longRunMaxRate,std::abs(step.rate));
        longRunMaxAngle=std::max(longRunMaxAngle,std::abs(step.angle));
        longRunMaxSweeps=std::max(longRunMaxSweeps,step.sweeps);
        if(excess>1e-8*std::max(1.,energyBefore)){
            longRunFailureStage=4;break;
        }
        if(!behavior::dynamicTailWetSupported(longFish,longFish,longWater,zeroVolume,
            world,footprint,worldOffset,&geometry)){
            longRunFailureStage=5;break;
        }
        ++longRunAccepted;
    }
    assert(longRunAccepted==1200&&longRunFailureStage==0);
    assert(longRunMaxGap<.01*ReefFish.length);
    assert(longRunMaxRate<=ReefFish.maxJointRate*1.05+1e-8);
    assert(longRunMaxAngle<=ReefFish.amplitude+.005);
    assert(longRunMaxSweeps>0);

    // A blocked positive-weight face is never renormalized into a false sample.
    auto blocked=zeroVolume;
    int blockedCell=-1;
    for(int k=0;k<8;++k)if(torsoStencil->weight[0][k]>0.){
        const int id=torsoStencil->id[0][k];
        if(geometry.faceMass(0,id)<water.cellMass*(1.-1e-10)){
            blockedCell=id;break;
        }
    }
    assert(blockedCell>=0);
    assert(geometry.faceMass(0,blockedCell)<water.cellMass*(1.-1e-10));
    blocked[blockedCell]=true;
    const behavior::SharedFaceTailLoads blockedLoads{blocked,&geometry};
    auto blockedFish=originalFish;
    auto blockedWater=originalWater;
    const auto blockedReport=blockedFish.stepWithLoads(blockedWater,intent,blockedLoads,Step);
    assert(!blockedReport.accepted);
    assert(sameAnimal(blockedFish,originalFish)&&sameWater(blockedWater,originalWater));

    std::cout<<"JOINTS_CUTFACE_TRANSACTION wet_cells="<<geometry.wetCells
        <<" partial_cells="<<geometry.partialCells
        <<" partial_faces="<<geometry.partialFaces
        <<" world_offset_y_m="<<worldOffset.y
        <<" hinge_sweeps="<<expected.sweeps
        <<" motor_work_J="<<expected.motorWork
        <<" thrust_work_J="<<expected.thrustWork
        <<" momentum_residual_Ns="<<momentumError
        <<" cut_dual_angular_gate="<<(initialCentroidAudit.invalid||finalCentroidAudit.invalid?
            "BLOCKED_UNLOCATED_CENTROID":(angularError<1e-7?"PASS":"OPEN_RESIDUAL"))
        <<" cut_dual_angular_residual_Nms="<<angularError
        <<" unlocated_open_centroids_before="<<initialCentroidAudit.invalid
        <<" unlocated_open_centroids_after="<<finalCentroidAudit.invalid
        <<" first_unlocated_axis="<<initialCentroidAudit.firstAxis
        <<" first_unlocated_face="<<initialCentroidAudit.firstFace
        <<" first_unlocated_dual_volume_m3="<<initialCentroidAudit.firstVolume
        <<" first_unlocated_centroid_world_y_m="<<initialCentroidAudit.firstCentroid.y
        <<" cut_dual_angular_dx_Nms="<<angularResidual.x
        <<" cut_dual_angular_dy_Nms="<<angularResidual.y
        <<" cut_dual_angular_dz_Nms="<<angularResidual.z
        <<" hydrostatic_external_torque_x_Nms="<<hydrostaticExternalTorque.x
        <<" hydrostatic_external_torque_y_Nms="<<hydrostaticExternalTorque.y
        <<" hydrostatic_external_torque_z_Nms="<<hydrostaticExternalTorque.z
        <<" coupling_angular_residual_Nms="<<couplingAngularError
        <<" coupling_angular_dx_Nms="<<couplingAngularResidual.x
        <<" coupling_angular_dy_Nms="<<couplingAngularResidual.y
        <<" coupling_angular_dz_Nms="<<couplingAngularResidual.z
        <<" thrust_angular_delta_Nms="<<length(loads.thrustAngularDelta)
        <<" thrust_angular_dx_Nms="<<loads.thrustAngularDelta.x
        <<" thrust_angular_dy_Nms="<<loads.thrustAngularDelta.y
        <<" thrust_angular_dz_Nms="<<loads.thrustAngularDelta.z
        <<" resist_angular_delta_Nms="<<length(loads.resistAngularDelta)
        <<" resist_angular_dx_Nms="<<loads.resistAngularDelta.x
        <<" resist_angular_dy_Nms="<<loads.resistAngularDelta.y
        <<" resist_angular_dz_Nms="<<loads.resistAngularDelta.z
        <<" thrust_centroid_prediction_Nms="<<length(loads.thrustCentroidPrediction)
        <<" thrust_prediction_error_Nms="<<length(loads.thrustAngularDelta-loads.thrustCentroidPrediction)
        <<" resist_centroid_prediction_Nms="<<length(loads.resistCentroidPrediction)
        <<" resist_prediction_error_Nms="<<length(loads.resistAngularDelta-loads.resistCentroidPrediction)
        <<" load_tick_accounting_error_Nms="<<loadTickAccountingError
        <<" centroid_prediction_error_Nms="<<centroidPredictionError
        <<" load_audit_calls="<<loads.thrustCalls<<"/"<<loads.resistCalls
        <<" min_open_dual_volume_m3="<<minOpenDualVolume
        <<" max_dual_centroid_offset_m="<<maxCentroidOffset
        <<" energy_excess_J="<<energyExcess
        <<" variable_mass_stencil=1 late_reject_rollback=1 exact_retry=1"
        <<" joint_solver_reject_rollback=1 blocked_face_rollback=1"
        <<" interior_full_mass_dofs="<<interiorFullMassDofs
        <<" interior_momentum_residual_Ns="<<interiorMomentumError
        <<" interior_angular_residual_Nms="<<interiorAngularError
        <<" interior_energy_excess_J="<<interiorEnergyExcess
        <<" interior_late_reject_rollback=1 interior_exact_retry=1"
        <<" near_surface_hinge_reject_rollback=1 near_surface_hinge_exact_retry=1"
        <<" interior_hinge_reject_rollback=1 interior_hinge_exact_retry=1"
        <<" interior_hinge_seeded_faces="<<interiorSeededTailFaces<<"\n"
        <<" long_run_accepted_ticks="<<longRunAccepted
        <<" long_run_failure_stage="<<longRunFailureStage
        <<" long_run_max_gap_m="<<longRunMaxGap
        <<" long_run_max_rate_rad_s="<<longRunMaxRate
        <<" long_run_max_angle_rad="<<longRunMaxAngle
        <<" long_run_max_energy_excess_J="<<longRunMaxEnergyExcess
        <<" long_run_max_sweeps="<<longRunMaxSweeps<<"\n"
        <<"PASS production SharedFaceTailLoads with terrain-derived cut-face mass and rollback\n";
}

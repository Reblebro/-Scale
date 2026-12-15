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
static Vec totalAngularMomentum(const DynamicTail& fish,const LocalWater& water,
        const FaceMask& zeroVolume,const CutFaceGeometry& geometry){
    const auto fluid=FaceCoupling::angularMomentum(water,{},zeroVolume,geometry);
    assert(fluid);
    return fish.angularMomentum()+*fluid;
}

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
    const behavior::SharedFaceTailLoads loads{zeroVolume,&geometry};

    // Exercise the exact production load adapter used by TrackedSwimmer::tick.
    auto expectedFish=fish;
    auto expectedWater=water;
    const Vec p0=totalMomentum(expectedFish,expectedWater,geometry);
    const Vec l0=totalAngularMomentum(expectedFish,expectedWater,zeroVolume,geometry);
    const double e0=expectedFish.energy()+cutEnergy(expectedWater,geometry);
    const auto expected=expectedFish.stepWithLoads(expectedWater,intent,loads,Step);
    assert(expected.accepted&&expected.sweeps>0&&expected.motorWork>0.);
    assert(expectedWater.velocity!=water.velocity);
    assert(geometry.matches(world,footprint,expectedWater,worldOffset));
    assert(behavior::dynamicTailWetSupported(fish,expectedFish,expectedWater,zeroVolume,
        world,footprint,worldOffset,&geometry));
    const Vec p1=totalMomentum(expectedFish,expectedWater,geometry);
    const Vec l1=totalAngularMomentum(expectedFish,expectedWater,zeroVolume,geometry);
    const double e1=expectedFish.energy()+cutEnergy(expectedWater,geometry);
    const double allowedWork=expected.motorWork+expected.thrustWork+
        expected.constraintGain+std::max(0.,expected.hydrostaticWork);
    const double momentumError=length(p1-p0);
    const double angularError=length(l1-l0);
    const double energyExcess=e1-e0-allowedWork;
    assert(momentumError<1e-8);
    assert(angularError<1e-7);
    assert(energyExcess<=1e-8*std::max(1.,e0));

    // Reject after the fin exchange and first segment's passive drag have
    // modified the trial. Neither the actor nor any variable-mass face commits.
    auto rejectedFish=originalFish;
    auto rejectedWater=originalWater;
    LateRejectCutFaceLoads fail{loads,originalWater.velocity};
    const auto rejected=rejectedFish.stepWithLoads(rejectedWater,intent,fail,Step);
    assert(!rejected.accepted&&fail.thrustCalls==1&&fail.resistCalls==2);
    assert(fail.firstResistChanged&&fail.sawPartialMutation);
    assert(sameAnimal(rejectedFish,originalFish)&&sameWater(rejectedWater,originalWater));
    const auto retry=rejectedFish.stepWithLoads(rejectedWater,intent,loads,Step);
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
    ObserveTailLoad observe{loads};
    const auto jointRejected=jointRejectedFish.stepWithLoads(
        violentWater,{0.,0.},observe,Step);
    assert(!jointRejected.accepted&&observe.resistCalls==2&&observe.tailLoadChanged);
    assert(jointRejected.sweeps>1||jointRejected.anchorImpulse>0.);
    assert(sameAnimal(jointRejectedFish,originalFish));
    assert(sameWater(violentWater,violentBefore));

    // A blocked positive-weight face is never renormalized into a false sample.
    auto blocked=zeroVolume;
    int blockedCell=-1;
    for(int k=0;k<8;++k)if(torsoStencil->weight[0][k]>0.){
        blockedCell=torsoStencil->id[0][k];break;
    }
    assert(blockedCell>=0);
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
        <<" hinge_sweeps="<<expected.sweeps
        <<" motor_work_J="<<expected.motorWork
        <<" thrust_work_J="<<expected.thrustWork
        <<" momentum_residual_Ns="<<momentumError
        <<" angular_residual_Nms="<<angularError
        <<" energy_excess_J="<<energyExcess
        <<" variable_mass_stencil=1 late_reject_rollback=1 exact_retry=1"
        <<" joint_solver_reject_rollback=1 blocked_face_rollback=1\n"
        <<"PASS production SharedFaceTailLoads with terrain-derived cut-face mass and rollback\n";
}

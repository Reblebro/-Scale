#include "../src/leviathan-quest-swim.hpp"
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
static Vec totalMomentum(const DynamicTail& fish,const LocalWater& water){
    return fish.momentum()+water.momentum();
}
static Vec totalAngularMomentum(const DynamicTail& fish,const LocalWater& water,
                                const FaceMask& solid){
    return fish.angularMomentum()+FaceCoupling::angularMomentum(water,{},solid);
}
struct RejectSecondResist {
    const FaceMask& solid;
    const std::array<Vec,LocalWater::Count>& initialVelocity;
    mutable unsigned thrustCalls{},resistCalls{};
    mutable bool firstResistChanged{},sawPartialMutation{};

    std::optional<ImpulseReport> thrust(RigidSwimBody& body,LocalWater& water,
        Vec at,Vec direction,double requested,double budget)const{
        ++thrustCalls;
        return behavior::SharedFaceTailLoads{solid}.thrust(
            body,water,at,direction,requested,budget);
    }
    bool resist(RigidSwimBody& body,LocalWater& water,double lengthMetres,double dt)const{
        ++resistCalls;
        if(resistCalls==2){
            sawPartialMutation=water.velocity!=initialVelocity;
            return false;
        }
        const auto before=water.velocity;
        const bool accepted=behavior::SharedFaceTailLoads{solid}.resist(
            body,water,lengthMetres,dt);
        firstResistChanged=accepted&&water.velocity!=before;
        sawPartialMutation=water.velocity!=initialVelocity;
        return accepted;
    }
};

int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;

    // Use the real LabWorld-derived canonical mask and the native Quest field.
    // The test actor is deliberately separate from the scene's optional fish.
    scalevr::LabWorld world(true);
    world.base.fill(-2.);
    WaterArea area(world);
    TrackedSwimmer owner;
    assert(owner.enableSharedTerrainWater(world,area,false));
    const auto& solid=owner.sharedDomain.excluded();
    const scalevr::WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const Vec worldOffset{0.,area.surface,0.};

    DynamicTail fish(ReefFish,{0.,-.8,-6.});
    assert(behavior::orientDynamicTail(fish,{0,0,-1}));
    assert(behavior::dynamicTailWetSupported(fish,fish,owner.water,solid,
        world,footprint,worldOffset));
    assert(fish.torso.body.position.y+fish.torso.body.radius()<0.);
    assert(fish.tail.body.position.y+fish.tail.body.radius()<0.);
    assert(FaceCoupling::sample(owner.water,fish.torso.body.position,solid));
    assert(FaceCoupling::sample(owner.water,fish.tail.body.position,solid));
    const Vec fin=fish.tail.body.position+
        scalevr::rotate(fish.tail.orientation,{0,0,fish.tailLength*.5});
    assert(FaceCoupling::sample(owner.water,fin,solid));

    // A small common drift makes both real face-coupled passive drag stages
    // observable without approaching the terrain or field boundary.
    fish.torso.body.velocity={.05,0,0};
    fish.tail.body.velocity={.05,0,0};
    LocalWater water=owner.water;
    const TailIntent intent{.08,.15};
    const auto originalFish=fish;
    const auto originalWater=water;

    // First establish the exact clean accepted result.
    auto expectedFish=fish;
    auto expectedWater=water;
    const Vec p0=totalMomentum(expectedFish,expectedWater);
    const Vec l0=totalAngularMomentum(expectedFish,expectedWater,solid);
    const double e0=expectedFish.energy()+expectedWater.kineticEnergy();
    const auto expected=expectedFish.stepWithLoads(expectedWater,intent,
        behavior::SharedFaceTailLoads{solid},Step);
    assert(expected.accepted);
    assert(expected.sweeps>0&&expected.gap<.01*ReefFish.length&&
        std::abs(expected.rate)<=ReefFish.maxJointRate*1.05+1e-8);
    assert(expected.motorWork>0.);
    assert(expectedWater.velocity!=water.velocity);
    assert(behavior::dynamicTailWetSupported(fish,expectedFish,expectedWater,solid,
        world,footprint,worldOffset));

    const Vec p1=totalMomentum(expectedFish,expectedWater);
    const Vec l1=totalAngularMomentum(expectedFish,expectedWater,solid);
    const double e1=expectedFish.energy()+expectedWater.kineticEnergy();
    const double allowedWork=expected.motorWork+expected.thrustWork+
        expected.constraintGain+std::max(0.,expected.hydrostaticWork);
    const double momentumError=length(p1-p0);
    const double angularError=length(l1-l0);
    const double energyExcess=e1-e0-allowedWork;
    assert(momentumError<1e-8);
    assert(angularError<1e-7);
    assert(energyExcess<=1e-8*std::max(1.,e0));

    // Inject a late load-policy rejection after the motor, hinge solve,
    // fin exchange and torso drag have changed the staged actor/field.
    // The accepted actor and canonical water must remain byte-for-byte equal.
    auto rejectedFish=originalFish;
    auto rejectedWater=originalWater;
    RejectSecondResist fail{solid,originalWater.velocity};
    const auto rejected=rejectedFish.stepWithLoads(rejectedWater,intent,fail,Step);
    assert(!rejected.accepted);
    assert(fail.thrustCalls==1&&fail.resistCalls==2);
    assert(fail.firstResistChanged&&fail.sawPartialMutation);
    assert(sameAnimal(rejectedFish,originalFish));
    assert(sameWater(rejectedWater,originalWater));

    // Exact retry after rejection must reproduce the independent clean result.
    const auto retry=rejectedFish.stepWithLoads(rejectedWater,intent,
        behavior::SharedFaceTailLoads{solid},Step);
    assert(retry.accepted);
    assert(sameAnimal(rejectedFish,expectedFish));
    assert(sameWater(rejectedWater,expectedWater));

    // A blocked face in the actual torso interpolation stencil is never
    // renormalized into a false water sample, and the complete fish trial rolls back.
    auto blocked=solid;
    const auto torsoStencil=FaceCoupling::sample(originalWater,
        originalFish.torso.body.position,solid);
    assert(torsoStencil);
    int blockedCell=-1;
    for(int k=0;k<8;++k)if(torsoStencil->weight[0][k]>0.){
        blockedCell=torsoStencil->id[0][k];break;
    }
    assert(blockedCell>=0);
    blocked[blockedCell]=true;
    auto blockedFish=originalFish;
    auto blockedWater=originalWater;
    const auto blockedReport=blockedFish.stepWithLoads(blockedWater,intent,
        behavior::SharedFaceTailLoads{blocked},Step);
    assert(!blockedReport.accepted);
    assert(sameAnimal(blockedFish,originalFish));
    assert(sameWater(blockedWater,originalWater));

    std::cout<<"JOINTS_NATIVE_TRANSACTION accepted_sweeps="<<expected.sweeps
        <<" motor_work_J="<<expected.motorWork
        <<" thrust_work_J="<<expected.thrustWork
        <<" constraint_gain_J="<<expected.constraintGain
        <<" momentum_residual_Ns="<<momentumError
        <<" angular_residual_Nms="<<angularError
        <<" energy_excess_J="<<energyExcess
        <<" late_reject_rollback=1 exact_retry=1 blocked_face_rollback=1\n"
        <<"PASS native DynamicTail hinge, shared-face water exchange and actor/field rollback\n";
}

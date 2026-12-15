#include "../src/leviathan-water-interest.hpp"
#include "../src/leviathan-water-residency.hpp"
#include "../src/leviathan-swim3d.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static Vec field(Vec p){return {p.x/32.,p.y/64.,p.z/32.};}
static void seed(LocalWater& water){
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
        for(int x=0;x<LocalWater::Side;++x)
            water.velocity[LocalWater::index(x,y,z)]=field(water.origin+
                Vec{(x+.5)*water.cellSize,(y+.5)*water.cellSize,(z+.5)*water.cellSize});
}
static bool close(Vec a,Vec b,double eps=1e-10){return length(a-b)<=eps;}
int main(){
    LocalWater water;seed(water);
    // Two participants straddle the old x edge; full interest fits only after shift.
    const std::array<WaterInterestBounds,2> bounds{{{{3,-14,-3},{9,-10,3}},{{9,-14,-2},{13,-10,2}}}};
    auto plan=planWaterInterest(water,bounds);
    assert(plan.status==WaterInterestStatus::Shift&&plan.cells[0]==2&&plan.cells[1]==0&&plan.cells[2]==0);
    RigidSwimBody body;body.body.position={7.25,-12.25,.25};
    body.body.velocity={-.2,.1,0};
    const Vec pointOffset{.25,.25,-.5},point=body.body.position+pointOffset;
    const auto sample=water.sample(point);assert(sample);
    auto referenceWater=water;auto referenceBody=body;
    const auto reference=pointImpulse(referenceBody,referenceWater,pointOffset,{1,0,0},.75,10.);
    assert(reference.impulse>0);
    const auto before=water.momentum();const auto bodyBefore=body.body.momentum();
    auto shifted=shiftWaterPatch(water,plan.cells,field);
    assert(shifted.accepted&&shifted.entered==288&&shifted.exited==288);
    const auto after=water.sample(point);
    assert(after&&close(after->velocity,sample->velocity)&&after->weight==sample->weight);
    assert(after->id!=sample->id); // pre-shift sample handles must NOT be reused
    assert(planWaterInterest(water,bounds).status==WaterInterestStatus::Ready);
    const auto actual=pointImpulse(body,water,pointOffset,{1,0,0},.75,10.);
    assert(actual.impulse==reference.impulse&&actual.work==reference.work);
    assert(close(body.body.velocity,referenceBody.body.velocity)&&close(body.angularMomentum,referenceBody.angularMomentum));
    const Vec residual=water.momentum()-before-shifted.momentumIn+shifted.momentumOut+
        (body.body.momentum()-bodyBefore);
    assert(length(residual)<1e-7);
    auto giant=WaterInterestBounds{{-20,-16,-2},{20,-8,2}};
    assert(planWaterInterest(water,std::span<const WaterInterestBounds>(&giant,1)).status==WaterInterestStatus::TooLarge);
    auto remote=WaterInterestBounds{{100,-14,-2},{102,-10,2}};
    assert(planWaterInterest(water,std::span<const WaterInterestBounds>(&remote,1)).status==WaterInterestStatus::NoOverlap);
    auto invalid=WaterInterestBounds{{1,0,0},{0,0,0}};
    assert(planWaterInterest(water,std::span<const WaterInterestBounds>(&invalid,1)).status==WaterInterestStatus::Invalid);
    assert(planWaterInterest(water,{}).status==WaterInterestStatus::Invalid);
    std::cout<<std::setprecision(12)<<"PASS shared bounds and interpolation halo, retained sample parity, fresh sample handles, paired point impulse and boundary ledger; shift_cells="
        <<plan.cells[0]<<" retained="<<shifted.retained<<" entered="<<shifted.entered
        <<" momentum_residual_Ns="<<length(residual)<<" impulse_Ns="<<actual.impulse
        <<" giant_rejected=1\n";
}

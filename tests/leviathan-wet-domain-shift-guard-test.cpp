#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-water-interest.hpp"
#include "../src/leviathan-face-handoff.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace scalevr;

int main(){
    LabWorld world(true);
    WaterArea area(world);
    world.resources=100;
    const WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const double h=.30,width=LocalWater::Side*h;
    LocalWater water(h,{(area.MinX+area.MaxX-width)*.5,.15-width,
                        (area.MinZ+area.MaxZ-width)*.5});
    CanonicalWetDomain domain;
    const Vec worldOffset{0.,area.surface,0.};
    const auto initialized=domain.initialize(world,footprint,water,worldOffset);
    assert(initialized.status==CanonicalWetDomain::Status::Accepted&&initialized.admitted==400);
    const auto cutGeometry=measureCutFaceGeometry(world,footprint,water,worldOffset);
    assert(cutGeometry.valid&&cutGeometry.matches(world,footprint,water,worldOffset));
    // Find one genuinely admitted actor sample so the stale-geometry check
    // exercises the production FaceCoupling entry point, not only metadata.
    Vec supportedContact{};bool foundSupportedContact=false;
    for(int z=2;z<LocalWater::Side-2&&!foundSupportedContact;++z)
        for(int y=2;y<LocalWater::Side-2&&!foundSupportedContact;++y)
            for(int x=2;x<LocalWater::Side-2&&!foundSupportedContact;++x){
                const Vec p=water.origin+Vec{x+.5,y+.5,z+.5}*h;
                if(FaceCoupling::sample(water,p,FaceMask{},cutGeometry)){
                    supportedContact=p;foundSupportedContact=true;
                }
            }
    assert(foundSupportedContact);
    for(int i=0;i<8;++i){
        const auto step=domain.advance(world,water,Step,1e-6,256,192,1e-8);
        assert(step.status==CanonicalWetDomain::Status::Accepted);
    }

    // Ask the planner to move the same 12^3 lattice two cells right so a
    // swept actor bound regains its interpolation halo.
    const std::array<WaterInterestBounds,1> requests{{
        {{water.origin.x+11*h,water.origin.y+6*h,water.origin.z+6*h},
         {water.origin.x+12*h,water.origin.y+7*h,water.origin.z+7*h}}
    }};
    const auto plan=planWaterInterest(water,requests);
    assert(plan.status==WaterInterestStatus::Shift);
    assert((plan.cells==std::array<int,3>{2,0,0}));

    // The generic periodic face handoff can move a uniform field, but that
    // alone does not transfer the canonical terrain mask or pressure state.
    auto staged=water;
    WaterFlow periodic;
    int incomingCalls=0;
    const auto handoff=FaceHandoff::shift(staged,periodic,plan.cells,
        [&](Vec position,int axis)->std::optional<double>{
            assert(leviathan::finite(position)&&axis>=0&&axis<3);
            ++incomingCalls;
            return 0.;
        });
    assert(handoff.accepted&&handoff.entered==288&&handoff.exited==288);
    assert(incomingCalls==3*handoff.entered);
    assert(handoff.projection.accepted&&handoff.projection.after<=1e-8);
    assert(staged.origin.x==water.origin.x+2*h);
    assert(planWaterInterest(staged,requests).status==WaterInterestStatus::Ready);
    // The periodic face handoff moved velocity data, not the terrain geometry
    // snapshot. The old cut-face mass/aperture map must reject the shifted field.
    assert(!cutGeometry.matches(world,footprint,staged,worldOffset));
    assert(!cutGeometry.matchesField(staged));
    assert(!FaceCoupling::sample(staged,supportedContact,FaceMask{},cutGeometry));

    // CanonicalWetDomain must reject this shifted periodic field until one
    // transaction also rebuilds/remaps terrain geometry and pressure state.
    const auto stagedOrigin=staged.origin;
    const auto stagedVelocity=staged.velocity;
    const auto rejected=domain.advance(world,staged,Step,1e-6,256,192,1e-8);
    assert(rejected.status==CanonicalWetDomain::Status::GeometryChanged);
    assert(staged.origin==stagedOrigin&&staged.velocity==stagedVelocity);

    // The previously accepted canonical domain remains usable and unchanged.
    const auto retry=domain.advance(world,water,Step,1e-6,256,192,1e-8);
    assert(retry.status==CanonicalWetDomain::Status::Accepted);
    assert(water.origin.x==stagedOrigin.x-2*h);
    assert(cutGeometry.matches(world,footprint,water,worldOffset));
    assert(FaceCoupling::sample(water,supportedContact,FaceMask{},cutGeometry));

    std::cout<<"PASS planner + periodic face handoff cannot bypass canonical wet-domain geometry/pressure gate; "
             <<"shift_cells=2 entered=288 exited=288 incoming_face_samples="<<incomingCalls
             <<" rejected=GeometryChanged old_domain_retry=Accepted\n";
}

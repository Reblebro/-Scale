#include "../src/vr-water-cells.hpp"
#include "../src/leviathan-living-water.hpp"
#include "../src/leviathan-stationary-water.hpp"
#include "../src/leviathan-face-coupling.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
using Kind=WaterCellKind;
// Geometry conversion in this witness only. W03 owns the production
// classifier-to-mask adapter, W02 owns cut geometry. Mixed/dry cells are
// conservatively blocked in this closed-tank reference.
static FaceMask maskOf(const WaterCellGeometry& geometry){
    assert(geometry.valid);FaceMask mask{};
    for(int i=0;i<LocalWater::Count;++i)mask[i]=geometry.cells[i]!=Kind::Wet;
    return mask;
}
static void sealed(const LocalWater& w,const FaceMask& m){
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(!MaskedTransport::freeFace(m,i,a))assert(w.velocity[i][a]==0.);
}
int main(){
    std::cout<<std::unitbuf<<std::setprecision(12);
    LabWorld world(true);world.base.fill(-2.);
    const WetFootprint wet{-2.5,2.5,-2.5,2.5,0};
    LocalWater initial(.5,{-3,-3,-3});
    const auto geometry=classifyWaterCells(world,wet,initial,{});
    assert(geometry.valid&&geometry.count(Kind::Wet)==400);
    const auto mask=maskOf(geometry);SolidWater terrain;assert(terrain.setStationaryMask(mask));
    auto old=terrain.solidMask();FaceMask allFree{},allSolid{};allSolid.fill(true);
    assert(!terrain.setStationaryMask(allFree)&&!terrain.setStationaryMask(allSolid)&&terrain.solidMask()==old);
    Body dummy;auto scratch=initial;assert(!terrain.projectCoupled(scratch,dummy).accepted);
    assert(!terrain.translateAndProject(scratch,dummy,0,1).accepted);
    assert(scratch.velocity==initial.velocity&&terrain.solidMask()==mask);
    const auto saved=world.encode();
    auto run=[&](bool on){
        auto w=initial;RigidSwimBody source,receiver;
        source.body.position={-.5,-1,0};receiver.body.position={.5,-1,0};
        source.body.mass=8.;receiver.body.mass=80.;
        Vec anchor{};double maxP=0.,maxE=0.,work=0.,div=0.,receiverPeak=0.;
        for(int n=0;n<120;++n){
            auto trial=w;auto a=source,b=receiver;
            const auto before=MaskedTransport::account(w,mask,{});
            const Vec p0=before.momentum+a.body.momentum()+b.body.momentum();
            const double e0=before.energy+a.energy()+b.energy();
            auto powered=FaceCoupling::point(a,trial,{},Vec{1,0,0},on?.005:0.,.02,mask);
            assert(powered.accepted);
            auto local=FaceCoupling::sample(trial,b.body.position,mask);assert(local);
            Vec slip=local->velocity-b.body.velocity;
            const Vec direction=length(slip)>1e-12?unit(slip):Vec{1,0,0};
            auto passive=FaceCoupling::point(b,trial,{},direction,length(slip)>1e-12?.02:0.,0.,mask);
            assert(passive.accepted);
            if(n==0&&on){
                auto rejected=trial;const auto original=rejected.velocity;
                assert(!advanceStationaryWater(terrain,rejected,Step,1e-6,1).accepted&&rejected.velocity==original);
            }
            const auto report=advanceStationaryWater(terrain,trial,Step,1e-6);
            assert(report.accepted&&report.final.projection.after<=1e-8);
            assert(a.advance(Step)&&b.advance(Step));
            assert(FaceCoupling::sample(trial,a.body.position,mask)&&FaceCoupling::sample(trial,b.body.position,mask));
            const auto after=MaskedTransport::account(trial,mask,{});
            maxP=std::max(maxP,length(after.momentum+a.body.momentum()+b.body.momentum()+report.anchorImpulse-p0));
            maxE=std::max(maxE,after.energy+a.energy()+b.energy()-e0-powered.work);
            work+=powered.work;anchor+=report.anchorImpulse;div=std::max(div,report.final.projection.after);
            receiverPeak=std::max(receiverPeak,length(b.body.velocity));sealed(trial,mask);
            w=trial;source=a;receiver=b;
        }
        assert(maxP<1e-7&&maxE<1e-8&&world.encode()==saved);
        std::cout<<"TANK source="<<on<<" receiver_peak_mps="<<receiverPeak<<" anchor_Ns="<<length(anchor)
                 <<" P_residual_Ns="<<maxP<<" energy_excess_J="<<maxE<<" work_J="<<work<<" divergence="<<div<<"\n";
        return receiverPeak;
    };
    assert(run(false)==0.);assert(run(true)>1e-9);
    // Existing seeded pool: default lattice has no wholly wet cells.
    LabWorld actual(true);WaterArea area(actual);LivingWaterScene scene(area);
    const WetFootprint pool{WaterArea::MinX,WaterArea::MaxX,WaterArea::MinZ,WaterArea::MaxZ,area.surface};
    const Vec originShift{0,area.surface,0};
    auto coarse=classifyWaterCells(actual,pool,scene.water,originShift);
    std::cout<<"SEEDED coarse_wet="<<coarse.count(Kind::Wet)<<"\n";
    SolidWater basin;assert(coarse.valid&&!basin.setStationaryMask(maskOf(coarse)));
    LocalWater fine(.75,{-4.5,-5.25,-10.5});
    auto refined=classifyWaterCells(actual,pool,fine,originShift);
    assert(refined.valid&&refined.count(Kind::Wet)>0);
    const auto refinedMask=maskOf(refined);
    assert(basin.setStationaryMask(refinedMask));
    unsigned freeFaces=0;
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)if(MaskedTransport::freeFace(refinedMask,i,a)){
        fine.velocity[i][a]=.01*((i*13+a*7)%19-9);++freeFaces;
    }
    const auto result=advanceStationaryWater(basin,fine,Step,1e-6);
    assert(result.accepted&&result.final.projection.after<=1e-8);
    sealed(fine,refinedMask);
    std::cout<<"SEEDED refined_wet="<<refined.count(Kind::Wet)<<" free_faces="<<freeFaces
        <<" divergence="<<result.final.projection.after<<" anchor_Ns="<<length(result.anchorImpulse)
        <<" P_residual_Ns="<<length(result.momentumResidual)<<"\n";
    std::cout<<"PASS closed terrain reference, paired actor forces, stationary pressure/transport, anchor ledger and rollback\n";
}

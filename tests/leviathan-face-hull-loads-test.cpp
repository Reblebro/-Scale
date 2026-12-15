#include "../src/vr-water-cells.hpp"
#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-stationary-water.hpp"
#include "../src/leviathan-face-hull-loads.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
using Kind=WaterCellKind;
static FaceMask maskOf(const WaterCellGeometry& g){
    assert(g.valid);FaceMask m{};
    for(int i=0;i<LocalWater::Count;++i)m[i]=g.cells[i]!=Kind::Wet;
    return m;
}
static void sealed(const LocalWater& w,const FaceMask& m){
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(!MaskedTransport::freeFace(m,i,a))assert(w.velocity[i][a]==0.);
}
static Vec totalP(const PilotedSub& h,const LocalWater& w,const FaceMask& m){
    return h.rigid.body.momentum()+MaskedTransport::account(w,m,{}).momentum;
}
static Vec totalL(const PilotedSub& h,const LocalWater& w,const FaceMask& m){
    return h.rigid.angularMomentum+cross(h.rigid.body.position,h.rigid.body.momentum())+
        FaceCoupling::angularMomentum(w,{},m);
}
int main(){
    std::cout<<std::unitbuf<<std::setprecision(12);
    LabWorld world(true);world.base.fill(-2.);
    const WetFootprint wet{-2.5,2.5,-2.5,2.5,0.};
    LocalWater initial(.5,{-3,-3,-3});
    const auto geometry=classifyWaterCells(world,wet,initial,{});
    assert(geometry.valid&&geometry.count(Kind::Wet)==400);
    const auto mask=maskOf(geometry);SolidWater domain;assert(domain.setStationaryMask(mask));
    auto priorMask=domain.solidMask();
    auto water=initial;PilotedSub hull;hull.rigid.body.position={0,-1,0};
    const auto p0=totalP(hull,water,mask),l0=totalL(hull,water,mask);
    FaceHullLoadsReport loads;
    const PilotCommand command{.7,.3,.1,.15,.2,-.1};
    const bool loaded=applyFaceHullLoads(hull,water,mask,command,loads);
    if(!loaded)std::cerr<<"HULL_LOAD_FAILURE="<<int(loads.failure)
        <<" attempted="<<loads.attemptedThrusters<<" motors="<<loads.actuator.wetThrusters
        <<" passive="<<loads.passiveStations<<std::endl;
    assert(loaded);
    assert(loads.accepted&&loads.actuator.wetThrusters==8&&loads.actuator.positiveWork>0.);
    assert(loads.passiveDissipation>=0.&&loads.passiveStations<=6&&loads.skippedPassiveStations<=6&&
           loads.passiveStations+loads.skippedPassiveStations==6);
    const auto p1=totalP(hull,water,mask),l1=totalL(hull,water,mask);
    const Vec pResidual=p1-p0-loads.externalImpulse;
    const Vec lResidual=l1-l0-loads.externalAngularImpulse;
    assert(length(pResidual)<1e-7&&length(lResidual)<1e-6);
    sealed(water,mask);
    std::cout<<"HULL motors="<<loads.actuator.wetThrusters<<" work_J="<<loads.actuator.positiveWork
        <<" passive_stations="<<loads.passiveStations<<" skipped_drag="<<loads.skippedPassiveStations<<" drag_loss_J="<<loads.passiveDissipation
        <<" P_residual_Ns="<<length(pResidual)<<" L_residual_Nms="<<length(lResidual)
        <<" external_P_Ns="<<length(loads.externalImpulse)<<std::endl;
    // The existing W10 static pressure + W07 masked transport transaction
    // accepts the exact face impulses from the hull; no collocated field path.
    auto trialHull=hull;auto trialWater=water;
    const auto fluid=advanceStationaryWater(domain,trialWater,Step,.04,256,192,16,1e-8);
    assert(fluid.accepted&&fluid.final.projection.after<=1e-8);
    assert(trialHull.rigid.advance(Step));
    const auto p2=totalP(trialHull,trialWater,mask);
    const Vec fullResidual=p2+fluid.anchorImpulse-p1-loads.externalImpulse;
    assert(length(fullResidual)<1e-7);
    sealed(trialWater,mask);
    std::cout<<"PRESSURE divergence="<<fluid.final.projection.after
        <<" anchor_Ns="<<length(fluid.anchorImpulse)<<" full_P_residual_Ns="
        <<length(fullResidual)<<std::endl;
    // Passive drag responds to an existing staggered flow and dissipates
    // relative kinetic energy without crossing equilibrium or adding energy.
    auto current=initial;
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(MaskedTransport::freeFace(mask,i,a)&&a==0)current.velocity[i][a]=.5;
    PilotedSub receiver;receiver.rigid.body.position={0,-1,0};
    FaceHullLoadsReport drag;
    assert(applyFaceHullLoads(receiver,current,mask,{},drag));
    assert(drag.passiveStations>0&&drag.passiveDissipation>0.&&receiver.rigid.body.velocity.x>0.);
    sealed(current,mask);
    std::cout<<"DRAG stations="<<drag.passiveStations<<" loss_J="<<drag.passiveDissipation
        <<" receiver_vx_mps="<<receiver.rigid.body.velocity.x<<std::endl;
    // A blocked/out-of-domain motor stencil rejects the whole staged hull
    // force phase, including earlier motor exchanges and hydrostatics.
    FaceMask blocked=mask;blocked.fill(true);
    auto rejectHull=PilotedSub{};rejectHull.rigid.body.position={0,-1,0};
    auto rejectWater=initial;const auto oldHull=rejectHull;const auto oldWater=rejectWater;
    FaceHullLoadsReport rejected;
    assert(!applyFaceHullLoads(rejectHull,rejectWater,blocked,command,rejected));
    assert(rejectHull.rigid.body.position==oldHull.rigid.body.position&&
        rejectHull.rigid.body.velocity==oldHull.rigid.body.velocity&&
        rejectHull.rigid.angularMomentum==oldHull.rigid.angularMomentum&&
        rejectWater.velocity==oldWater.velocity&&!rejected.accepted);
    assert(domain.solidMask()==priorMask);
    // Block only a face stencil unique to the final vertical motor. Earlier
    // motors must stage successfully, then the entire hull+field trial must
    // still roll back when that last commanded motor cannot couple.
    const std::array<Vec,8> motorOffsets{{
        {-hull.halfExtent.x,0,0},{hull.halfExtent.x,0,0},
        {0,0,-hull.halfExtent.z},{0,0,hull.halfExtent.z},
        {-hull.halfExtent.x,0,-hull.halfExtent.z},{-hull.halfExtent.x,0,hull.halfExtent.z},
        {hull.halfExtent.x,0,-hull.halfExtent.z},{hull.halfExtent.x,0,hull.halfExtent.z}}};
    FaceMask lateBlocked{};bool found=false;
    for(int i=0;i<LocalWater::Count&&!found;++i){
        auto candidate=mask;candidate[i]=true;
        bool priorStillValid=true;
        for(int k=0;k<7;++k)priorStillValid=priorStillValid&&
            bool(FaceCoupling::sample(initial,hull.rigid.body.position+motorOffsets[k],candidate));
        if(priorStillValid&&!FaceCoupling::sample(initial,
            hull.rigid.body.position+motorOffsets[7],candidate)){
            lateBlocked=candidate;found=true;
        }
    }
    assert(found);
    auto lateHull=PilotedSub{};lateHull.rigid.body.position={0,-1,0};
    auto lateWater=initial;const auto oldLateHull=lateHull;const auto oldLateWater=lateWater;
    FaceHullLoadsReport lateReport;
    assert(!applyFaceHullLoads(lateHull,lateWater,lateBlocked,command,lateReport));
    assert(lateReport.failure==FaceHullFailure::MotorStencil&&
        lateReport.attemptedThrusters==8&&lateReport.actuator.wetThrusters==7);
    assert(lateHull.rigid.body.position==oldLateHull.rigid.body.position&&
        lateHull.rigid.body.velocity==oldLateHull.rigid.body.velocity&&
        lateHull.rigid.angularMomentum==oldLateHull.rigid.angularMomentum&&
        lateWater.velocity==oldLateWater.velocity);
    assert(domain.solidMask()==priorMask);
    // Probe whether the current unmodified seeded world admits the full
    // hull proxy at W10's refined .75 m field resolution. A negative result
    // is reported honestly; never shrink the hull or invent a wet volume.
    LabWorld seeded(true);WaterArea seededArea(seeded);
    const WetFootprint pool{WaterArea::MinX,WaterArea::MaxX,
        WaterArea::MinZ,WaterArea::MaxZ,seededArea.surface};
    LocalWater fine(.75,{-4.5,-5.25,-10.5});
    const Vec worldOffset{0,seededArea.surface,0};
    const auto seededGeometry=classifyWaterCells(seeded,pool,fine,worldOffset);
    assert(seededGeometry.valid&&seededGeometry.count(Kind::Wet)>0);
    const auto seededMask=maskOf(seededGeometry);
    SolidWater seededDomain;assert(seededDomain.setStationaryMask(seededMask));
    const Vec hullHalf=PilotedSub{}.halfExtent;
    const Box hullOffsets{Vec{-hullHalf.x,-hullHalf.y,-hullHalf.z},hullHalf};
    bool seededFit=false;Vec seededPosition{};
    for(double z=pool.minZ+1.8;z<=pool.maxZ-1.8&&!seededFit;z+=.25)
        for(double x=pool.minX+1.25;x<=pool.maxX-1.25&&!seededFit;x+=.25){
            const auto band=wetPlacementBand(seeded,pool,{x,0,z},hullOffsets,.02);
            if(!band.available)continue;
            PilotedSub candidate;
            candidate.rigid.body.position=seededArea.local({x,(band.minY+band.maxY)*.5,z});
            bool allMotors=true;
            const auto half=candidate.halfExtent;
            const std::array<Vec,8> offsets{{
                {-half.x,0,0},{half.x,0,0},{0,0,-half.z},{0,0,half.z},
                {-half.x,0,-half.z},{-half.x,0,half.z},{half.x,0,-half.z},{half.x,0,half.z}}};
            for(Vec offset:offsets)allMotors=allMotors&&
                bool(FaceCoupling::sample(fine,candidate.rigid.body.position+offset,seededMask));
            if(allMotors){seededFit=true;seededPosition=candidate.rigid.body.position;}
        }
    if(seededFit){
        PilotedSub seededHull;seededHull.rigid.body.position=seededPosition;
        auto seededField=fine;FaceHullLoadsReport seededLoads;
        assert(applyFaceHullLoads(seededHull,seededField,seededMask,command,seededLoads));
        const auto pressure=advanceStationaryWater(seededDomain,seededField,Step,.04,256,192,16,1e-8);
        assert(pressure.accepted&&pressure.final.projection.after<=1e-8);
        std::cout<<"SEEDED_HULL fit=1 motors="<<seededLoads.actuator.wetThrusters
            <<" wet_cells="<<seededGeometry.count(Kind::Wet)
            <<" divergence="<<pressure.final.projection.after<<std::endl;
    }else{
        std::cout<<"SEEDED_HULL fit=0 wet_cells="<<seededGeometry.count(Kind::Wet)
            <<" reason=no full-size OBB placement with eight free motor stencils"<<std::endl;
    }
    // Try several .5 m field placements over the same unmodified seeded
    // pool. A candidate must have a closed stationary mask, a full-size OBB
    // placement band, and eight individually sampleable motor stencils.
    LocalWater denser(.5,{-3.,-4.5,-9.});
    FaceMask denserMask{};SolidWater denserDomain;
    bool denserFit=false,denserDomainReady=false;Vec denserPosition{};
    unsigned denserWet=0,domainsTested=0;
    for(double z0:{-10.5,-10.,-9.5,-9.,-8.5,-8.}){
        for(double x0:{-4.5,-4.,-3.5}){
            for(double y0:{-5.5,-5.,-4.5,-4.}){
                if(denserFit)break;
                ++domainsTested;
                LocalWater candidateField(.5,{x0,y0,z0});
                const auto geometry=classifyWaterCells(seeded,pool,candidateField,worldOffset);
                if(!geometry.valid)continue;
                denserWet=std::max(denserWet,geometry.count(Kind::Wet));
                auto candidateMask=maskOf(geometry);
                // W12/W10 sealed-reference convention: exclude a one-cell
                // numerical shell even if the terrain classifier says that
                // boundary cell is wet. It is an artificial wall, not terrain.
                for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
                    for(int x=0;x<LocalWater::Side;++x)
                        if(x==0||y==0||z==0||x==LocalWater::Side-1||
                           y==LocalWater::Side-1||z==LocalWater::Side-1)
                            candidateMask[LocalWater::index(x,y,z)]=true;
                SolidWater candidateDomain;
                if(!candidateDomain.setStationaryMask(candidateMask))continue;
                const double xLo=std::max(pool.minX+hullHalf.x,x0+hullHalf.x+.5);
                const double xHi=std::min(pool.maxX-hullHalf.x,x0+6.-hullHalf.x-.5);
                const double zLo=std::max(pool.minZ+hullHalf.z,z0+hullHalf.z+.5);
                const double zHi=std::min(pool.maxZ-hullHalf.z,z0+6.-hullHalf.z-.5);
                for(double z=zLo;z<=zHi&&!denserFit;z+=.5)
                    for(double x=xLo;x<=xHi&&!denserFit;x+=.5){
                        const auto band=wetPlacementBand(seeded,pool,{x,0,z},hullOffsets,.02);
                        if(!band.available)continue;
                        PilotedSub candidate;
                        candidate.rigid.body.position=seededArea.local({x,(band.minY+band.maxY)*.5,z});
                        bool allMotors=true;
                        for(Vec offset:motorOffsets)allMotors=allMotors&&
                            bool(FaceCoupling::sample(candidateField,candidate.rigid.body.position+offset,candidateMask));
                        if(allMotors){
                            denserFit=true;denserPosition=candidate.rigid.body.position;
                            denser=candidateField;denserMask=candidateMask;
                            denserDomain=candidateDomain;denserDomainReady=true;
                        }
                    }
            }
        }
    }
    if(denserFit){
        PilotedSub denserHull;denserHull.rigid.body.position=denserPosition;
        FaceHullLoadsReport denserLoads;
        assert(applyFaceHullLoads(denserHull,denser,denserMask,command,denserLoads));
        const auto pressure=advanceStationaryWater(denserDomain,denser,Step,.04,256,192,16,1e-8);
        assert(pressure.accepted&&pressure.final.projection.after<=1e-8);
        std::cout<<"SEEDED_HULL_HALF fit=1 motors="<<denserLoads.actuator.wetThrusters
            <<" wet_cells="<<denserWet<<" domains="<<domainsTested
            <<" divergence="<<pressure.final.projection.after<<std::endl;
    }else{
        std::cout<<"SEEDED_HULL_HALF fit=0 max_wet_cells="<<denserWet
            <<" domains="<<domainsTested<<" domain_ready="<<denserDomainReady<<std::endl;
    }
    std::cout<<"PASS W05 hull thrusters/passive drag on W10 face coupling, W10 pressure/transport, external-load ledger and fail-closed masked stencil\n";
}

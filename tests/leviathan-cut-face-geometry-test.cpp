#include "../src/leviathan-cut-face-geometry.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <source_location>
using namespace scalevr;
using namespace leviathan;
static Vec cutMomentum(const LocalWater& w,const CutFaceGeometry& g){
    Vec p{};for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)p[a]+=g.dualMass[a][i]*w.velocity[i][a];return p;
}
static double cutEnergy(const LocalWater& w,const CutFaceGeometry& g){
    double e=0.;for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)e+=.5*g.dualMass[a][i]*w.velocity[i][a]*w.velocity[i][a];return e;
}
static Vec cutAngularMomentum(const LocalWater& w,const CutFaceGeometry& g,Vec about={}){
    Vec L{};
    for(int z=0;z<LocalWater::Side;++z)
        for(int y=0;y<LocalWater::Side;++y)
            for(int x=0;x<LocalWater::Side;++x){
                const int i=LocalWater::index(x,y,z);
                for(int a=0;a<3;++a){
                    if(!g.faceOpen(a,i))continue;
                    Vec p{};p[a]=g.faceMass(a,i)*w.velocity[i][a];
                    L+=cross(g.dualVolumeCentroid[a][i]-g.waterToWorld-about,p);
                }
            }
    return L;
}
static Vec bodyAngularMomentum(const RigidSwimBody& body,Vec about={}){
    return body.angularMomentum+cross(body.body.position-about,body.body.momentum());
}
static void eq(double a,double b,double tol=1e-10,std::source_location where=std::source_location::current()){
    if(!(std::abs(a-b)<=tol)){
        std::cerr<<"EQ_FAIL line="<<where.line()<<" actual="<<a<<" expected="<<b<<" tol="<<tol<<std::endl;
        std::abort();
    }
}
static void watchedPages(){
    LabWorld world(true);world.base.fill(-2.0);
    for(int i=0;i<4;++i)assert(world.edit({-18,0,-18},-1,{}));
    const WetFootprint wet{-4,4,-10,-2,0};
    LocalWater water(.75,{-4.5,-5.25,-10.5});
    const auto geometry=measureCutFaceGeometry(world,wet,water);
    assert(geometry.valid&&geometry.matches(world,wet,water,{}));
    assert(world.edit({18,0,18},1,{})); // distant page, outside the local wet grid
    assert(geometry.matches(world,wet,water,{}));
    assert(world.edit({0,0,0},1,{10,0,10})); // terrain page intersecting the wet grid
    assert(!geometry.matches(world,wet,water,{}));
}
static void worldIdentity(){
    LabWorld first(true),second(true);
    first.base.fill(-2.0);
    second.base.fill(-1.75); // equal generation counters, different physical terrain
    assert(first.loadGeneration==second.loadGeneration);
    assert(first.pageGeneration==second.pageGeneration);
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater water(1.,{-2,-2.5,-2});
    const auto geometry=measureCutFaceGeometry(first,wet,water);
    assert(geometry.valid&&geometry.matches(first,wet,water,{}));
    assert(!geometry.matches(second,wet,water,{}));
    const auto other=measureCutFaceGeometry(second,wet,water);
    assert(other.valid&&other.matches(second,wet,water,{}));
    assert(!other.matches(first,wet,water,{}));
}
static void flatAnalytic(){
    LabWorld world(true);world.base.fill(-2.);
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater water(1.,{-2,-2.5,-2});
    std::cout<<"FLAT_ANALYTIC"<<std::endl;
    const Box probe{{-.5,-1.,-.5},{.5,0.,.5}};
    const auto complete=measureWetBox(world,wet,probe);
    const auto volumeOnly=measureWetBoxVolume(world,wet,probe);
    assert(complete.valid&&volumeOnly.valid);eq(complete.volume,volumeOnly.volume);
    for(double face:volumeOnly.face)eq(face,0.);
    const auto g=measureCutFaceGeometry(world,wet,water);
    assert(g.valid&&g.matches(world,wet,water,{}));
    const int full=LocalWater::index(1,1,1),surface=LocalWater::index(1,2,1);
    eq(g.dualVolume[0][full],1.);eq(g.dualMass[0][full],water.density);
    eq(g.apertureArea[0][full],1.);eq(g.apertureFraction[0][full],1.);
    eq(g.dualVolume[0][surface],.5);eq(g.dualMass[0][surface],water.density*.5);
    eq(g.apertureArea[0][surface],.5);eq(g.apertureFraction[0][surface],.5);
    LocalWater surfaceWater(1.,{-2,-2,-2});
    const auto surfaceGeometry=measureCutFaceGeometry(world,wet,surfaceWater);assert(surfaceGeometry.valid);
    const int freeSurface=LocalWater::index(1,1,1); // y=0 face
    eq(surfaceGeometry.dualVolume[1][freeSurface],.5);
    eq(surfaceGeometry.apertureArea[1][freeSurface],1.);
    assert(surfaceGeometry.faceOpen(1,freeSurface)); // atmospheric boundary, not a wall
    LocalWater bedWater(1.,{-2,-3,-2});
    const auto bed=measureCutFaceGeometry(world,wet,bedWater);assert(bed.valid);
    const int bedFace=LocalWater::index(1,0,1);
    eq(bed.dualVolume[1][bedFace],.5);eq(bed.apertureArea[1][bedFace],0.);
    assert(!bed.faceOpen(1,bedFace));
    const int airFace=LocalWater::index(1,3,1);
    eq(bed.dualMass[1][airFace],0.);eq(bed.apertureArea[1][airFace],0.);
    assert(!bed.faceOpen(1,airFace));
    const int edge=LocalWater::index(4,1,1); // x-positive face lies on x=3
    assert(g.lateralBoundary[0][edge]&&g.apertureArea[0][edge]>0.);
    assert(!g.faceOpen(0,edge));
    // W10 owns interpolation weights. W02 replaces only the geometric
    // diagonal inverse mass using those exact ids/weights.
    std::cout<<"FACE_SAMPLE"<<std::endl;
    const auto sample=FaceCoupling::sample(water,Vec{0,-.5,-.5},FaceMask{});
    assert(sample);
    const auto inverse=g.inverseMass(*sample);assert(inverse);
    eq(inverse->y,sample->inverseMass.y);
    assert(inverse->x>sample->inverseMass.x&&inverse->z>sample->inverseMass.z);
    // Exercise W10's actual point-impulse kernel with W02's cut dual masses.
    // Momentum and kinetic work are measured using the same face masses.
    LocalWater exchanged=water;
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(g.faceOpen(a,i))
            exchanged.velocity[i][a]=.01*(a+1)+.0003*(i%19)-.0002*(i%7);
    RigidSwimBody body;body.body.position={0,-.5,-.5};
    body.body.velocity={.03,-.02,.01};body.angularMomentum={.01,.02,-.01};
    const FaceMask noCellMask{};
    const Vec momentumBefore=body.body.momentum()+cutMomentum(exchanged,g);
    const double energyBefore=body.energy()+cutEnergy(exchanged,g);
    const Vec angularBefore=bodyAngularMomentum(body)+cutAngularMomentum(exchanged,g);
    const auto legacyBefore=bodyAngularMomentum(body)+FaceCoupling::angularMomentum(exchanged,{},noCellMask);
    const auto measuredBefore=FaceCoupling::angularMomentum(exchanged,{},noCellMask,g);
    assert(measuredBefore);
    assert(length(*measuredBefore-cutAngularMomentum(exchanged,g))<1e-12);
    assert(length(legacyBefore-(bodyAngularMomentum(body)+*measuredBefore))>1e-5);
    const auto exchange=FaceCoupling::point(body,exchanged,{},Vec{1,0,0},.05,.1,noCellMask,g);
    assert(exchange.accepted&&exchange.work>0.&&exchange.energyResidual<1e-10);
    const Vec momentumAfter=body.body.momentum()+cutMomentum(exchanged,g);
    const double energyAfter=body.energy()+cutEnergy(exchanged,g);
    const Vec angularAfter=bodyAngularMomentum(body)+cutAngularMomentum(exchanged,g);
    const auto measuredAfter=FaceCoupling::angularMomentum(exchanged,{},noCellMask,g);
    assert(measuredAfter);
    assert(length(*measuredAfter-cutAngularMomentum(exchanged,g))<1e-12);
    assert(length(angularAfter-angularBefore)<1e-9);
    const auto legacyAfter=bodyAngularMomentum(body)+FaceCoupling::angularMomentum(exchanged,{},noCellMask);
    assert(length(legacyAfter-legacyBefore)>1e-6);
    assert(length(momentumAfter-momentumBefore)<1e-10);
    eq(energyAfter-energyBefore,exchange.work-exchange.dissipated,1e-10);
    auto stale=exchanged;stale.origin.x+=.01;
    assert(!FaceCoupling::angularMomentum(stale,{},noCellMask,g));
    assert(!FaceCoupling::sample(stale,Vec{0,-.5,-.5},FaceMask{},g));
    for(int a=0;a<3;++a){
        double expected=0.;
        for(int k=0;k<8;++k){
            const int i=sample->id[a][k];const double w=sample->weight[a][k];
            if(w==0.)continue;
            assert(g.faceOpen(a,i));expected+=w*w/g.dualMass[a][i];
        }
        eq((*inverse)[a],expected);
    }
    // A fully submerged, uniform patch reduces exactly to W10's original
    // rho*h^3 face mass and inverse-mass result.
    LocalWater fullWater(1.,{-2,-3,-2});
    const auto fullGeometry=measureCutFaceGeometry(world,wet,fullWater);assert(fullGeometry.valid);
    const auto fullSample=FaceCoupling::sample(fullWater,Vec{0,-1,-.5},FaceMask{});
    assert(fullSample);const auto fullInverse=fullGeometry.inverseMass(*fullSample);assert(fullInverse);
    eq(fullInverse->x,fullSample->inverseMass.x);eq(fullInverse->y,fullSample->inverseMass.y);
    eq(fullInverse->z,fullSample->inverseMass.z);
}
static void construction(){
    std::cout<<"CONSTRUCTION"<<std::endl;
    LabWorld world(true);world.base.fill(-2.);
    for(int i=0;i<4;++i)assert(world.edit({-18,0,-18},-1,{}));
    const int id=(TerrainRadius+1)*GridSide+TerrainRadius+1;
    assert(world.build(id,1,{20,0,20}));
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater water(.5,{.75,-2,1});
    const auto g=measureCutFaceGeometry(world,wet,water);assert(g.valid);
    const int face=LocalWater::index(0,0,0); // x=1.25, through the authored block
    eq(g.dualVolume[0][face],.045);
    eq(g.dualMass[0][face],water.density*.045);
    eq(g.apertureArea[0][face],.05);
    assert(g.faceOpen(0,face));
    const auto saved=world.encode();
    assert(world.build(id,-1,{20,0,20}));
    assert(!g.matches(world,wet,water,{}));
    assert(world.decode(saved)&&!g.matches(world,wet,water,{})); // reload invalidates cached geometry even when bytes match
}
static void seededQuestPool(){
    std::cout<<"SEEDED_POOL"<<std::endl;
    LabWorld world(true);
    const double surface=[&]{
        double high=-1e30;
        for(int z=-10;z<=-2;++z)for(int x=-4;x<=4;++x)
            high=std::max(high,world.base[(z+TerrainRadius)*GridStride+x+TerrainRadius]);
        return high+1.35;
    }();
    const WetFootprint wet{-4,4,-10,-2,surface};
    LocalWater water(1.5,{-9,-15,-15});
    const Vec offset{0,surface,0};
    const auto unchanged=world.encode();
    const auto g=measureCutFaceGeometry(world,wet,water);assert(g.valid);
    assert(!g.matches(world,wet,water,offset)); // offset is part of the cache key
    const auto gw=measureCutFaceGeometry(world,wet,water,offset);assert(gw.valid&&gw.matches(world,wet,water,offset));
    double volume=0;unsigned positiveCells=0,partialCells=0;
    std::array<unsigned,3> open{},partialArea{},partialMass{};
    std::array<double,3> dualVolumeSum{};
    const auto zeroVolume=gw.zeroVolumeCells();
    for(int i=0;i<LocalWater::Count;++i){
        const double v=gw.cellVolume[i];volume+=v;
        assert(zeroVolume[i]==!(v>0.));
        if(v>1e-10)++positiveCells;
        if(v>1e-10&&v<water.cellSize*water.cellSize*water.cellSize-1e-10)++partialCells;
        for(int a=0;a<3;++a){
            const double m=gw.dualMass[a][i],area=gw.apertureArea[a][i];
            dualVolumeSum[a]+=gw.dualVolume[a][i];
            assert(std::isfinite(m)&&m>=0&&m<=water.density*std::pow(water.cellSize,3)*(1+1e-10));
            assert(std::isfinite(area)&&area>=0&&area<=water.cellSize*water.cellSize*(1+1e-10));
            if(gw.faceOpen(a,i))++open[a];
            if(area>1e-10&&area<water.cellSize*water.cellSize-1e-10)++partialArea[a];
            if(m>1e-10&&m<water.density*std::pow(water.cellSize,3)-1e-10)++partialMass[a];
        }
    }
    assert(volume>0&&positiveCells>0&&partialCells>0);
    for(int a=0;a<3;++a){
        assert(open[a]>0&&partialArea[a]>0&&partialMass[a]>0);
        eq(dualVolumeSum[a],volume,1e-8); // each axis partitions the same water volume
    }
    const FaceMask noCellMask{};
    unsigned supported=0;
    for(double y=-3.;y<0.;y+=.25)for(double z=-9.;z<-2.;z+=.5)for(double x=-3.5;x<4.;x+=.5){
        const auto s=FaceCoupling::sample(water,{x,y,z},noCellMask);
        if(s&&gw.inverseMass(*s))++supported;
    }
    std::cout<<"SEEDED_QUEST_CUT volume_m3="<<volume<<" positive_cells="<<positiveCells
        <<" partial_cells="<<partialCells<<std::endl;
    for(int a=0;a<3;++a)std::cout<<"component="<<a<<" open_faces="<<open[a]
        <<" partial_area="<<partialArea[a]<<" partial_dual_mass="<<partialMass[a]<<std::endl;
    std::cout<<"W10_staggered_supported_samples_h1.5="<<supported<<std::endl;
    // Same world and water footprint, refined native-compatible 0.75m patch.
    // This is a compatibility experiment, not a production resolution change.
    LocalWater refined(.75,{-4.5,-5.25,-10.5});
    const auto geometryStart=std::chrono::steady_clock::now();
    const auto fine=measureCutFaceGeometry(world,wet,refined,offset);assert(fine.valid);
    const double geometryMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-geometryStart).count();
    double fineVolume=0.;unsigned finePositive=0,finePartial=0;
    std::array<unsigned,3> fineOpen{},finePartialArea{},finePartialMass{};
    std::array<double,3> fineDualVolumeSum{};
    for(int i=0;i<LocalWater::Count;++i){
        const double v=fine.cellVolume[i];fineVolume+=v;
        if(v>1e-10)++finePositive;
        if(v>1e-10&&v<refined.cellSize*refined.cellSize*refined.cellSize-1e-10)++finePartial;
        for(int a=0;a<3;++a){
            const double m=fine.dualMass[a][i],area=fine.apertureArea[a][i];
            fineDualVolumeSum[a]+=fine.dualVolume[a][i];
            if(fine.faceOpen(a,i))++fineOpen[a];
            if(area>1e-10&&area<refined.cellSize*refined.cellSize-1e-10)++finePartialArea[a];
            if(m>1e-10&&m<refined.density*std::pow(refined.cellSize,3)-1e-10)++finePartialMass[a];
        }
    }
    unsigned fineSupported=0,clearPalmStencils=0;
    std::optional<Vec> firstClearPalm;
    const SwimTerrainContact contact{world};
    for(double y=-4.5;y<0.;y+=.125)for(double z=-9.75;z<-2.;z+=.25)for(double x=-4.25;x<4.;x+=.25){
        const Vec p{x,y,z};
        const auto sample=FaceCoupling::sample(refined,p,FaceMask{},fine);
        if(sample&&fine.inverseMass(*sample)){
            ++fineSupported;
            const Vec wp=p+offset;
            const Vec r{.05,.05,.05};
            const auto clearance=wetClearance(world,wet,{wp-r,wp+r});
            if(palmImmersion(p,-4,4,-10,-2)>0.&&clearance.valid&&clearance.insideFootprint&&
               contact.admitPalm(wp)){
                ++clearPalmStencils;if(!firstClearPalm)firstClearPalm=p;
            }
        }
    }
    const std::array<Vec,2> candidatePalms{{{-.75,-.85,-5.7},{.2,-.85,-5.7}}};
    unsigned supportedHands=0;
    for(Vec p:candidatePalms){const auto sample=FaceCoupling::sample(refined,p,FaceMask{},fine);if(sample&&fine.inverseMass(*sample))++supportedHands;}
    unsigned dualHandPoses=0;std::optional<Vec> firstDualHandPose;
    const std::array<Vec,2> offsets{{{-.30,.10,.30},{.65,.10,.30}}};
    for(double cy=-4.5;cy<-.5;cy+=.25)for(double cz=-9.5;cz<-2.5;cz+=.25)
        for(double cx=-3.5;cx<3.;cx+=.25){
            bool both=true;
            for(Vec handOffset:offsets){
                const Vec p{cx+handOffset.x,cy+handOffset.y,cz+handOffset.z};
                const Vec wp=p+offset;
                const auto sample=FaceCoupling::sample(refined,p,FaceMask{},fine);
                const auto clearance=wetClearance(world,wet,{wp-Vec{.05,.05,.05},wp+Vec{.05,.05,.05}});
                if(!sample||!fine.inverseMass(*sample)||palmImmersion(p,-4,4,-10,-2)<=0.||
                   !clearance.valid||!clearance.insideFootprint||!contact.admitPalm(wp)){both=false;break;}
            }
            if(both){++dualHandPoses;if(!firstDualHandPose)firstDualHandPose=Vec{cx,cy,cz};}
        }
    std::cout<<"SEEDED_QUEST_FINE volume_m3="<<fineVolume<<" positive_cells="<<finePositive
        <<" partial_cells="<<finePartial<<" open_faces_xyz="<<fineOpen[0]<<","<<fineOpen[1]<<","<<fineOpen[2]
        <<" partial_area_xyz="<<finePartialArea[0]<<","<<finePartialArea[1]<<","<<finePartialArea[2]
        <<" partial_mass_xyz="<<finePartialMass[0]<<","<<finePartialMass[1]<<","<<finePartialMass[2]
        <<" W10_supported_stencils="<<fineSupported<<" clear_palm_stencils="<<clearPalmStencils
        <<" first_clear_palm="<<(firstClearPalm?firstClearPalm->x:999.)<<","<<(firstClearPalm?firstClearPalm->y:999.)<<","<<(firstClearPalm?firstClearPalm->z:999.)
        <<" geometry_build_ms="<<geometryMs<<" candidate_hands="<<supportedHands<<" dual_hand_poses="<<dualHandPoses
        <<" first_dual_pose="<<(firstDualHandPose?firstDualHandPose->x:999.)<<","<<(firstDualHandPose?firstDualHandPose->y:999.)<<","<<(firstDualHandPose?firstDualHandPose->z:999.)
        <<std::endl;
    assert(std::abs(fineVolume-volume)<1e-8&&finePositive>0&&finePartial>0&&fineSupported>0&&clearPalmStencils>0&&dualHandPoses>0);
    for(int a=0;a<3;++a)eq(fineDualVolumeSum[a],fineVolume,1e-8);
    // Two real palm offsets from one admitted body pose exchange momentum
    // with the same seeded cut-face field in one shared trial.
    assert(firstDualHandPose&&fine.matches(world,wet,refined,offset));
    LocalWater handField=refined;RigidSwimBody handBody;handBody.body.position=*firstDualHandPose;
    handBody.body.velocity={.03,-.02,.01};handBody.angularMomentum={.01,.02,-.01};
    const Vec handMomentumBefore=handBody.body.momentum()+cutMomentum(handField,fine);
    const Vec handAngularBefore=bodyAngularMomentum(handBody)+cutAngularMomentum(handField,fine);
    const double handEnergyBefore=handBody.energy()+cutEnergy(handField,fine);
    double handWork=0.,handDissipation=0.;std::array<double,2> handImpulses{};
    for(int i=0;i<2;++i){
        const Vec contact=handBody.body.position+offsets[i];
        const auto sample=FaceCoupling::sample(handField,contact,FaceMask{},fine);
        assert(sample);
        for(int a=0;a<3;++a){
            const int b1=(a+1)%3,b2=(a+2)%3;
            Vec centroid{};
            for(int k=0;k<8;++k)if(sample->weight[a][k]!=0.){
                const int id=sample->id[a][k];
                centroid+=(fine.dualVolumeCentroid[a][id]-fine.waterToWorld)*sample->weight[a][k];
                assert(sample->weight[a][k]>=0.);
            }
            eq(centroid[b1],contact[b1],1e-10);
            eq(centroid[b2],contact[b2],1e-10);
        }
        const auto exchange=FaceCoupling::point(handBody,handField,offsets[i],Vec{0,0,-1},.01,.05,FaceMask{},fine);
        assert(exchange.accepted);handImpulses[i]=length(exchange.impulse);
        handWork+=exchange.work;handDissipation+=exchange.dissipated;
    }
    const Vec handMomentumAfter=handBody.body.momentum()+cutMomentum(handField,fine);
    const Vec handAngularAfter=bodyAngularMomentum(handBody)+cutAngularMomentum(handField,fine);
    const double handEnergyAfter=handBody.energy()+cutEnergy(handField,fine);
    const double handAngularResidual=length(handAngularAfter-handAngularBefore);
    assert(length(handMomentumAfter-handMomentumBefore)<1e-10);
    assert(handAngularResidual<1e-9);
    eq(handEnergyAfter-handEnergyBefore,handWork-handDissipation,1e-10);
    std::cout<<"DUAL_PALM_EXCHANGE impulses_Ns="<<handImpulses[0]<<","<<handImpulses[1]
        <<" work_J="<<handWork<<" momentum_residual_Ns="<<length(handMomentumAfter-handMomentumBefore)
        <<" angular_residual_Nms="<<handAngularResidual
        <<" energy_residual_J="<<(handEnergyAfter-handEnergyBefore-handWork+handDissipation)<<std::endl;
    assert(world.encode()==unchanged);

    // The prepared moment stencil must reject an unsupported point before
    // either the actor or the field is mutated.
    std::optional<Vec> unsupportedPoint;
    for(double y=-4.5;y<-1.&&!unsupportedPoint;y+=.25)
        for(double z=-9.5;z<-2.5&&!unsupportedPoint;z+=.25)
            for(double x=-4.;x<3.5&&!unsupportedPoint;x+=.25){
                const Vec p{x,y,z};
                if(faceStencil(handField,p)&&!FaceCoupling::sample(handField,p,FaceMask{},fine))
                    unsupportedPoint=p;
            }
    assert(unsupportedPoint);
    RigidSwimBody rejectedBody=handBody;
    rejectedBody.body.position=*unsupportedPoint;
    rejectedBody.body.velocity={0.,0.,.1};
    LocalWater rejectedField=handField;
    const auto rejectedBodyBefore=rejectedBody;
    const auto rejectedFieldBefore=rejectedField.velocity;
    const auto rejectedExchange=FaceCoupling::point(rejectedBody,rejectedField,{},Vec{0,0,-1},
        .01,.05,FaceMask{},fine);
    assert(!rejectedExchange.accepted);
    assert(rejectedBody.body.position==rejectedBodyBefore.body.position&&
           rejectedBody.body.velocity==rejectedBodyBefore.body.velocity&&
           rejectedBody.angularMomentum==rejectedBodyBefore.angularMomentum);
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        assert(rejectedField.velocity[i][a]==rejectedFieldBefore[i][a]);
    std::cout<<"MOMENT_STENCIL unsupported_rejected=1 no_partial_mutation=1"<<std::endl;
}
static void momentStencilContinuity(){
    std::cout<<"MOMENT_STENCIL_CONTINUITY"<<std::endl;
    LabWorld world(true);world.base.fill(-10.);
    const WetFootprint wet{-10,10,-10,10,1.};
    LocalWater water(.75,{-4.5,-5.25,-10.5});
    const auto geometry=measureCutFaceGeometry(world,wet,water);
    assert(geometry.valid&&geometry.matches(world,wet,water,{}));
    LocalWater field=water;const FaceMask clear{};
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)if(geometry.faceOpen(a,i)){
        const int b1=(a+1)%3,b2=(a+2)%3;
        const Vec r=geometry.dualVolumeCentroid[a][i]-geometry.waterToWorld;
        field.velocity[i][a]=.2+.07*r[b1]-.03*r[b2];
    }
    const Vec contact=water.origin+Vec{5.5,4.5,5.5}*water.cellSize;
    double maxError=0.;unsigned crossings=0;
    for(int a=0;a<3;++a){
        const int b1=(a+1)%3,b2=(a+2)%3;
        const double q=(contact[b1]-water.origin[b1])/water.cellSize;
        const double boundary=std::round(q-.5)+.5,delta=1e-6;
        Vec minus=contact,plus=contact;
        minus[b1]=water.origin[b1]+(boundary-delta)*water.cellSize;
        plus[b1]=water.origin[b1]+(boundary+delta)*water.cellSize;
        const auto legacy=sampleFaces(field,clear,minus);
        const auto sm=FaceCoupling::sample(field,minus,clear,geometry);
        const auto sp=FaceCoupling::sample(field,plus,clear,geometry);
        assert(legacy&&sm&&sp);
        for(int k=0;k<8;++k)eq(sm->weight[a][k],legacy->weight[a][k],1e-14);
        const double expectedM=.2+.07*minus[b1]-.03*minus[b2];
        const double expectedP=.2+.07*plus[b1]-.03*plus[b2];
        const double errorM=std::abs(sm->velocity[a]-expectedM);
        const double errorP=std::abs(sp->velocity[a]-expectedP);
        maxError=std::max({maxError,errorM,errorP});
        assert(errorM<1e-10&&errorP<1e-10);
        assert(std::abs((sp->velocity[a]-sm->velocity[a])-(expectedP-expectedM))<1e-10);
        ++crossings;
    }
    assert(crossings==3);
    std::cout<<"full_cell_crossings="<<crossings<<" max_linear_field_error="<<maxError
        <<" original_trilinear_weights_preserved=1"<<std::endl;
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    worldIdentity();watchedPages();flatAnalytic();construction();seededQuestPool();momentStencilContinuity();
    std::cout<<"PASS cut-face dual volumes, aperture continuity, W10 stencil inverse mass, terrain construction, actual Quest pool"<<std::endl;
}

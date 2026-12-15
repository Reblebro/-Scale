#include "../src/leviathan-native-human-support.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static TrackedPalms hands(){
    return {TrackedPalm{{-.30,.25,-.25},{0,0,1},{-.30,.25,-.25}},
            TrackedPalm{{.30,.25,-.25},{0,0,1},{.30,.25,-.25}}};
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    scalevr::LabWorld world(true);WaterArea area(world);TrackedSwimmer swimmer;
    assert(swimmer.enableSharedTerrainWater(world,area));
    std::optional<RigidSwimBody> supportedBody,unsupportedBody;
    unsigned waterColumns=0,wetCandidates=0,supportedCandidates=0,unsupportedCandidates=0;
    unsigned comSupportedCandidates=0;
    double bestMissing=std::numeric_limits<double>::infinity();Vec bestPosition{};
    for(double z=-9.5;z<=-2.5;z+=.15)
        for(double x=-3.5;x<=3.5;x+=.15)
            for(double y=-1.8;y<=-.2;y+=.15){
                const Vec local{x,y,z},worldPoint=area.world(local);
                if(!canonicalWaterColumn(world,worldPoint,area.surface))continue;
                ++waterColumns;RigidSwimBody body;body.body.position=local;
                const auto q=nativeHumanFaceSupport(body,body,swimmer.water,area,world,
                                                     swimmer.sharedDomain.excluded());
                if(!q.wetSections)continue;
                ++wetCandidates;
                if(q.missingCenters==0)++comSupportedCandidates;
                const double missing=double(q.missingCenters);
                if(missing<bestMissing){bestMissing=missing;bestPosition=local;}
                if(q.supported){++supportedCandidates;if(!supportedBody)supportedBody=body;}
                else{++unsupportedCandidates;if(!unsupportedBody)unsupportedBody=body;}
            }
    assert(waterColumns>0&&wetCandidates>0&&supportedBody&&unsupportedBody);
    if(supportedBody){
        const auto good=nativeHumanFaceSupport(*supportedBody,*supportedBody,swimmer.water,area,world,
                                                swimmer.sharedDomain.excluded());
        assert(good.supported&&good.wetSections>0);
    }
    const auto bad=nativeHumanFaceSupport(*unsupportedBody,*unsupportedBody,swimmer.water,area,world,
                                           swimmer.sharedDomain.excluded());
    const auto path=nativeHumanFaceSupport(*supportedBody,*unsupportedBody,swimmer.water,area,world,
                                            swimmer.sharedDomain.excluded());
    assert(!bad.supported&&bad.wetSections>0&&bad.missingCenters>0);
    assert(!path.supported&&path.missingCenters>0);
    // Unsupported wet COM is now a rejected transaction. The staged actor
    // and every fluid cell remain exactly at their accepted pre-tick state.
    swimmer.swimmer.rigid=*unsupportedBody;
    swimmer.swimmer.rigid.body.velocity={0,0,-.1};
    const auto before=swimmer.swimmer.rigid;
    const auto fieldBefore=swimmer.water;
    const auto c=hands();const std::array<Vec,2> sweep{};
    const bool unsupportedAccepted=swimmer.tick(area,c,sweep,&world);
    assert(!unsupportedAccepted&&swimmer.sharedDomainTicks==0&&swimmer.sharedSupportRejects==1);
    assert(swimmer.sharedSupportMissingCenters>0);
    assert(swimmer.swimmer.rigid.body.position==before.body.position);
    assert(swimmer.swimmer.rigid.body.velocity==before.body.velocity);
    assert(swimmer.swimmer.rigid.angularMomentum==before.angularMomentum);
    assert(swimmer.water.velocity==fieldBefore.velocity);
    assert(!nativeHumanFaceSupport(before,swimmer.swimmer.rigid,swimmer.water,area,world,
                                   swimmer.sharedDomain.excluded()).supported);
    // A separately certified pose still completes the same production tick.
    TrackedSwimmer acceptedSwimmer;
    assert(acceptedSwimmer.enableSharedTerrainWater(world,area));
    acceptedSwimmer.swimmer.rigid=*supportedBody;
    acceptedSwimmer.swimmer.rigid.body.velocity={0,0,-.01};
    const auto supportedBefore=acceptedSwimmer.swimmer.rigid;
    const bool supportedAccepted=acceptedSwimmer.tick(area,c,sweep,&world);
    assert(supportedAccepted&&acceptedSwimmer.sharedDomainTicks==1&&acceptedSwimmer.sharedSupportRejects==0);
    assert(nativeHumanFaceSupport(supportedBefore,acceptedSwimmer.swimmer.rigid,acceptedSwimmer.water,area,world,
                                  acceptedSwimmer.sharedDomain.excluded()).supported);
    const Vec fieldSample{-.05,-.775,-6.05};
    const Vec sampleWorld=area.world(fieldSample);
    const auto sampleBed=world.height(sampleWorld);
    const bool sampleColumn=canonicalWaterColumn(world,sampleWorld,area.surface);
    const bool sampleFace=bool(FaceCoupling::sample(swimmer.water,fieldSample,swimmer.sharedDomain.excluded()));
    const bool sampleBlocked=swimSectionBlocked(world,sampleWorld,.01);
    std::cout<<"W07_REFERENCE_SAMPLE local_y="<<fieldSample.y<<" world_y="<<sampleWorld.y
        <<" bed_y="<<(sampleBed?*sampleBed:std::numeric_limits<double>::quiet_NaN())
        <<" canonical_column="<<sampleColumn<<" center_blocked="<<sampleBlocked
        <<" face_supported="<<sampleFace<<'\n';
    std::cout<<"BODY_FACE_SUPPORT water_columns="<<waterColumns
        <<" wet_body_candidates="<<wetCandidates
        <<" fully_supported_candidates="<<supportedCandidates
        <<" COM_supported_candidates="<<comSupportedCandidates
        <<" unsupported_candidates="<<unsupportedCandidates
        <<" best_missing_count="<<bestMissing
        <<" best_local="<<bestPosition.x<<","<<bestPosition.y<<","<<bestPosition.z
        <<" unsupported_COM_samples="<<bad.missingCenters
        <<" crossing_path_missing_COM_samples="<<path.missingCenters
        <<" existing_tick_accepted_without_stencil="<<currentlyAccepted
        <<" ticks="<<swimmer.sharedDomainTicks<<'\n';
    std::cout<<"PASS production COM support gate rejects unsupported tick atomically and accepts supported wet pose\n";
}

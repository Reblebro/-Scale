#include "../src/leviathan-native-human-section-support.hpp"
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
    std::optional<RigidSwimBody> unsupportedBody;
    unsigned waterColumns=0,wetCandidates=0,supportedCandidates=0,unsupportedCandidates=0;
    double bestMissing=std::numeric_limits<double>::infinity();Vec bestPosition{};
    for(double z=-9.5;z<=-2.5;z+=.15)
        for(double x=-3.5;x<=3.5;x+=.15)
            for(double y=-1.8;y<=-.2;y+=.15){
                const Vec local{x,y,z},worldPoint=area.world(local);
                if(!canonicalWaterColumn(world,worldPoint,area.surface))continue;
                ++waterColumns;RigidSwimBody body;body.body.position=local;
                const auto q=nativeHumanSectionFaceSupport(body,body,swimmer.water,area,world,
                                                            swimmer.sharedDomain.excluded());
                if(!q.wetSections)continue;
                ++wetCandidates;
                if(q.supported)++supportedCandidates;
                else{++unsupportedCandidates;if(!unsupportedBody)unsupportedBody=body;}
                const double missing=double(q.missingSections);
                if(missing<bestMissing){bestMissing=missing;bestPosition=local;}
            }
    assert(waterColumns>0&&wetCandidates>0&&unsupportedBody);
    const auto bad=nativeHumanSectionFaceSupport(*unsupportedBody,*unsupportedBody,
        swimmer.water,area,world,swimmer.sharedDomain.excluded());
    assert(!bad.supported&&bad.wetSections>0&&bad.missingSections>0);
    // The current W12 consumer increments unsupportedBody but still commits
    // this same wet swimmer and advances its shared terrain field.
    swimmer.swimmer.rigid=*unsupportedBody;
    swimmer.swimmer.rigid.body.velocity={0,0,-.1};
    const bool accepted=swimmer.tick(area,hands(),std::array<Vec,2>{},&world);
    assert(accepted&&swimmer.sharedDomainTicks==1&&swimmer.sharedUnsupportedBodySamples>0);
    const Vec reference{-.05,-.775,-6.05};
    const auto referenceFace=FaceCoupling::sample(swimmer.water,reference,swimmer.sharedDomain.excluded());
    std::cout<<"SECTION_FACE_SUPPORT water_columns="<<waterColumns
        <<" wet_body_candidates="<<wetCandidates
        <<" complete_section_support="<<supportedCandidates
        <<" partial_or_missing_support="<<unsupportedCandidates
        <<" best_missing_sections="<<bestMissing
        <<" best_local="<<bestPosition.x<<","<<bestPosition.y<<","<<bestPosition.z
        <<" runtime_unsupported_sections="<<swimmer.sharedUnsupportedBodySamples
        <<" runtime_tick_accepted="<<accepted
        <<" reference_COM_face_supported="<<bool(referenceFace)
        <<" ticks="<<swimmer.sharedDomainTicks<<'\n';
    std::cout<<"PASS W12 distributed-drag section-support witness; records accepted partial fluid coupling\n";
}

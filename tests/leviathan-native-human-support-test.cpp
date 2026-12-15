#include "../src/leviathan-native-human-support.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static TrackedPalms hands(){
    return {TrackedPalm{{-.30,.25,-.25},{0,0,1},{-.30,.25,-.25}},
            TrackedPalm{{.30,.25,-.25},{0,0,1},{.30,.25,-.25}}};
}
static std::optional<RigidSwimBody> findBody(const scalevr::LabWorld& world,
    const WaterArea& area,const TrackedSwimmer& swimmer,bool requireSupport){
    for(double z=-9.5;z<=-2.5;z+=.15)
        for(double x=-3.5;x<=3.5;x+=.15)
            for(double y=-1.8;y<=-.2;y+=.15){
                const Vec local{x,y,z},worldPoint=area.world(local);
                if(!canonicalWaterColumn(world,worldPoint,area.surface))continue;
                RigidSwimBody body;body.body.position=local;
                const auto q=nativeHumanFaceSupport(body,body,swimmer.water,area,world,
                                                     swimmer.sharedDomain.excluded());
                if(q.wetSections&&q.supported==requireSupport)return body;
            }
    return {};
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    scalevr::LabWorld world(true);WaterArea area(world);TrackedSwimmer swimmer;
    assert(swimmer.enableSharedTerrainWater(world,area));
    const auto inside=findBody(world,area,swimmer,true);
    const auto outside=findBody(world,area,swimmer,false);
    assert(inside&&outside);
    const auto good=nativeHumanFaceSupport(*inside,*inside,swimmer.water,area,world,
                                            swimmer.sharedDomain.excluded());
    const auto bad=nativeHumanFaceSupport(*outside,*outside,swimmer.water,area,world,
                                           swimmer.sharedDomain.excluded());
    assert(good.supported&&good.wetSections>0&&good.missingSections==0&&good.missingCenters==0);
    assert(!bad.supported&&bad.wetSections>0&&
           (bad.missingSections>0||bad.missingCenters>0));
    const auto path=nativeHumanFaceSupport(*inside,*outside,swimmer.water,area,world,
                                            swimmer.sharedDomain.excluded());
    assert(!path.supported);
    // Demonstrate the existing runtime gap without altering its source:
    // an unsupported wet body currently advances because absent COM/palm
    // stencils are treated as omitted loads rather than a failed tick.
    swimmer.swimmer.rigid=*outside;
    swimmer.swimmer.rigid.body.velocity={0,0,-.1};
    const auto before=swimmer.swimmer.rigid;
    const auto c=hands();const std::array<Vec,2> sweep{};
    const bool currentlyAccepted=swimmer.tick(area,c,sweep,&world);
    assert(currentlyAccepted&&swimmer.sharedDomainTicks==1);
    assert(!nativeHumanFaceSupport(before,swimmer.swimmer.rigid,swimmer.water,area,world,
                                   swimmer.sharedDomain.excluded()).supported);
    std::cout<<"BODY_FACE_SUPPORT inside_wet_sections="<<good.wetSections
        <<" outside_missing_sections="<<bad.missingSections
        <<" outside_missing_centers="<<bad.missingCenters
        <<" path_missing_sections="<<path.missingSections
        <<" path_missing_centers="<<path.missingCenters
        <<" existing_tick_accepted_without_stencil="<<currentlyAccepted
        <<" ticks="<<swimmer.sharedDomainTicks<<'\n';
    std::cout<<"PASS read-only whole-body face support witness; confirms fail-open runtime case for W07 integration\n";
}

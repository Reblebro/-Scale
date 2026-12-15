#pragma once
#include "leviathan-quest-swim.hpp"
#include "leviathan-face-coupling.hpp"
#include "leviathan-native-wet.hpp"

namespace leviathan {
// Diagnostic mirror of sampleFaces. It does not alter the force path; it
// distinguishes a missing lattice halo from a terrain-masked face stencil.
enum class NativeStencilFailure : unsigned {None=0,Outside=1,Masked=2,NonFinite=4,NoMass=8};
struct NativeAxisStencil {
    NativeStencilFailure failure=NativeStencilFailure::None;
    unsigned positiveNodes{},maskedNodes{};
};
struct NativeFaceStencil {
    bool supported{};
    std::array<NativeAxisStencil,3> axis{};
};
inline NativeFaceStencil inspectNativeFaceStencil(
    const LocalWater& water,const FaceMask& solid,Vec at){
    NativeFaceStencil out;
    if(!finite(at)||!water.validMetadata())return out;
    const Vec cell=(at-water.origin)/water.cellSize;
    if(!finite(cell))return out;
    constexpr int S=LocalWater::Side;
    for(int a=0;a<3;++a){
        Vec q=cell-Vec{.5,.5,.5};q[a]-=.5;
        int lo[3];double f[3];
        bool outside=false;
        for(int d=0;d<3;++d){
            if(q[d]<0.||q[d]>S-1){outside=true;break;}
            lo[d]=std::min(int(std::floor(q[d])),S-2);f[d]=q[d]-lo[d];
        }
        if(outside){out.axis[a].failure=NativeStencilFailure::Outside;continue;}
        double inverseMass=0.;
        for(int k=0;k<8;++k){
            const int bit[3]={k&1,(k>>1)&1,(k>>2)&1};
            const int i=LocalWater::index(lo[0]+bit[0],lo[1]+bit[1],lo[2]+bit[2]);
            const double w=(bit[0]?f[0]:1-f[0])*(bit[1]?f[1]:1-f[1])*(bit[2]?f[2]:1-f[2]);
            if(w==0.)continue;
            ++out.axis[a].positiveNodes;
            if(solid[i]||solid[WaterFlow::neighbor(i,a,1)]){
                ++out.axis[a].maskedNodes;out.axis[a].failure=NativeStencilFailure::Masked;
                continue;
            }
            if(!std::isfinite(water.velocity[i][a])){
                out.axis[a].failure=NativeStencilFailure::NonFinite;continue;
            }
            inverseMass+=w*w/water.cellMass;
        }
        if(out.axis[a].failure==NativeStencilFailure::None&&
           (!std::isfinite(inverseMass)||inverseMass<=0.))
            out.axis[a].failure=NativeStencilFailure::NoMass;
    }
    out.supported=std::all_of(out.axis.begin(),out.axis.end(),
        [](const NativeAxisStencil& q){return q.failure==NativeStencilFailure::None;});
    return out;
}
struct NativeHumanSectionStencil {
    bool wet{},supported{};
    double displacedFraction{};
    Vec localPoint{};
    NativeFaceStencil face{};
};
struct NativeHumanStencilReport {
    unsigned wetSections{},supportedSections{},unsupportedSections{};
    unsigned outsideAxes{},maskedAxes{},nonFiniteAxes{},noMassAxes{};
    double wetFraction{};
    std::array<NativeHumanSectionStencil,HumanVolume.size()> section{};
};
inline NativeHumanStencilReport inspectNativeHumanSectionStencils(
    const RigidSwimBody& body,const LocalWater& water,const WaterArea& area,
    const scalevr::LabWorld& world,const FaceMask& solid){
    NativeHumanStencilReport out;
    if(!body.valid()||!WaterFlow::valid(water))return out;
    for(size_t k=0;k<HumanVolume.size();++k){
        const auto section=HumanVolume[k];
        const Vec offset=scalevr::rotate(body.orientation,{0,section.y,0});
        const Vec p=body.body.position+offset;
        out.section[k].localPoint=p;
        if(!area.inside(p))continue;
        const double fraction=section.fraction*
            canonicalSectionWet(world,area.world(p),section.radius,area.surface);
        out.section[k].displacedFraction=fraction;out.wetFraction+=fraction;
        if(fraction<=1e-8)continue;
        auto& sample=out.section[k];sample.wet=true;++out.wetSections;
        sample.face=inspectNativeFaceStencil(water,solid,p);
        const auto actual=FaceCoupling::sample(water,p,solid);
        if(sample.face.supported!=bool(actual))return {};
        sample.supported=sample.face.supported;
        if(sample.supported){++out.supportedSections;continue;}
        ++out.unsupportedSections;
        for(const auto& axis:sample.face.axis)switch(axis.failure){
            case NativeStencilFailure::Outside:++out.outsideAxes;break;
            case NativeStencilFailure::Masked:++out.maskedAxes;break;
            case NativeStencilFailure::NonFinite:++out.nonFiniteAxes;break;
            case NativeStencilFailure::NoMass:++out.noMassAxes;break;
            case NativeStencilFailure::None:break;
        }
    }
    out.wetFraction=std::clamp(out.wetFraction,0.,1.);
    return out;
}
}

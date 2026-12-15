#pragma once
#include "leviathan-human-wet-panels.hpp"

namespace leviathan {
// Geometry-only, frozen uniform translational slip. Force and torque
// factors omit .5*rho*Cn; multiply by that ONLY for a separately
// calibrated coefficient. No local current, spin, feedback or mutation.
// Not a replacement for the conservative point exchange kernel.
struct NormalWrenchFactor {
    Vec force{},torque{};
    double dragPower{},forceWeight{},wetArea{};
    Vec forceFirstMoment{};
    void add(Vec offset,Vec n,double area,Vec slip){
        const double u=std::max(0.,dot(n,slip));
        const Vec f=n*(-area*u*u);
        force+=f;torque+=cross(offset,f);dragPower+=area*u*u*u;
        const double weight=area*u*u;
        forceWeight+=weight;forceFirstMoment+=offset*weight;wetArea+=area;
    }
};
struct HumanNormalOracle {
    HumanWetPanels geometry;
    NormalWrenchFactor facets,panels,conditioned;
    // Diagnostic single-force equivalents for a prescribed uniform slip.
    // Offsets are force-magnitude-weighted wet facet centroids, not arbitrary
    // torque correction points; effective area is not physical skin area.
    std::array<HumanWetPanel,128> equivalent{};
    size_t equivalentCount{};
    std::array<NormalWrenchFactor,128> bins{};
    // A general bin wrench cannot always be represented by a point
    // force: its moment parallel to its net force is irreducible.
    double maxBinParallelMoment{};
};
inline std::optional<HumanNormalOracle> humanNormalOracle(const HumanMesh& mesh,
    const Swim3D& human,const WaterArea& area,Vec localSlip){
    if(!finite(localSlip)||!std::isfinite(length(localSlip)))return {};
    HumanNormalOracle out;
    auto geometry=humanWetPanels(mesh,human,area,[&](size_t i,Vec r,Vec n,double a){
        out.facets.add(r,n,a,localSlip);
        out.bins[i].add(r,n,a,localSlip);
    });
    if(!geometry)return {};
    out.geometry=*geometry;
    for(size_t i=0;i<geometry->count;++i){
        const auto& p=geometry->panels[i];
        out.panels.add(p.localOffset,p.localNormal,p.normalArea,localSlip);
    }
    for(const auto& b:out.bins){
        const double f=length(b.force);
        if(!std::isfinite(f)||!finite(b.torque)||!std::isfinite(b.dragPower))return {};
        if(f>1e-15){
            out.maxBinParallelMoment=std::max(out.maxBinParallelMoment,std::abs(dot(b.torque,b.force)/f));
            const Vec n=b.force*(-1./f);
            const double u=dot(n,localSlip);
            if(!std::isfinite(u)||u<=0||!std::isfinite(b.forceWeight)||b.forceWeight<=0)return {};
            // The force vector of a single equivalent panel matches the
            // integrated windward load for this slip only. Its dissipated
            // power follows automatically. No exact torque claim.
            const double a=(f/u)/u;
            const Vec offset=b.forceFirstMoment/b.forceWeight;
            if(!std::isfinite(a)||a<=0||a>b.wetArea+1e-10*std::max(1.,b.wetArea)||!finite(offset))return {};
            out.equivalent[out.equivalentCount++]={offset,n,b.wetArea,a};
            out.conditioned.add(offset,n,a,localSlip);
        }
    }
    if(!finite(out.facets.force)||!finite(out.facets.torque)||!std::isfinite(out.facets.dragPower)||
       !finite(out.panels.force)||!finite(out.panels.torque)||!std::isfinite(out.panels.dragPower)||
       !finite(out.conditioned.force)||!finite(out.conditioned.torque)||!std::isfinite(out.conditioned.dragPower))return {};
    return out;
}
}

#include "../src/leviathan-native-section-stencil-audit.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;

struct Scan {
    std::optional<RigidSwimBody> best;
    NativeHumanStencilReport report{};
    unsigned bodyCandidates{},wetBodies{},completeBodies{},partialBodies{};
    unsigned wetSectionSamples{},supportedSectionSamples{},unsupportedSectionSamples{};
};
static Scan scan(const LabWorld& world,const WaterArea& area,const LocalWater& water,
                 const FaceMask& solid,double spacing){
    Scan out;
    const WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    for(double z=-9.5;z<=-2.5+1e-9;z+=spacing)
        for(double x=-3.5;x<=3.5+1e-9;x+=spacing)
            for(double y=-2.1;y<=-.1+1e-9;y+=spacing){
                const Vec local{x,y,z},worldCenter=area.world(local);
                if(!canonicalWaterColumn(world,worldCenter,area.surface))continue;
                const auto clearance=wetClearance(world,footprint,swimBounds(worldCenter));
                if(!clearance.valid||!clearance.insideFootprint||
                   !clearance.aboveBed||!clearance.clearConstruction)continue;
                ++out.bodyCandidates;
                RigidSwimBody body;body.body.position=local;
                const auto q=inspectNativeHumanSectionStencils(body,water,area,world,solid);
                if(!q.wetSections)continue;
                ++out.wetBodies;out.wetSectionSamples+=q.wetSections;
                out.supportedSectionSamples+=q.supportedSections;
                out.unsupportedSectionSamples+=q.unsupportedSections;
                if(q.unsupportedSections==0)++out.completeBodies;else ++out.partialBodies;
                const bool better=!out.best||
                    q.supportedSections>out.report.supportedSections||
                    (q.supportedSections==out.report.supportedSections&&
                     q.wetSections>out.report.wetSections);
                if(better){out.best=body;out.report=q;}
            }
    return out;
}
static void printBest(const Scan& s){
    assert(s.best&&s.report.wetSections>0);
    std::cout<<"BEST_BODY local="<<s.best->body.position.x<<","<<s.best->body.position.y
        <<","<<s.best->body.position.z
        <<" wet="<<s.report.wetSections<<" supported="<<s.report.supportedSections
        <<" unsupported="<<s.report.unsupportedSections
        <<" wet_fraction="<<s.report.wetFraction
        <<" outside_axes="<<s.report.outsideAxes<<" masked_axes="<<s.report.maskedAxes
        <<" nonfinite_axes="<<s.report.nonFiniteAxes<<" no_mass_axes="<<s.report.noMassAxes<<'\n';
    for(size_t k=0;k<HumanVolume.size();++k){
        const auto& q=s.report.section[k];
        if(!q.wet)continue;
        std::cout<<"  SECTION "<<k<<" y="<<HumanVolume[k].y
            <<" local="<<q.localPoint.x<<","<<q.localPoint.y<<","<<q.localPoint.z
            <<" displaced="<<q.displacedFraction<<" supported="<<q.supported;
        for(int a=0;a<3;++a)std::cout<<" axis"<<a<<"="<<int(q.face.axis[a].failure)
            <<"/"<<q.face.axis[a].maskedNodes<<"/"<<q.face.axis[a].positiveNodes;
        std::cout<<'\n';
    }
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    LabWorld world(true);WaterArea area(world);
    TrackedSwimmer swimmer;assert(swimmer.enableSharedTerrainWater(world,area));
    const auto fixed=scan(world,area,swimmer.water,swimmer.sharedDomain.excluded(),.15);
    assert(fixed.bodyCandidates>0&&fixed.wetBodies>0&&fixed.best);
    std::cout<<"FIXED_FIELD cell_m="<<swimmer.water.cellSize
        <<" origin="<<swimmer.water.origin.x<<","<<swimmer.water.origin.y<<","<<swimmer.water.origin.z
        <<" admitted_cells="<<swimmer.sharedAdmittedCells
        <<" body_candidates="<<fixed.bodyCandidates
        <<" wet_bodies="<<fixed.wetBodies
        <<" complete_bodies="<<fixed.completeBodies
        <<" partial_bodies="<<fixed.partialBodies
        <<" wet_section_samples="<<fixed.wetSectionSamples
        <<" supported_section_samples="<<fixed.supportedSectionSamples
        <<" unsupported_section_samples="<<fixed.unsupportedSectionSamples<<'\n';
    printBest(fixed);

    // Test whether a simple vertical recentering of the existing 3.6m patch
    // resolves support, without changing resolution, masks, or force laws.
    const WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    for(double shift:{-.60,-.30,.30,.60}){
        LocalWater candidate(swimmer.water.cellSize,
            swimmer.water.origin+Vec{0,shift,0},swimmer.water.density);
        CanonicalWetDomain domain;
        const auto admission=domain.initialize(world,footprint,candidate,{0,area.surface,0});
        if(admission.status!=CanonicalWetDomain::Status::Accepted){
            std::cout<<"VERTICAL_SHIFT shift_m="<<shift<<" admission="
                <<int(admission.status)<<" wet="<<admission.wet
                <<" admitted="<<admission.admitted<<"\n";
            continue;
        }
        const auto shifted=scan(world,area,candidate,domain.excluded(),.30);
        std::cout<<"VERTICAL_SHIFT shift_m="<<shift<<" admitted="<<admission.admitted
            <<" body_candidates="<<shifted.bodyCandidates<<" wet_bodies="<<shifted.wetBodies
            <<" complete_bodies="<<shifted.completeBodies
            <<" best_wet_sections="<<shifted.report.wetSections
            <<" best_supported_sections="<<shifted.report.supportedSections
            <<" best_unsupported_sections="<<shifted.report.unsupportedSections<<'\n';
    }

    // The real transaction currently records missing body drag samples but
    // still accepts the body+field tick. This reproduces that behavior at the
    // best-clear body placement found above.
    swimmer.swimmer.rigid=*fixed.best;
    const TrackedPalms noHands{};
    const bool accepted=swimmer.tick(area,noHands,std::array<Vec,2>{},&world);
    assert(accepted&&swimmer.sharedDomainTicks==1);
    assert(swimmer.sharedUnsupportedBodySamples==fixed.report.unsupportedSections);
    std::cout<<"RUNTIME_PARTIAL_COUPLING accepted="<<accepted
        <<" unsupported_body_samples="<<swimmer.sharedUnsupportedBodySamples
        <<" committed_ticks="<<swimmer.sharedDomainTicks
        <<" ledger_residual_Ns="<<swimmer.sharedLedgerResidual<<'\n';
    std::cout<<"PASS exact native section-stencil audit, field recenter experiments and accepted-tick witness\n";
}

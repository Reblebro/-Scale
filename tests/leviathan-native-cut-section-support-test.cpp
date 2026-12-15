#include "../src/leviathan-native-section-stencil-audit.hpp"
#include "../src/leviathan-cut-face-geometry-w06-reference.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static Vec cutMomentum(const RigidSwimBody& body,const LocalWater& water,const CutFaceGeometry& g){
    Vec p=body.body.mass*body.body.velocity;
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        p[a]+=g.dualMass[a][i]*water.velocity[i][a];
    return p;
}
static Vec cutAngularMomentum(const RigidSwimBody& body,const LocalWater& water,const CutFaceGeometry& g){
    Vec L=body.angularMomentum+cross(body.body.position,body.body.mass*body.body.velocity);
    const double h=water.cellSize;
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
        for(int x=0;x<LocalWater::Side;++x){
            const int i=LocalWater::index(x,y,z);
            const Vec cell=water.origin+Vec{x+.5,y+.5,z+.5}*h;
            for(int a=0;a<3;++a){
                Vec face=cell;face[a]+=.5*h;
                Vec p{};p[a]=g.dualMass[a][i]*water.velocity[i][a];
                L+=cross(face,p);
            }
        }
    return L;
}
static double cutEnergy(const RigidSwimBody& body,const LocalWater& water,const CutFaceGeometry& g){
    double e=body.energy();
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        e+=.5*g.dualMass[a][i]*water.velocity[i][a]*water.velocity[i][a];
    return e;
}

struct CutSection {
    bool wet{},supported{},sampleAvailable{},positiveCutMass{};
    double displaced{};
    Vec point{};
    NativeFaceStencil stencil{};
};
struct CutScan {
    std::optional<RigidSwimBody> best;
    std::array<CutSection,HumanVolume.size()> sections{};
    std::optional<RigidSwimBody> bestComplete;
    std::array<CutSection,HumanVolume.size()> bestCompleteSections{};
    std::array<unsigned,HumanVolume.size()+1> completeByWetCount{};
    unsigned bestCompleteWet{};
    unsigned bodyCandidates{},wetBodies{},completeBodies{},partialBodies{};
    unsigned wetSamples{},supportedSamples{},unsupportedSamples{},closedFaceSamples{};
    unsigned bestSupportedSamples{},bestWetSamples{};
};
static CutScan scanCut(const LabWorld& world,const WaterArea& area,const LocalWater& water,
                       const CutFaceGeometry& cut,double spacing){
    CutScan out;
    const auto cutMask=cut.zeroVolumeCells();
    const WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    for(double z=-9.5;z<=-2.5+1e-9;z+=spacing){
        for(double x=-3.5;x<=3.5+1e-9;x+=spacing){
            for(double y=-2.1;y<=-.1+1e-9;y+=spacing){
                const Vec local{x,y,z},worldCenter=area.world(local);
                if(!canonicalWaterColumn(world,worldCenter,area.surface))continue;
                const auto clearance=wetClearance(world,footprint,swimBounds(worldCenter));
                if(!clearance.valid||!clearance.insideFootprint||
                   !clearance.aboveBed||!clearance.clearConstruction)continue;
                ++out.bodyCandidates;
                RigidSwimBody body;body.body.position=local;
                CutScan candidate;candidate.best=body;
                for(size_t k=0;k<HumanVolume.size();++k){
                    const auto section=HumanVolume[k];
                    const Vec p=local+scalevr::rotate(body.orientation,{0,section.y,0});
                    auto& s=candidate.sections[k];s.point=p;
                    if(!area.inside(p))continue;
                    s.displaced=section.fraction*
                        canonicalSectionWet(world,area.world(p),section.radius,area.surface);
                    if(s.displaced<=1e-8)continue;
                    s.wet=true;++candidate.wetSamples;
                    s.stencil=inspectNativeFaceStencil(water,cutMask,p);
                    if(!s.stencil.supported){
                        ++candidate.unsupportedSamples;
                        continue;
                    }
                    const auto sample=sampleFaces(water,cutMask,p);
                    assert(sample);
                    s.sampleAvailable=true;
                    const auto inverse=cut.inverseMass(*sample);
                    if(!inverse){
                        ++candidate.closedFaceSamples;
                        ++candidate.unsupportedSamples;
                        continue;
                    }
                    s.positiveCutMass=true;s.supported=true;
                    ++candidate.supportedSamples;
                }
                if(!candidate.wetSamples)continue;
                ++out.wetBodies;
                if(candidate.unsupportedSamples==0){
                    ++out.completeBodies;
                    ++out.completeByWetCount[candidate.wetSamples];
                    if(!out.bestComplete||candidate.wetSamples>out.bestCompleteWet){
                        out.bestComplete=candidate.best;
                        out.bestCompleteSections=candidate.sections;
                        out.bestCompleteWet=candidate.wetSamples;
                    }
                }else ++out.partialBodies;
                out.wetSamples+=candidate.wetSamples;
                out.supportedSamples+=candidate.supportedSamples;
                out.unsupportedSamples+=candidate.unsupportedSamples;
                out.closedFaceSamples+=candidate.closedFaceSamples;
                const bool better=!out.best||
                    candidate.supportedSamples>out.bestSupportedSamples||
                    (candidate.supportedSamples==out.bestSupportedSamples&&
                     candidate.wetSamples>out.bestWetSamples);
                if(better){
                    out.best=candidate.best;
                    out.sections=candidate.sections;
                    out.bestSupportedSamples=candidate.supportedSamples;
                    out.bestWetSamples=candidate.wetSamples;
                }
            }
        }
    }
    return out;
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    LabWorld world(true);
    WaterArea area(world);
    TrackedSwimmer swimmer;
    assert(swimmer.enableSharedTerrainWater(world,area));
    const WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const Vec offset{0,area.surface,0};
    const auto geometry=measureCutFaceGeometry(world,footprint,swimmer.water,offset);
    assert(geometry.valid&&geometry.matches(world,footprint,swimmer.water,offset));
    const double h3=std::pow(swimmer.water.cellSize,3);
    unsigned partialCells=0,zeroCells=0,fullCells=0,openFaces=0;
    for(int i=0;i<LocalWater::Count;++i){
        if(geometry.cellVolume[i]<=1e-12)++zeroCells;
        else if(geometry.cellVolume[i]>=h3*(1.-1e-10))++fullCells;
        else ++partialCells;
        for(int a=0;a<3;++a)if(geometry.faceOpen(a,i))++openFaces;
    }
    const auto cut=scanCut(world,area,swimmer.water,geometry,.15);
    assert(cut.best&&cut.wetBodies>0);
    std::cout<<"CUT_FACE_GEOMETRY partial_cells="<<partialCells
        <<" full_cells="<<fullCells<<" zero_cells="<<zeroCells
        <<" open_component_faces="<<openFaces
        <<" body_candidates="<<cut.bodyCandidates<<" wet_bodies="<<cut.wetBodies
        <<" complete_bodies="<<cut.completeBodies<<" partial_bodies="<<cut.partialBodies
        <<" wet_section_samples="<<cut.wetSamples
        <<" supported_section_samples="<<cut.supportedSamples
        <<" unsupported_section_samples="<<cut.unsupportedSamples
        <<" closed_cut_face_samples="<<cut.closedFaceSamples
        <<" best_body="<<cut.best->body.position.x<<","<<cut.best->body.position.y
        <<","<<cut.best->body.position.z
        <<" best_supported="<<cut.bestSupportedSamples
        <<" best_wet="<<cut.bestWetSamples
        <<" complete_wet_1="<<cut.completeByWetCount[1]
        <<" complete_wet_2="<<cut.completeByWetCount[2]
        <<" complete_wet_3="<<cut.completeByWetCount[3]
        <<" complete_wet_4="<<cut.completeByWetCount[4]
        <<" complete_wet_5="<<cut.completeByWetCount[5]<<'\n';
    if(cut.bestComplete){
        std::cout<<"BEST_COMPLETE_BODY local="<<cut.bestComplete->body.position.x<<","
            <<cut.bestComplete->body.position.y<<","<<cut.bestComplete->body.position.z
            <<" wet_sections="<<cut.bestCompleteWet<<'\n';
        for(size_t k=0;k<HumanVolume.size();++k){
            const auto& s=cut.bestCompleteSections[k];
            if(s.wet)std::cout<<"  COMPLETE_SECTION "<<k<<" y="<<s.point.y
                <<" displaced="<<s.displaced<<" cut_supported="<<s.supported<<'\n';
        }
    }
    for(size_t k=0;k<HumanVolume.size();++k){
        const auto& s=cut.sections[k];
        if(!s.wet)continue;
        std::cout<<"CUT_SECTION "<<k<<" local="<<s.point.x<<","<<s.point.y<<","<<s.point.z
            <<" displaced="<<s.displaced<<" sample="<<s.sampleAvailable
            <<" cut_mass="<<s.positiveCutMass<<" supported="<<s.supported<<'\n';
    }

    // Exercise W02's exact dual-mass impulse primitive at every wet human
    // section of a surface-swimmer pose. This is a reference-only transaction:
    // W07's full-cell pressure/transport is deliberately not bypassed.
    assert(cut.bestComplete&&cut.bestCompleteWet==4);
    RigidSwimBody cutBody=*cut.bestComplete;
    cutBody.body.velocity={0,0,.5};
    LocalWater cutField=swimmer.water;
    const auto cutMask=geometry.zeroVolumeCells();
    const Vec p0=cutMomentum(cutBody,cutField,geometry);
    const Vec l0=cutAngularMomentum(cutBody,cutField,geometry);
    const double e0=cutEnergy(cutBody,cutField,geometry);
    double expectedEnergyChange=0.;
    unsigned appliedSections=0;
    for(size_t k=0;k<HumanVolume.size();++k){
        const auto& section=cut.bestCompleteSections[k];
        if(!section.wet)continue;
        const Vec offset=scalevr::rotate(cutBody.orientation,{0,HumanVolume[k].y,0});
        const auto sample=sampleFaces(cutField,cutMask,cutBody.body.position+offset);
        assert(sample&&geometry.inverseMass(*sample));
        const Vec relative=cutBody.pointVelocity(offset)-sample->velocity;
        const double speed=length(relative);
        assert(std::isfinite(speed)&&speed>1e-8);
        const double areaSize=cutBody.body.area*section.displaced;
        const double requested=.5*cutField.density*cutBody.body.drag*areaSize*speed*speed*Step;
        assert(std::isfinite(requested)&&requested>0.);
        const auto impulse=facePointImpulseWithMassW06Reference(
            cutBody,cutField,cutMask,offset,relative*(-1./speed),requested,0.,geometry);
        assert(impulse.accepted&&impulse.kineticChange<=1e-10);
        expectedEnergyChange+=impulse.kineticChange;
        ++appliedSections;
    }
    assert(appliedSections==cut.bestCompleteWet);
    const Vec p1=cutMomentum(cutBody,cutField,geometry);
    const Vec l1=cutAngularMomentum(cutBody,cutField,geometry);
    const double e1=cutEnergy(cutBody,cutField,geometry);
    const double pResidual=length(p1-p0),lResidual=length(l1-l0);
    const double energyResidual=std::abs((e1-e0)-expectedEnergyChange);
    assert(pResidual<1e-8&&lResidual<1e-8);
    assert(e1<e0&&energyResidual<1e-8);
    unsigned changedPartialCells=0;
    for(int i=0;i<LocalWater::Count;++i){
        const bool partial=geometry.cellVolume[i]>1e-12&&geometry.cellVolume[i]<h3*(1.-1e-10);
        if(!partial||!swimmer.sharedDomain.excluded()[i])continue;
        if(cutField.velocity[i]!=Vec{})++changedPartialCells;
    }
    auto transportTrial=cutField;
    const auto cutTransport=swimmer.sharedDomain.advance(
        world,transportTrial,Step,1e-6,256,192,1e-8);
    if(changedPartialCells)assert(cutTransport.status==CanonicalWetDomain::Status::Boundary);
    std::cout<<"CUT_SECTION_IMPULSE sections="<<appliedSections
        <<" P_residual_Ns="<<pResidual<<" L_residual_kgm2s="<<lResidual
        <<" energy_change_J="<<(e1-e0)
        <<" expected_energy_change_J="<<expectedEnergyChange
        <<" energy_residual_J="<<energyResidual
        <<" changed_partial_cells="<<changedPartialCells
        <<" full_cell_transport_status="<<int(cutTransport.status)
        <<" committed_seconds="<<cutTransport.advancedSeconds<<'\n';

    // The existing W07 full-cell domain deliberately excludes mixed cells.
    // A velocity written to a positive-volume cut cell is therefore rejected
    // by its stationary transport boundary until W07 consumes cut geometry.
    int witness=-1;unsigned witnessOpenFaces=0;
    for(int i=0;i<LocalWater::Count&&witness<0;++i){
        if(!(geometry.cellVolume[i]>1e-12&&geometry.cellVolume[i]<h3*(1.-1e-10))||
           !swimmer.sharedDomain.excluded()[i])continue;
        unsigned count=0;
        for(int a=0;a<3;++a)count+=geometry.faceOpen(a,i)?1u:0u;
        if(count){witness=i;witnessOpenFaces=count;}
    }
    assert(witness>=0&&witnessOpenFaces>0);
    auto cutVelocity=swimmer.water;
    cutVelocity.velocity[witness]={1e-4,0,0};
    const auto rejected=swimmer.sharedDomain.advance(world,cutVelocity,Step,1e-6,256,192,1e-8);
    assert(rejected.status==CanonicalWetDomain::Status::Boundary);
    assert((cutVelocity.velocity[witness]==Vec{1e-4,0,0}));
    std::cout<<"FULL_CELL_DOMAIN cut_cell_index="<<witness
        <<" exact_volume_m3="<<geometry.cellVolume[witness]
        <<" full_volume_m3="<<h3
        <<" positive_open_faces="<<witnessOpenFaces
        <<" transport_status="<<int(rejected.status)
        <<" committed_seconds="<<rejected.advancedSeconds<<'\n';
    std::cout<<"PASS W02 cut-face geometry section-support experiment; confirms W07 full-cell transport still rejects partial-cell DOFs\n";
}

#pragma once
#include "vr-water-cut-geometry.hpp"
#include "leviathan-face-coupling.hpp"

namespace leviathan {
// W02 geometric input for W10's existing staggered FaceCoupling.
//
// A positive outgoing face DOF lives at the centre of its geometric opening.
// Its dual control volume is the two half-cell boxes on either side of that
// face. Its inertial mass is rho times the actual water volume in that dual
// volume, not unconditionally rho*h^3. The aperture is the exact water area
// on the shared plane. A face at the pool's vertical side boundary is a wall
// candidate, not an internal exchange DOF. The horizontal free surface is
// intentionally retained as a distinct positive-area boundary; its pressure
// condition is NOT supplied by this geometry.
//
// This adapter does not change W10 pressure/transport operators, does not
// remap moving geometry, and does not assign a cut cell to the full-cell mask.
// It supplies per-component masses/apertures to the existing FaceSample
// ids/weights so W10 can perform exact variable-mass impulse accounting.
struct CutFaceGeometry {
    static constexpr int N=LocalWater::Count;
    using Component=std::array<double,N>;
    std::array<Component,3> dualVolume{},dualMass{},apertureArea{},apertureFraction{};
    std::array<std::array<bool,N>,3> lateralBoundary{};
    std::array<double,N> cellVolume{};
    Vec fieldOrigin{},waterToWorld{};
    double cellSize{},density{};
    scalevr::WetFootprint footprint{};
    std::array<std::uint64_t,scalevr::WorldPageCount> pageGeneration{};
    std::array<bool,scalevr::WorldPageCount> watchedPages{};
    std::uint64_t loadGeneration{};
    const scalevr::LabWorld* worldIdentity{};
    bool valid{};

    bool matches(const scalevr::LabWorld& world,const scalevr::WetFootprint& wet,
                 const LocalWater& water,Vec offset)const{
        if(!valid||worldIdentity!=&world||!water.validMetadata()||
           water.origin!=fieldOrigin||water.cellSize!=cellSize||water.density!=density||
           offset!=waterToWorld||wet.minX!=footprint.minX||wet.maxX!=footprint.maxX||
           wet.minZ!=footprint.minZ||wet.maxZ!=footprint.maxZ||wet.surface!=footprint.surface||
           world.loadGeneration!=loadGeneration)return false;
        for(std::size_t i=0;i<watchedPages.size();++i)
            if(watchedPages[i]&&world.pageGeneration[i]!=pageGeneration[i])return false;
        return true;
    }
    bool matchesField(const LocalWater& water)const{
        return valid&&water.validMetadata()&&water.origin==fieldOrigin&&
            water.cellSize==cellSize&&water.density==density;
    }
    double faceMass(int axis,int i)const{
        return axis>=0&&axis<3&&i>=0&&i<N?dualMass[axis][i]:0.;
    }
    bool faceOpen(int axis,int i)const{
        return valid&&axis>=0&&axis<3&&i>=0&&i<N&&
            dualMass[axis][i]>0.&&apertureArea[axis][i]>0.&&
            !lateralBoundary[axis][i];
    }
    scalevr::WetFootprint wetFootprint()const{return footprint;}
    // Use the W10 sample's exact interpolation ids and weights. This
    // computes the only correct diagonal inverse mass for that transpose
    // deposition stencil: sum(w_i^2 / m_i), component by component.
    // No renormalization or fallback is allowed across a dry/solid/closed face.
    template<class Sample>
    std::optional<Vec> inverseMass(const Sample& sample)const{
        if(!valid)return {};
        Vec result{};
        for(int a=0;a<3;++a){
            double sum=0.;
            for(int k=0;k<8;++k){
                const int i=sample.id[a][k];const double w=sample.weight[a][k];
                if(i<0||i>=N||!std::isfinite(w)||w<0.)return {};
                sum+=w;
                if(w==0.)continue;
                if(!faceOpen(a,i))return {};
                result[a]+=w*w/dualMass[a][i];
            }
            if(!std::isfinite(sum)||std::abs(sum-1.)>1e-12||
               !std::isfinite(result[a])||result[a]<=0.)return {};
        }
        return result;
    }
    // Exact zero-volume cells only. Partial cells remain available to a
    // cut-face consumer; the mask is a conservative compatibility aid for
    // legacy full-cell algorithms, not the cut-face boundary definition.
    std::array<bool,N> zeroVolumeCells()const{
        FaceMask result{};
        for(int i=0;i<N;++i)result[i]=!(cellVolume[i]>0.);
        return result;
    }
};
inline CutFaceGeometry measureCutFaceGeometry(const scalevr::LabWorld& world,
        const scalevr::WetFootprint& wet,const LocalWater& water,Vec worldOffset={}){
    CutFaceGeometry out;
    if(!water.validMetadata()||!finite(worldOffset))return out;
    const double h=water.cellSize,rho=water.density,h2=h*h,h3=h2*h;
    const Vec origin=water.origin+worldOffset;
    if(!finite(origin)||!std::isfinite(h2)||!std::isfinite(h3)||h2<=0.||h3<=0.)return out;
    const auto cells=scalevr::measureWetGrid(world,wet,water,worldOffset);
    if(!cells.valid)return out;
    out.fieldOrigin=water.origin;out.waterToWorld=worldOffset;out.cellSize=h;out.density=rho;
    out.footprint=wet;out.pageGeneration=world.pageGeneration;out.loadGeneration=world.loadGeneration;
    out.worldIdentity=&world;
    const Vec end=origin+Vec{LocalWater::Side*h,LocalWater::Side*h,LocalWater::Side*h};
    if(!finite(end)||!scalevr::LabWorld::interior(origin)||!scalevr::LabWorld::interior(end))return {};
    const int x0=int(std::floor(origin.x))+scalevr::TerrainRadius;
    const int x1=int(std::floor(end.x))+scalevr::TerrainRadius;
    const int z0=int(std::floor(origin.z))+scalevr::TerrainRadius;
    const int z1=int(std::floor(end.z))+scalevr::TerrainRadius;
    if(x0<0||z0<0||x1>=scalevr::GridSide||z1>=scalevr::GridSide)return {};
    for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x)
        out.watchedPages[scalevr::worldPageForCell(z*scalevr::GridSide+x)]=true;
    for(int i=0;i<CutFaceGeometry::N;++i){
        const double v=cells.cells[i].volume;
        if(!std::isfinite(v)||v<0.||v>h3*(1.+1e-10))return {};
        out.cellVolume[i]=std::clamp(v,0.,h3);
    }
    const Vec half{h*.5,h*.5,h*.5};
    const double areaTolerance=1e-10*h2,volumeTolerance=1e-10*h3;
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
        for(int x=0;x<LocalWater::Side;++x){
            const int p[3]={x,y,z};const int id=LocalWater::index(x,y,z);
            const Vec cellCenter=origin+Vec{x+.5,y+.5,z+.5}*h;
            for(int a=0;a<3;++a){
                // Positive faces on the outer patch edge have no in-patch
                // dual volume. Never wrap them to the opposite side.
                if(p[a]==LocalWater::Side-1)continue;
                Vec face=cellCenter;face[a]+=.5*h;
                const Vec lo=face-half,hi=face+half;
                Vec leftHi=hi,rightLo=lo;leftHi[a]=face[a];rightLo[a]=face[a];
                const auto left=scalevr::measureWetBox(world,wet,{lo,leftHi});
                const auto right=scalevr::measureWetBox(world,wet,{rightLo,hi});
                if(!left.valid||!right.valid)return {};
                // The full-cell measurements already contain the exact shared
                // face traces. Reuse them instead of recomputing six face areas
                // for every half-cell volume query.
                int neighborCell[3]={x,y,z};++neighborCell[a];
                const int neighbor=LocalWater::index(neighborCell[0],neighborCell[1],neighborCell[2]);
                const double leftArea=cells.cells[id].face[2*a+1];
                const double rightArea=cells.cells[neighbor].face[2*a];
                if(!std::isfinite(leftArea)||!std::isfinite(rightArea)||
                   std::abs(leftArea-rightArea)>areaTolerance)return {};
                double volume=left.volume+right.volume;
                double area=.5*(leftArea+rightArea);
                if(!std::isfinite(volume)||!std::isfinite(area)||
                   volume< -volumeTolerance||volume>h3+volumeTolerance||
                   area< -areaTolerance||area>h2+areaTolerance)return {};
                volume=std::clamp(volume,0.,h3);area=std::clamp(area,0.,h2);
                out.dualVolume[a][id]=volume;
                out.dualMass[a][id]=rho*volume;
                out.apertureArea[a][id]=area;
                out.apertureFraction[a][id]=area/h2;
                // Retain the raw geometric trace, but do not admit normal
                // exchange through the finite pool's vertical side boundary.
                const double at=face[a];
                const double tol=32.*std::numeric_limits<double>::epsilon()*
                    std::max({1.,std::abs(at),std::abs(wet.minX),std::abs(wet.maxX),
                              std::abs(wet.minZ),std::abs(wet.maxZ),h});
                if((a==0&&(std::abs(at-wet.minX)<=tol||std::abs(at-wet.maxX)<=tol))||
                   (a==2&&(std::abs(at-wet.minZ)<=tol||std::abs(at-wet.maxZ)<=tol)))
                    out.lateralBoundary[a][id]=true;
            }
        }
    out.valid=true;
    return out;
}
template<class Rigid,class MassModel>
FaceImpulseReport facePointImpulseWithMassW06Reference(
    Rigid& body,LocalWater& water,const FaceMask& solid,Vec offset,Vec direction,
    double requested,double budget,const MassModel& masses){
    if(!body.valid()||!finite(offset)||!finite(direction)||!std::isfinite(requested)||
       requested<0.||!std::isfinite(budget)||budget<0.||!masses.matchesField(water))return {};
    const auto sample=sampleFaces(water,solid,body.body.position+offset);
    const double norm=length(direction);
    if(!sample||!std::isfinite(norm)||norm<=1e-12)return {};
    const auto inverseMass=masses.inverseMass(*sample);
    if(!inverseMass)return {};
    const Vec n=direction/norm,torque=cross(offset,n);
    double inverse=1./body.body.mass+dot(torque,body.inverseInertia(torque));
    for(int a=0;a<3;++a)inverse+=n[a]*n[a]*(*inverseMass)[a];
    const double relative=dot(body.pointVelocity(offset)-sample->velocity,n);
    if(!std::isfinite(inverse)||inverse<=0.||!std::isfinite(relative))return {};
    double j=0.;
    if(budget==0.)j=std::min(requested,std::max(0.,-relative/inverse));
    else{
        const double disc=std::hypot(relative,std::sqrt(2.*inverse*budget));
        if(!std::isfinite(disc))return {};
        const double cap=relative>=0.?2.*budget/(disc+relative):(disc-relative)/inverse;
        if(!std::isfinite(cap)||cap<0.)return {};
        j=std::min(requested,cap);
    }
    if(!std::isfinite(j)||j<0.)return {};
    const Vec impulse=n*j;
    const double change=j*relative+.5*j*j*inverse;
    if(!finite(impulse)||!std::isfinite(change)||
       change>budget+1e-10*std::max(1.,budget))return {};
    auto candidate=body;
    candidate.body.velocity+=impulse/body.body.mass;
    candidate.angularMomentum+=cross(offset,impulse);
    if(!candidate.valid()||!std::isfinite(candidate.energy()))return {};
    std::array<std::array<double,8>,3> updated{};
    for(int a=0;a<3;++a)for(int k=0;k<8;++k){
        const double w=sample->weight[a][k];if(w==0.)continue;
        const int id=sample->id[a][k];const double mass=masses.faceMass(a,id);
        if(!std::isfinite(mass)||mass<=0.)return {};
        updated[a][k]=water.velocity[id][a]-impulse[a]*(w/mass);
        if(!std::isfinite(updated[a][k]))return {};
    }
    for(int a=0;a<3;++a)for(int k=0;k<8;++k)
        if(sample->weight[a][k]!=0.)
            water.velocity[sample->id[a][k]][a]=updated[a][k];
    body=candidate;
    return {true,impulse,std::max(0.,change),change};
}
}
}

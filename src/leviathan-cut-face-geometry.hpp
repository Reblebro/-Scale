#pragma once
#include "vr-water-cut-geometry.hpp"
#include <cstdio>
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
    using BoundaryArea=std::array<std::array<std::array<Component,2>,3>,3>;
    using BoundaryCentroid=std::array<std::array<std::array<std::array<Vec,N>,2>,3>,3>;
    std::array<Component,3> dualVolume{},dualMass{},apertureArea{},apertureFraction{};
    // Distinct MAC locations: stored momentum, transport patch, pressure aperture.
    std::array<std::array<Vec,N>,3> dualVolumeCentroid{},apertureCentroid{};
    BoundaryArea dualBoundaryArea{}; // [velocity axis][normal axis][side][face index]
    BoundaryCentroid dualBoundaryCentroid{}; // world-space area centroids; zero when area is zero
    std::array<std::array<bool,N>,3> lateralBoundary{};
    std::array<double,N> cellVolume{},freeSurfaceArea{};
    std::array<Vec,N> freeSurfaceCentroid{};
    std::uint32_t wetCells{},partialCells{},partialFaces{},freeSurfaceCells{};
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
    if(!cells.valid){std::fprintf(stderr,"CUT_GRID_INVALID\n");return out;}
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
    const double areaTolerance=1e-10*h2,volumeTolerance=1e-10*h3;
    for(int i=0;i<CutFaceGeometry::N;++i){
        const auto& cell=cells.cells[i];
        const double v=cell.volume;
        if(!std::isfinite(v)||v<0.||v>h3*(1.+1e-10)||
           !finite(cell.volumeMoment)||!std::isfinite(cell.freeSurfaceArea)||cell.freeSurfaceArea<0.||
           cell.freeSurfaceArea>h2*(1.+1e-10))return {};
        // Full-cell face moments are intentionally omitted from the grid
        // snapshot; the exact primal aperture moment comes from the shared
        // internal face of the two half-cell measures below.
        out.cellVolume[i]=std::clamp(v,0.,h3);
        out.freeSurfaceArea[i]=cell.freeSurfaceArea;
        out.freeSurfaceCentroid[i]=cell.freeSurfaceCentroid;
        if(out.freeSurfaceArea[i]>areaTolerance){
            const int x=i%LocalWater::Side,y=i/LocalWater::Side%LocalWater::Side,
                      z=i/(LocalWater::Side*LocalWater::Side);
            const Vec cellLo=origin+Vec{x*h,y*h,z*h};
            const Vec cellHi=cellLo+Vec{h,h,h};
            const double centroidTolerance=1e-9*std::max({1.,std::abs(cellLo.x),std::abs(cellLo.z),h});
            if(!finite(out.freeSurfaceCentroid[i])||
               std::abs(out.freeSurfaceCentroid[i].y-wet.surface)>centroidTolerance||
               out.freeSurfaceCentroid[i].x<cellLo.x-centroidTolerance||
               out.freeSurfaceCentroid[i].x>cellHi.x+centroidTolerance||
               out.freeSurfaceCentroid[i].z<cellLo.z-centroidTolerance||
               out.freeSurfaceCentroid[i].z>cellHi.z+centroidTolerance)return {};
            ++out.freeSurfaceCells;
        }
        if(out.cellVolume[i]>volumeTolerance){
            ++out.wetCells;
            if(out.cellVolume[i]<h3-volumeTolerance)++out.partialCells;
        }
    }
    const Vec half{h*.5,h*.5,h*.5};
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
                const auto left=scalevr::measureWetBox(world,wet,{lo,leftHi},true,true,false,true);
                const auto right=scalevr::measureWetBox(world,wet,{rightLo,hi},true,true,false,true);
                if(!left.valid||!right.valid){
                    std::fprintf(stderr,"CUT_HALF_INVALID axis=%d id=%d leftv=%.17g rightv=%.17g\n",a,id,left.volume,right.volume);
                    return {};
                }
                // Full-cell measurements retain the pressure-aperture areas.
                // The half-cell internal traces are checked against those areas
                // and supply the exact aperture moments; outer half-cell faces
                // supply the six dual-boundary patches.
                int neighborCell[3]={x,y,z};++neighborCell[a];
                const int neighbor=LocalWater::index(neighborCell[0],neighborCell[1],neighborCell[2]);
                const double leftArea=cells.cells[id].face[2*a+1];
                const double rightArea=cells.cells[neighbor].face[2*a];
                const double leftHalfArea=left.face[2*a+1],rightHalfArea=right.face[2*a];
                if(!std::isfinite(leftArea)||!std::isfinite(rightArea)||
                   std::abs(leftArea-rightArea)>areaTolerance||
                   std::abs(leftHalfArea-leftArea)>areaTolerance||
                   std::abs(rightHalfArea-rightArea)>areaTolerance)return {};
                const Vec leftMoment=left.faceMoment[2*a+1];
                const Vec rightMoment=right.faceMoment[2*a];
                const double coordinateScale=std::max({1.,std::abs(origin.x),std::abs(origin.y),std::abs(origin.z),
                    std::abs(end.x),std::abs(end.y),std::abs(end.z)});
                const double momentTolerance=1e-10*h2*coordinateScale;
                if(!finite(leftMoment)||!finite(rightMoment)||length(leftMoment-rightMoment)>momentTolerance){
                    std::fprintf(stderr,"CUT_APERTURE_MOMENT_MISMATCH axis=%d id=%d diff=%.17g tol=%.17g\n",a,id,length(leftMoment-rightMoment),momentTolerance);
                    return {};
                }
                double volume=left.volume+right.volume;
                double area=.5*(leftArea+rightArea);
                if(!std::isfinite(volume)||!std::isfinite(area)||
                   volume< -volumeTolerance||volume>h3+volumeTolerance||
                   area< -areaTolerance||area>h2+areaTolerance){
                    std::fprintf(stderr,"CUT_VOLUME_AREA_INVALID axis=%d id=%d v=%.17g area=%.17g\n",a,id,volume,area);
                    return {};
                }
                volume=std::clamp(volume,0.,h3);area=std::clamp(area,0.,h2);
                out.dualVolume[a][id]=volume;
                out.dualMass[a][id]=rho*volume;
                if(area<=areaTolerance){
                    area=0.;
                    out.apertureArea[a][id]=0.;
                    out.apertureFraction[a][id]=0.;
                    out.apertureCentroid[a][id]={};
                }else{
                    out.apertureArea[a][id]=area;
                    out.apertureFraction[a][id]=area/h2;
                    const Vec centroid=(leftMoment+rightMoment)*(.5/area);
                    const double centroidTolerance=1e-9*coordinateScale;
                    if(!finite(centroid)||std::abs(centroid[a]-face[a])>centroidTolerance){
                        std::fprintf(stderr,"CUT_APERTURE_CENTROID_FAIL axis=%d id=%d area=%.17g c=(%.17g,%.17g,%.17g)\n",a,id,area,centroid.x,centroid.y,centroid.z);
                        return {};
                    }
                    for(int b=0;b<3;++b)if(b!=a&&
                        (centroid[b]<lo[b]-centroidTolerance||centroid[b]>hi[b]+centroidTolerance))return {};
                    out.apertureCentroid[a][id]=centroid;
                }
                const Vec dualVolumeMoment=left.volumeMoment+right.volumeMoment;
                // A positive sliver still owns positive inertial mass and
                // therefore must have its real momentum-location centroid.
                // The volume tolerance is a validation bound, not a discard
                // threshold. Only exact zero volume uses the zero sentinel.
                if(volume==0.)out.dualVolumeCentroid[a][id]={};
                else{
                    if(!finite(dualVolumeMoment))return {};
                    const Vec centroid=dualVolumeMoment*(1./volume);
                    const double centroidTolerance=1e-9*coordinateScale;
                    if(!finite(centroid)||centroid.x<lo.x-centroidTolerance||centroid.x>hi.x+centroidTolerance||
                       centroid.y<lo.y-centroidTolerance||centroid.y>hi.y+centroidTolerance||
                       centroid.z<lo.z-centroidTolerance||centroid.z>hi.z+centroidTolerance){
                        std::fprintf(stderr,"CUT_DUAL_CENTROID_FAIL axis=%d id=%d v=%.17g half=(%.17g,%.17g) c=(%.17g,%.17g,%.17g) box=(%.17g,%.17g,%.17g)-(%.17g,%.17g,%.17g) m=(%.17g,%.17g,%.17g)\n",
                            a,id,volume,left.volume,right.volume,centroid.x,centroid.y,centroid.z,
                            lo.x,lo.y,lo.z,hi.x,hi.y,hi.z,dualVolumeMoment.x,dualVolumeMoment.y,dualVolumeMoment.z);
                        return {};
                    }
                    out.dualVolumeCentroid[a][id]=centroid;
                }
                // The staggered dual volume is the union of the two exact
                // half-cell measurements. Component-normal ends use one outer
                // half-cell face; transverse sides combine both half-cell patches.
                for(int b=0;b<3;++b)for(int side=0;side<2;++side){
                    const int k=2*b+side;
                    double patchArea=0.;Vec patchMoment{};
                    if(b==a){
                        const auto& source=side==0?left:right;
                        patchArea=source.face[k];patchMoment=source.faceMoment[k];
                    }else{
                        patchArea=left.face[k]+right.face[k];
                        patchMoment=left.faceMoment[k]+right.faceMoment[k];
                    }
                    if(!std::isfinite(patchArea)||patchArea< -areaTolerance||
                       patchArea>h2+areaTolerance||!finite(patchMoment))return {};
                    patchArea=std::clamp(patchArea,0.,h2);
                    out.dualBoundaryArea[a][b][side][id]=patchArea;
                    if(patchArea<=areaTolerance){
                        out.dualBoundaryArea[a][b][side][id]=0.;
                        out.dualBoundaryCentroid[a][b][side][id]={};
                    }else{
                        const Vec centroid=patchMoment*(1./patchArea);
                        const double plane=side?hi[b]:lo[b];
                        const double centroidTolerance=1e-9*coordinateScale;
                        if(!finite(centroid)||std::abs(centroid[b]-plane)>centroidTolerance)return {};
                        for(int q=0;q<3;++q)if(q!=b&&
                            (centroid[q]<lo[q]-centroidTolerance||centroid[q]>hi[q]+centroidTolerance))return {};
                        out.dualBoundaryCentroid[a][b][side][id]=centroid;
                    }
                }
                if(area>areaTolerance&&area<h2-areaTolerance)++out.partialFaces;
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
}

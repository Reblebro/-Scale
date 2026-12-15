#pragma once
#include "leviathan-canonical-wet-domain.hpp"
#include "leviathan-terrain-water-mask-cache.hpp"
#include "vr-water-cut-geometry.hpp"

namespace leviathan {
// W11 reference admission for a tracked palm coupled to the W07/W10
// staggered field. Geometry is W02's exact cut measure plus W03's canonical
// occupancy; this is an admission witness, not a second force or pressure
// solver. The native W06 collocated field must not be mixed with this field.
class PalmWetAdmission {
public:
    enum class Status {Invalid,Geometry,GeometryChanged,NoImmersion,Stencil,Accepted};
    struct Report {
        Status status=Status::Invalid;
        scalevr::WetMeasure measure{};
        double wetFraction{};
        unsigned possibleStencilNodes{};
        bool geometryClear{},maskCurrent{},stencilSupported{};
        bool accepted()const{return status==Status::Accepted;}
    };
    static constexpr Vec Radius{.05,.05,.05};
private:
    const scalevr::LabWorld& world_;
    const scalevr::WetFootprint& footprint_;
    const LocalWater& water_;
    const CanonicalWetDomain& domain_;
    TerrainWaterMaskCache& cache_;
    const Vec worldOffset_,origin_;
    const double cellSize_,density_,cellMass_;

    bool metadataCurrent()const{
        return water_.origin.x==origin_.x&&water_.origin.y==origin_.y&&water_.origin.z==origin_.z&&
            water_.cellSize==cellSize_&&water_.density==density_&&water_.cellMass==cellMass_;
    }
    bool maskCurrent()const{
        if(!domain_.ready()||!metadataCurrent())return false;
        const auto* current=cache_.get(world_,footprint_,water_,worldOffset_);
        return current&&current->solid==domain_.excluded();
    }
    // Exact union of all trilinear FaceCoupling stencils touched by every
    // point in the straight center path's AABB. A node is included only if
    // its interpolation weight can be positive somewhere in that interval.
    bool stencilSupports(const Box& worldPath,unsigned& checked)const{
        checked=0;
        if(!finite(worldPath.lo)||!finite(worldPath.hi)||!metadataCurrent())return false;
        const Vec lo=(worldPath.lo-worldOffset_-water_.origin)/cellSize_;
        const Vec hi=(worldPath.hi-worldOffset_-water_.origin)/cellSize_;
        if(!finite(lo)||!finite(hi))return false;
        const auto& solid=domain_.excluded();
        constexpr int S=LocalWater::Side;
        for(int axis=0;axis<3;++axis){
            double qlo[3],qhi[3];int first[3],last[3];
            for(int d=0;d<3;++d){
                const double shift=.5+(d==axis?.5:0.);
                qlo[d]=lo[d]-shift;qhi[d]=hi[d]-shift;
                if(!std::isfinite(qlo[d])||!std::isfinite(qhi[d])||
                   qlo[d]<0.||qhi[d]>S-1||qlo[d]>qhi[d])return false;
                first[d]=std::min(int(std::floor(qlo[d])),S-2);
                last[d]=std::min(int(std::floor(qhi[d])),S-2);
            }
            unsigned componentNodes=0;
            for(int z=first[2];z<=last[2];++z)
            for(int y=first[1];y<=last[1];++y)
            for(int x=first[0];x<=last[0];++x)
            for(int k=0;k<8;++k){
                const int bit[3]={k&1,(k>>1)&1,(k>>2)&1};
                const int lower[3]={x,y,z};
                bool possible=true;
                for(int d=0;d<3;++d)
                    possible&=bit[d]?qhi[d]>lower[d]:qlo[d]<lower[d]+1.;
                if(!possible)continue;
                const int i=LocalWater::index(x+bit[0],y+bit[1],z+bit[2]);
                ++componentNodes;
                if(solid[i]||solid[WaterFlow::neighbor(i,axis,1)])return false;
            }
            if(!componentNodes)return false;
            checked+=componentNodes;
        }
        return true;
    }
public:
    PalmWetAdmission(const scalevr::LabWorld& world,const scalevr::WetFootprint& footprint,
                     const LocalWater& water,const CanonicalWetDomain& domain,
                     TerrainWaterMaskCache& cache,Vec worldOffset={})
        :world_(world),footprint_(footprint),water_(water),domain_(domain),cache_(cache),
         worldOffset_(worldOffset),origin_(water.origin),cellSize_(water.cellSize),
         density_(water.density),cellMass_(water.cellMass){}

    // start/end are world-space palm centers. The .05m swept AABB must not
    // intersect bed or construction; partial surface immersion is measured
    // separately and remains legal when its actual force stencil is supported.
    Report inspect(Vec start,Vec end)const{
        Report out;
        if(!domain_.ready()||!finite(start)||!finite(end)||!WaterFlow::valid(water_)||
           !finite(worldOffset_)||!metadataCurrent())return out;
        const Vec low{std::min(start.x,end.x),std::min(start.y,end.y),std::min(start.z,end.z)};
        const Vec high{std::max(start.x,end.x),std::max(start.y,end.y),std::max(start.z,end.z)};
        const Box swept{low-Radius,high+Radius};
        const auto clearance=scalevr::wetClearance(world_,footprint_,swept);
        out.geometryClear=clearance.valid&&clearance.aboveBed&&clearance.clearConstruction;
        const Box endpoint{end-Radius,end+Radius};
        out.measure=scalevr::measureWetBox(world_,footprint_,endpoint);
        if(!out.measure.valid)return out;
        constexpr double capacity=.1*.1*.1;
        out.wetFraction=std::clamp(out.measure.volume/capacity,0.,1.);
        out.maskCurrent=maskCurrent();
        const Box centerPath{low,high};
        out.stencilSupported=stencilSupports(centerPath,out.possibleStencilNodes);
        if(!out.geometryClear)out.status=Status::Geometry;
        else if(!out.maskCurrent)out.status=Status::GeometryChanged;
        else if(out.wetFraction<=0.)out.status=Status::NoImmersion;
        else if(!out.stencilSupported)out.status=Status::Stencil;
        else out.status=Status::Accepted;
        return out;
    }
};
}

#pragma once
#include "vr-stream.hpp"
#include <span>
namespace scalevr {
// Finite LabWorld retains canonical height and occupancy pages. Physical
// requests are independent of mesh residency, not simulated body ownership.
enum class PhysicalReason : unsigned { Player,Motion,Actor,Landing,Count };
struct PhysicalInterest { Box swept;PhysicalReason reason; };
inline PhysicalInterest sweptInterest(Vec a,Vec b,double radius,PhysicalReason reason){
    if(!finite(a)||!finite(b)||!std::isfinite(radius)||radius<0)
        return {{{1,1,1},{0,0,0}},reason};
    Vec lo,hi;
    for(int axis=0;axis<3;++axis){
        lo[axis]=std::min(a[axis],b[axis])-radius;
        hi[axis]=std::max(a[axis],b[axis])+radius;
    }
    return {{lo,hi},reason};
}
struct PhysicalResidency {
    static constexpr unsigned reasonCount=static_cast<unsigned>(PhysicalReason::Count);
    static constexpr double grace=.75;
    std::array<std::array<double,reasonCount>,ChunkCount> remaining{};
    static constexpr unsigned persistentCount(){return ChunkCount;}
    static constexpr unsigned collisionCount(){return ChunkCount;}
    static bool collisionReady(Vec p,double margin=0){
        return LabWorld::interior(p)&&std::isfinite(margin)&&margin>=0&&
            std::abs(p.x)+margin<=TerrainRadius&&std::abs(p.z)+margin<=TerrainRadius;
    }
    void update(std::span<const PhysicalInterest> requests,double elapsed){
        const double dt=std::isfinite(elapsed)?std::clamp(elapsed,0.,1.):0.;
        for(auto& page:remaining)for(auto& ttl:page)ttl=std::max(0.,ttl-dt);
        for(const auto& req:requests){
            const unsigned reason=static_cast<unsigned>(req.reason);
            const auto& b=req.swept;
            if(reason>=reasonCount||!finite(b.lo)||!finite(b.hi)||
               b.lo.x>b.hi.x||b.lo.y>b.hi.y||b.lo.z>b.hi.z)continue;
            for(int id=0;id<ChunkCount;++id){
                const auto c=chunkBounds(id);
                if(b.hi.x<c.x0-TerrainRadius||b.lo.x>c.x1-TerrainRadius||
                   b.hi.z<c.z0-TerrainRadius||b.lo.z>c.z1-TerrainRadius)continue;
                remaining[id][reason]=grace;
            }
        }
    }
    bool requested(int id,PhysicalReason reason)const{
        const auto r=static_cast<unsigned>(reason);
        return id>=0&&id<ChunkCount&&r<reasonCount&&remaining[id][r]>0;
    }
    bool requested(int id)const{
        return id>=0&&id<ChunkCount&&std::any_of(remaining[id].begin(),remaining[id].end(),[](double t){return t>0;});
    }
    unsigned requestCount()const{
        unsigned n=0;for(int i=0;i<ChunkCount;++i)n+=requested(i);return n;
    }
};
}

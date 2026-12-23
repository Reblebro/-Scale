#pragma once
#include <cstddef>
#include <algorithm>
#include <cmath>
#include <limits>
namespace terrain_view_budget {
// Native comparisons found repeatable coastal gains, not a consistent
// inland win. Keep the proven old order for all unqualified views.
inline bool preferNearFirst(bool seededCampaign,bool dryWaterAhead){
    return seededCampaign && dryWaterAhead;
}
// Stable nearest-first color submission. Mesh streaming/rebuild priority is
// independent; equal-distance tiles retain their original deterministic order.
// At most 49 entries: insertion sort uses no allocations or extra render pass.
template<class Tile> void nearestFirst(Tile* tiles,std::size_t count){
    for(std::size_t i=1;i<count;++i){
        const auto tile=tiles[i];
        std::size_t j=i;
        while(j>0 && tile.distanceSquared<tiles[j-1].distanceSquared){
            tiles[j]=tiles[j-1];--j;
        }
        tiles[j]=tile;
    }
}
inline bool proxyBuild(bool outer,int tier,double distanceSquared,bool authored,
                       bool hasMesh,bool previousProxy){
    if(outer)return true;
    // Fine-scale views don't need a high-detail macro mesh in unedited far
    // chunks. Keep existing full meshes instead of oscillating between LODs.
    if(tier<6||authored||(hasMesh&&!previousProxy))return false;
    return distanceSquared>18.*18.;
}
// Distance to the first *unrendered* tile on a horizontal viewing ray.
// Terrain is never fabricated or synchronously generated here. Traversal uses
// exact grid crossings and is bounded by the normal macro presentation range.
template<class Ready> double frontierDistance(double x,double z,double dx,double dz,double range,Ready ready){
    const double magnitude=std::hypot(dx,dz);
    if(!std::isfinite(x)||!std::isfinite(z)||std::abs(x)>1.e9||std::abs(z)>1.e9||!std::isfinite(range)||range<=0.||
        !std::isfinite(magnitude)||magnitude<1.e-8)return range;
    dx/=magnitude;dz/=magnitude;
    constexpr double width=32.;
    int ix=int(std::floor(x/width)),iz=int(std::floor(z/width));
    if(!ready(ix,iz))return 0.;
    const int sx=dx>=0.?1:-1,sz=dz>=0.?1:-1;
    const double inf=std::numeric_limits<double>::infinity();
    double tx=std::abs(dx)>1.e-10?((ix+(sx>0))*width-x)/dx:inf;
    double tz=std::abs(dz)>1.e-10?((iz+(sz>0))*width-z)/dz:inf;
    const double stepx=std::abs(dx)>1.e-10?width/std::abs(dx):inf;
    const double stepz=std::abs(dz)>1.e-10?width/std::abs(dz):inf;
    for(int i=0;i<16;++i){
        const double t=std::min(tx,tz);
        if(t>=range)return range;
        if(tx<=t+1.e-9){ix+=sx;tx+=stepx;}
        if(tz<=t+1.e-9){iz+=sz;tz+=stepz;}
        if(!ready(ix,iz))return std::max(0.,t);
    }
    return range;
}
inline double frontierFog(double requested,double nearPlane,double firstMissing){
    if(!std::isfinite(firstMissing)||firstMissing>=requested)return requested;
    // Fade the last known terrain into atmospheric radiance before the
    // streaming frontier. The intended draw radius stays unchanged.
    return std::min(requested,std::max(nearPlane*3.,firstMissing*.92));
}
}

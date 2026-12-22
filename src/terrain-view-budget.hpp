#pragma once
#include <cstddef>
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
}

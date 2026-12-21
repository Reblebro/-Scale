#pragma once
namespace terrain_view_budget {
inline bool proxyBuild(bool outer,int tier,double distanceSquared,bool authored,
                       bool hasMesh,bool previousProxy){
    if(outer)return true;
    // Fine-scale views don't need a high-detail macro mesh in unedited far
    // chunks. Keep existing full meshes instead of oscillating between LODs.
    if(tier<6||authored||(hasMesh&&!previousProxy))return false;
    return distanceSquared>18.*18.;
}
}

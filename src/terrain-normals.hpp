#pragma once
#include "math.hpp"
#include <unordered_map>
#include <vector>
#include <algorithm>
namespace horizon {
// Preserve face accumulation order, quantization, blending and original
// triangle order exactly. References into an unordered_map remain valid
// across rehashes. Reuse the lookup and normalized sum for each corner.
template<class Points> void smoothTerrainNormals(Points& points){
    struct NormalSum {Vec sum;};
    std::unordered_map<Cell,NormalSum,CellHash> normals;
    normals.reserve(std::min<std::size_t>(points.size()/3,65536));
    std::vector<NormalSum*> corners;
    corners.reserve(points.size());
    const auto key=[](const auto& v){
        return Cell{int(std::lround(v.x*1048576.0)),int(std::lround(v.y*1048576.0)),
                    int(std::lround(v.z*1048576.0))};
    };
    for(std::size_t i=0;i<points.size();i+=3){
        const auto& a=points[i];const auto& b=points[i+1];const auto& c=points[i+2];
        const Vec face=cross(Vec{b.x-a.x,b.y-a.y,b.z-a.z},Vec{c.x-a.x,c.y-a.y,c.z-a.z});
        for(int j=0;j<3;++j){
            auto& entry=normals[key(points[i+j])];entry.sum+=face;
            corners.push_back(&entry);
        }
    }
    for(auto& [key,entry]:normals){(void)key;entry.sum=unit(entry.sum);}
    for(std::size_t i=0;i<points.size();++i){
        auto& v=points[i];
        const Vec face{v.nx,v.ny,v.nz},average=corners[i]->sum;
        if(dot(average,face)<=0)continue;
        const auto normal=unit(average*0.86+face*0.14);
        v.nx=normal.x;v.ny=normal.y;v.nz=normal.z;
    }
}
}

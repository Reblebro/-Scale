#pragma once
#include "vr-terrain.hpp"
#include "vr-stereo.hpp"
#include <span>

namespace scalevr {
// This read-only intersection uses precisely the triangles submitted to
// GLES, not a different continuous approximation of the terrain.
struct SurfaceHit {Vec point;double distance;std::size_t triangle;};
inline constexpr double SelectReach=8.0;
inline std::optional<SurfaceHit> selectTerrain(std::span<const TerrainVertex> mesh,Vec from,Vec direction,double reach=SelectReach){
    if(!finite(from)||!finite(direction)||!std::isfinite(reach)||reach<=0||mesh.size()%3)return {};
    const double magnitude=length(direction);
    if(!std::isfinite(magnitude)||magnitude<1e-9)return {};
    direction=direction/magnitude;
    const Vec limit=from+direction*reach;
    if(!finite(limit))return {};
    const auto point=[](const TerrainVertex& v){return Vec{v.x,v.y,v.z};};
    std::optional<SurfaceHit> hit;
    double nearest=reach;
    for(std::size_t i=0;i<mesh.size();i+=3){
        const Vec a=point(mesh[i]),b=point(mesh[i+1]),c=point(mesh[i+2]);
        if(!finite(a)||!finite(b)||!finite(c))continue;
        // Reject triangles outside the bounded ray segment before intersection.
        bool outside=false;
        for(int axis=0;axis<3;++axis)
            outside|=std::max({a[axis],b[axis],c[axis]})<std::min(from[axis],limit[axis])-1e-7 ||
                     std::min({a[axis],b[axis],c[axis]})>std::max(from[axis],limit[axis])+1e-7;
        if(outside)continue;
        const Vec e1=b-a,e2=c-a,p=cross(direction,e2);
        const double det=dot(e1,p);
        if(std::abs(det)<1e-10)continue;
        const Vec s=from-a;
        const double u=dot(s,p)/det;
        if(u< -1e-7||u>1+1e-7)continue;
        const Vec crossS=cross(s,e1);
        const double v=dot(direction,crossS)/det;
        if(v< -1e-7||u+v>1+1e-7)continue;
        const double t=dot(e2,crossS)/det;
        if(t<1e-5||t>nearest||(hit&&t>=nearest))continue;
        nearest=t;hit=SurfaceHit{from+direction*t,t,i/3};
    }
    return hit;
}
// After focus loss, a held trigger cannot accidentally select anything.
struct SelectionTrigger {
    bool armed=false;
    bool press(double value,bool tracked){
        if(!tracked||!std::isfinite(value)){armed=false;return false;}
        if(value<.20){armed=true;return false;}
        if(value<.75||!armed)return false;
        armed=false;return true;
    }
};
}

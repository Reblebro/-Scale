#pragma once
#include "leviathan-debris-water.hpp"

namespace leviathan::structure {
// Geometric quantities only. The projection is the silhouette of the wet
// volume, including its artificial water-plane cap in the closed-polyhedron
// projection identity. The cap is NEVER counted as wetted solid surface.
// No drag coefficient, viscosity, pressure, force, or water mutation here.
struct WetCubeArea {
    double projectedM2{},wettedSolidM2{},waterplaneM2{};
};
inline std::optional<WetCubeArea> wetCubeArea(Vec center,double side,Orientation q,
                                             double surfaceY,Vec direction){
    const double norm=std::hypot(std::hypot(q.x,q.y),std::hypot(q.z,q.w));
    const double n=length(direction),areaScale=side*side,relative=surfaceY-center.y;
    if(!finite(center)||!finite(direction)||!std::isfinite(n)||n<=1e-12||
       !std::isfinite(norm)||std::abs(norm-1.)>1e-10||
       !std::isfinite(side)||side<=0||!std::isfinite(areaScale)||areaScale<=0||
       !std::isfinite(surfaceY)||!std::isfinite(relative))return {};
    q=scalevr::normalized(q);
    direction=direction/n;
    std::array<Vec,8> v{};
    double low=1.,high=-1.;
    for(unsigned i=0;i<v.size();++i){
        v[i]=scalevr::rotate(q,{i&1?.5:-.5,i&2?.5:-.5,i&4?.5:-.5});
        low=std::min(low,v[i].y);high=std::max(high,v[i].y);
    }
    const double h=relative/side;
    if(h<=low)return WetCubeArea{};
    if(h>=high){
        const auto full=cubeProjectedArea(q,direction);
        if(!full||!std::isfinite(6.*areaScale))return {};
        return WetCubeArea{*full*areaScale,6.*areaScale,0.};
    }
    // Face indices are ordered consistently. Orient area vectors explicitly
    // using the rotated outward face normals, not a winding assumption.
    constexpr std::array<std::array<unsigned,4>,6> faces{{
        {{0,2,6,4}},{{1,5,7,3}},{{0,4,5,1}},
        {{2,3,7,6}},{{0,1,3,2}},{{4,6,7,5}}
    }};
    constexpr std::array<Vec,6> normals{{
        {-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}
    }};
    double solid=0.,sumProjection=0.,verticalFlux=0.;
    for(unsigned f=0;f<faces.size();++f){
        std::array<Vec,6> poly{};unsigned count=0;
        for(unsigned j=0;j<4;++j){
            const Vec a=v[faces[f][j]],b=v[faces[f][(j+1)%4]];
            const bool wa=a.y<=h,wb=b.y<=h;
            if(wa)poly[count++]=a;
            if(wa!=wb){
                Vec p=a+(b-a)*((h-a.y)/(b.y-a.y));p.y=h;
                poly[count++]=p;
            }
        }
        double faceArea=0.;
        for(unsigned i=1;i+1<count;++i)
            faceArea+=.5*length(cross(poly[i]-poly[0],poly[i+1]-poly[0]));
        const Vec outward=scalevr::rotate(q,normals[f]);
        solid+=faceArea;
        sumProjection+=faceArea*std::abs(dot(outward,direction));
        verticalFlux+=faceArea*outward.y;
    }
    // Divergence theorem for the constant vertical unit vector: the
    // outward flux of the closed clipped polyhedron is zero. Its missing
    // top cap has +Y normal and area equal to -wet-solid vertical flux.
    const double cap=-verticalFlux;
    if(cap< -1e-12||cap>std::sqrt(3.)+1e-12||solid>6.+1e-12)return {};
    const double capArea=std::max(0.,cap);
    const double projected=.5*(sumProjection+capArea*std::abs(direction.y));
    WetCubeArea out{projected*areaScale,solid*areaScale,capArea*areaScale};
    if(!std::isfinite(out.projectedM2)||!std::isfinite(out.wettedSolidM2)||
       !std::isfinite(out.waterplaneM2))return {};
    return out;
}
}

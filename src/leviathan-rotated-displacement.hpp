#pragma once
#include "leviathan-cube-displacement.hpp"

namespace leviathan::structure {
// Geometry only: a rotated homogeneous cube clipped by a horizontal plane.
// Clip in normalized, center-relative coordinates. The reference point is
// on the cut face, so that face contributes zero tetrahedral volume. The
// remaining clipped convex faces form disjoint tetrahedra with that point.
// No pressure, buoyancy, drag, fluid reaction or body advancement here.
inline std::optional<CubeDisplacement> rotatedCubeDisplacement(
    Vec center,double side,Orientation orientation,double surfaceY){
    if(!finite(center)||!std::isfinite(side)||side<=0||!std::isfinite(surfaceY))return {};
    const double full=side*side*side,relative=surfaceY-center.y;
    const double norm=std::hypot(std::hypot(orientation.x,orientation.y),
                                 std::hypot(orientation.z,orientation.w));
    if(!std::isfinite(full)||full<=0||!std::isfinite(relative)||
       !std::isfinite(norm)||std::abs(norm-1.)>1e-10)return {};
    orientation=scalevr::normalized(orientation);
    std::array<Vec,8> v{};
    double low=1.,high=-1.;
    for(unsigned i=0;i<v.size();++i){
        v[i]=scalevr::rotate(orientation,{i&1?.5:-.5,i&2?.5:-.5,i&4?.5:-.5});
        low=std::min(low,v[i].y);high=std::max(high,v[i].y);
    }
    const double h=relative/side;
    if(h<=low)return CubeDisplacement{0.,center};
    if(h>=high)return CubeDisplacement{full,center};
    constexpr std::array<std::array<unsigned,4>,6> faces{{
        {{0,2,6,4}},{{1,5,7,3}},{{0,4,5,1}},
        {{2,3,7,6}},{{0,1,3,2}},{{4,6,7,5}}
    }};
    struct Polygon{std::array<Vec,6> p{};unsigned count{};};
    std::array<Polygon,6> clipped{};
    std::optional<Vec> reference;
    for(unsigned f=0;f<faces.size();++f){
        auto& poly=clipped[f];
        for(unsigned j=0;j<4;++j){
            const Vec a=v[faces[f][j]],b=v[faces[f][(j+1)%4]];
            const bool wetA=a.y<=h,wetB=b.y<=h;
            if(wetA)poly.p[poly.count++]=a;
            if(wetA!=wetB){
                Vec p=a+(b-a)*((h-a.y)/(b.y-a.y));p.y=h;
                poly.p[poly.count++]=p;
                if(!reference)reference=p;
            }
        }
    }
    if(!reference)return {};
    double fraction=0.;Vec moment{};
    for(const auto& face:clipped){
        for(unsigned i=1;i+1<face.count;++i){
            const Vec a=face.p[0],b=face.p[i],c=face.p[i+1];
            const double tetra=std::abs(dot(a-*reference,cross(b-*reference,c-*reference)))/6.;
            fraction+=tetra;
            moment+=(a+b+c+*reference)*(tetra*.25);
        }
    }
    // Near-tangent cuts can be below floating-point resolution; report zero
    // only if the computed volume is zero. Never manufacture a wet centroid.
    if(!std::isfinite(fraction)||fraction<0||fraction>1.+1e-12||!finite(moment))return {};
    if(fraction==0.)return CubeDisplacement{0.,center};
    const double wet=full*std::min(1.,fraction);
    const Vec centroid=center+moment*(side/fraction);
    if(!std::isfinite(wet)||!finite(centroid))return {};
    return CubeDisplacement{wet,wet>0?centroid:center};
}
inline std::optional<CubeDisplacement> rotatedFragmentDisplacement(const Fragment& f,double surfaceY){
    if(f.matter!=FullVolume||f.rigid.body.volume!=1.||!f.rigid.valid())return {};
    return rotatedCubeDisplacement(f.rigid.body.position,1.,f.rigid.orientation,surfaceY);
}
}

#pragma once
#include "leviathan-structure.hpp"

namespace leviathan::structure {
// Shape-specific geometrical displacement, no force or fluid mutation.
// A flat horizontal water interface and an axis-aligned cube only.
// W10 owns hydrostatics, pressure traction, fluid reaction and force limits.
struct CubeDisplacement {
    double volumeM3{};
    Vec centroid{}; // undefined physically when volume is zero; returns center
};
inline std::optional<CubeDisplacement> uprightCubeDisplacement(Vec center,double side,double surfaceY){
    if(!finite(center)||!std::isfinite(side)||side<=0||!std::isfinite(surfaceY))return {};
    const double full=side*side*side;
    const double relative=surfaceY-center.y;
    if(!std::isfinite(full)||full<=0||!std::isfinite(relative)||
       !std::isfinite(center.y-side*.5)||!std::isfinite(center.y+side*.5))return {};
    // Fraction of vertical extent below the plane. Compute in relative space.
    const double fraction=std::clamp(relative/side+.5,0.,1.);
    CubeDisplacement result{full*fraction,center};
    if(fraction>0)result.centroid.y+=side*(fraction-1.)*.5;
    if(!std::isfinite(result.volumeM3)||!finite(result.centroid))return {};
    return result;
}
inline std::optional<CubeDisplacement> fragmentDisplacement(const Fragment& f,double surfaceY){
    // Only current unit-cube reference fragments. A rotated cube needs
    // polyhedral clipping; do not silently substitute spherical buoyancy.
    if(f.matter!=FullVolume||f.rigid.body.volume!=1.||!f.rigid.valid())return {};
    const auto q=f.rigid.orientation;
    const double imaginary=std::hypot(q.x,q.y,q.z);
    if(imaginary>1e-10||std::abs(std::abs(q.w)-1.)>1e-10)return {};
    return uprightCubeDisplacement(f.rigid.body.position,1.,surfaceY);
}
}

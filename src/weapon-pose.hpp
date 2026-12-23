#pragma once
#include "math.hpp"

// Camera-relative first-person presentation only. Gameplay rays remain owned
// by the camera. The field vertex shader applies incline then world yaw;
// positive incline sends local +Z toward +Y (GLSL column-major matrices).
namespace weaponpose {
inline constexpr double Scale=.64, Forward=.72, Side=.49, Drop=.32;
inline constexpr Vec OpticCenter{0,.316,-.224};
inline constexpr double RearZ=-.98, UpperY=.44, Clearance=.025;
// Aim progress advances in seconds; easing is applied only at presentation.
inline double advanceAim(double progress,bool aim,double dt){
    return std::clamp(progress+std::max(0.,dt)*(aim?1./.13:-1./.105),0.,1.);
}
inline double easeAim(double progress){
    const double t=std::clamp(progress,0.,1.);
    return t*t*(3.-2.*t);
}
inline double recoverVisual(double remaining,double dt,double rate=4.){
    if(!std::isfinite(remaining)||!std::isfinite(dt)||!std::isfinite(rate))return 0.;
    return std::max(0.,std::clamp(remaining,0.,1.)-std::max(0.,dt)*std::clamp(rate,0.,8.));
}
inline double visualKick(double remaining){
    const double t=std::clamp(remaining,0.,1.);
    return t*t;
}
struct Pose {
    Vec origin;
    double heading, incline, scale;
    Vec point(Vec p) const {
        const double c=std::cos(incline),s=std::sin(incline);
        const double cy=std::cos(heading),sy=std::sin(heading);
        const Vec q{p.x,c*p.y+s*p.z,-s*p.y+c*p.z};
        return origin+Vec{cy*q.x+sy*q.z,q.y,-sy*q.x+cy*q.z}*scale;
    }
};
inline Pose make(Vec eye,double yaw,double pitch,double size,double nearPlane,
                 double ads,double recoil,double sway,double walkCycle) {
    const Vec forward=viewDirection(yaw,pitch);
    const Vec right{std::cos(yaw),0,std::sin(yaw)};
    const Vec up=cross(right,forward);
    const double kick=std::clamp(recoil,0.,1.);
    const double localPitch=.06*kick;
    const double c=std::cos(localPitch),s=std::sin(localPitch);
    const double bob=.018*std::clamp(sway,0.,1.);
    double x=Side+std::sin(walkCycle)*bob;
    double y=-Drop-std::cos(walkCycle)*bob+.022*kick;
    double z=Forward-.085*kick;
    if(ads>0){
        const double blend=easeAim(ads);
        // Keep the optic centered while the receiver kicks around it.
        // Hip bob is intentionally suppressed while aiming down sights.
        x=std::lerp(x,0.,blend);
        y=std::lerp(y,-Scale*(c*OpticCenter.y+s*OpticCenter.z),blend);
        z+=blend*Scale*(OpticCenter.z-(-s*OpticCenter.y+c*OpticCenter.z));
    }
    // The stock has a finite rear extent. Bound its nearest possible depth
    // in camera space, including recoil, instead of changing model scale or
    // reducing the supported camera pitch. Bounds cover the authored mesh.
    const double rearDepth=Scale*(c*RearZ-s*UpperY);
    z=std::max(z,nearPlane/size+Clearance-rearDepth);
    return {eye+(right*x+up*y+forward*z)*size,Pi-yaw,pitch+localPitch,Scale*size};
}
}

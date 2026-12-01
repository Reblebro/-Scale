#pragma once
// Unjittered camera-relative pixel motion. Previous minus current, y-down.
// CPU reference for the future native velocity attachment, not a DLSS dispatch.
#include "math.hpp"
#include "dlss-integration.hpp"
#include <optional>
#include <cmath>
#include <cstdint>
namespace temporal {
struct Camera { Vec eye,forward,right,up; double focal=1,nearPlane=.001; };
struct Frame {
    Camera camera;
    dlss::Extent render{},output{};
    std::uint64_t frame{},world{},realm{};
    double scale=1;
    bool cut=false;
};
struct Pixel {double x,y;};
inline bool finite(Vec p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
inline bool valid(const Camera& c){
    return finite(c.eye)&&finite(c.forward)&&finite(c.right)&&finite(c.up)&&
        std::isfinite(c.focal)&&c.focal>0&&std::isfinite(c.nearPlane)&&c.nearPlane>0&&
        std::abs(length(c.forward)-1)<1e-5&&std::abs(length(c.right)-1)<1e-5&&
        std::abs(length(c.up)-1)<1e-5&&std::abs(dot(c.forward,c.right))<1e-5&&
        std::abs(dot(c.forward,c.up))<1e-5&&std::abs(dot(c.right,c.up))<1e-5;
}
inline bool extent(dlss::Extent e){return e.width>0&&e.height>0;}
inline bool same(dlss::Extent a,dlss::Extent b){return a.width==b.width&&a.height==b.height;}
inline std::optional<Pixel> project(const Camera& c,dlss::Extent size,Vec world){
    if(!valid(c)||!extent(size)||!finite(world))return {};
    const Vec d=world-c.eye; // subtract in double BEFORE converting to GPU floats
    const double z=dot(d,c.forward);
    if(!std::isfinite(z)||z<=c.nearPlane)return {};
    const double f=.5*size.height*c.focal/z;
    Pixel p{.5*size.width+dot(d,c.right)*f,.5*size.height-dot(d,c.up)*f};
    if(!std::isfinite(p.x)||!std::isfinite(p.y))return {};
    return p;
}
inline bool reset(const Frame& old,const Frame& now){
    if(!valid(old.camera)||!valid(now.camera)||!extent(old.render)||!extent(now.render)||
       !extent(old.output)||!extent(now.output)||!std::isfinite(old.scale)||!std::isfinite(now.scale)||
       old.scale<=0||now.scale<=0||old.cut||now.cut||old.world!=now.world||old.realm!=now.realm||
       now.frame<=old.frame||now.frame-old.frame!=1||
       !same(old.render,now.render)||!same(old.output,now.output))return true;
    const double ratio=now.scale/old.scale;
    // Scale and teleport thresholds are conservative starting policies;
    // tune from actual disocclusion captures, never from a fabricated FPS claim.
    return ratio<.8||ratio>1.25||length(now.camera.eye-old.camera.eye)>8*now.scale||
        dot(old.camera.forward,now.camera.forward)<.5||
        std::abs(now.camera.focal/old.camera.focal-1)>.05;
}
inline std::optional<Pixel> motion(const Frame& old,const Frame& now,Vec previousPosition,Vec currentPosition){
    if(reset(old,now))return {};
    auto a=project(old.camera,old.render,previousPosition),b=project(now.camera,now.render,currentPosition);
    if(!a||!b)return {};
    return Pixel{a->x-b->x,a->y-b->y};
}
}

#pragma once
#include "math.hpp"
#include <stdexcept>

namespace scalevr {
// OpenXR and !Scale share +Y up, +X right, -Z forward.
// Keep tracking in physical metres; only the game-world conversion changes.
struct Quaternion {double x{},y{},z{},w{1};};
struct Pose {Vec position; Quaternion orientation;};
struct Fov {double left,right,down,up;};
using Matrix=std::array<float,16>; // column-major OpenGL, clip Z [-1,1]
inline bool finite(Vec v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
inline Quaternion normalized(Quaternion q){
    double n=std::hypot(std::hypot(q.x,q.y),std::hypot(q.z,q.w));
    if(!std::isfinite(n)||n<1e-12)throw std::invalid_argument("invalid tracked orientation");
    return {q.x/n,q.y/n,q.z/n,q.w/n};
}
inline Vec rotate(Quaternion q,Vec v){
    q=normalized(q);Vec u{q.x,q.y,q.z};
    return v+cross(u,v)*(2*q.w)+cross(u,cross(u,v))*2;
}
inline Vec worldPosition(Pose p,Vec origin,double unitsPerMetre){
    if(!finite(p.position)||!finite(origin)||!std::isfinite(unitsPerMetre)||unitsPerMetre<=0)
        throw std::invalid_argument("invalid tracked position or scale");
    Vec result=origin+p.position*unitsPerMetre;
    if(!finite(result))throw std::invalid_argument("world position overflow");
    return result;
}
inline Matrix view(Pose p,Vec origin={},double unitsPerMetre=1){
    Vec e=worldPosition(p,origin,unitsPerMetre);
    Vec r=rotate(p.orientation,{1,0,0}),u=rotate(p.orientation,{0,1,0}),b=rotate(p.orientation,{0,0,1});
    return {float(r.x),float(u.x),float(b.x),0,
            float(r.y),float(u.y),float(b.y),0,
            float(r.z),float(u.z),float(b.z),0,
            float(-dot(r,e)),float(-dot(u,e)),float(-dot(b,e)),1};
}
inline Matrix projection(Fov f,double nearZ,double farZ){
    if(!std::isfinite(nearZ)||!std::isfinite(farZ)||nearZ<=0||farZ<=nearZ||
       !(f.left> -Pi/2&&f.right<Pi/2&&f.down> -Pi/2&&f.up<Pi/2&&f.left<f.right&&f.down<f.up))
        throw std::invalid_argument("invalid eye frustum");
    double l=std::tan(f.left),r=std::tan(f.right),d=std::tan(f.down),u=std::tan(f.up);
    return {float(2/(r-l)),0,0,0,0,float(2/(u-d)),0,0,
        float((r+l)/(r-l)),float((u+d)/(u-d)),float(-(farZ+nearZ)/(farZ-nearZ)),-1,
        0,0,float(-2*farZ*nearZ/(farZ-nearZ)),0};
}
inline Matrix multiply(const Matrix& a,const Matrix& b){
    Matrix m{};for(int col=0;col<4;++col)for(int row=0;row<4;++row)
        for(int k=0;k<4;++k)m[col*4+row]+=a[k*4+row]*b[col*4+k];
    return m;
}
inline constexpr double frameBudgetMs(double hz){return hz>0?1000./hz:0;}
}

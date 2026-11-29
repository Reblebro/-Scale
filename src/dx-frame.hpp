#pragma once
// Portable DirectX view / frame bridge. No Windows SDK or GL context required.
// The row-vector, row-major matrix follows !Scale's existing View basis and
// fov scalar (the focal scale used by its OpenGL world vertex shader).
#include "render.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <iterator>
#include <stdexcept>
#include <type_traits>

namespace dxframe {
struct Matrix {
    float m[16]{};
    constexpr float& at(int r,int c){return m[r*4+c];}
    constexpr float at(int r,int c)const{return m[r*4+c];}
};
inline Matrix product(const Matrix& a,const Matrix& b){
    Matrix result{};
    for(int r=0;r<4;++r)for(int c=0;c<4;++c)
        for(int k=0;k<4;++k)result.at(r,c)+=a.at(r,k)*b.at(k,c);
    return result;
}
inline std::array<float,4> transform(const std::array<float,4>& v,const Matrix& m){
    std::array<float,4> out{};
    for(int c=0;c<4;++c)for(int r=0;r<4;++r)out[c]+=v[r]*m.at(r,c);
    return out;
}
inline bool finite(Vec v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
inline Matrix cameraMatrix(Vec eye,Vec forward,Vec upwards){
    if(!finite(eye)||!finite(forward)||!finite(upwards))
        throw std::invalid_argument("non-finite DirectX camera");
    const Vec f=unit(forward);
    if(length(f)<0.5)throw std::invalid_argument("invalid camera forward vector");
    Vec right=unit(cross(upwards,f));
    if(length(right)<0.5)right=unit(cross(std::abs(f.y)<0.9?Vec{0,1,0}:Vec{0,0,1},f));
    const Vec up=cross(f,right);
    Matrix m{};
    m.at(0,0)=float(right.x);m.at(0,1)=float(up.x);m.at(0,2)=float(f.x);
    m.at(1,0)=float(right.y);m.at(1,1)=float(up.y);m.at(1,2)=float(f.y);
    m.at(2,0)=float(right.z);m.at(2,1)=float(up.z);m.at(2,2)=float(f.z);
    m.at(3,0)=float(-dot(right,eye));m.at(3,1)=float(-dot(up,eye));
    m.at(3,2)=float(-dot(f,eye));m.at(3,3)=1;
    return m;
}
inline Matrix projection(float fovScale,float aspect,float nearPlane,float farPlane){
    if(!std::isfinite(fovScale)||!std::isfinite(aspect)||!std::isfinite(nearPlane)||
       !std::isfinite(farPlane)||fovScale<=0||aspect<=0||nearPlane<=0||farPlane<=nearPlane)
        throw std::invalid_argument("invalid DirectX view frustum");
    Matrix m{};
    m.at(0,0)=fovScale/aspect;
    m.at(1,1)=fovScale;
    // DXGI uses zero-to-one clip depth (unlike OpenGL's negative-one-to-one).
    m.at(2,2)=farPlane/(farPlane-nearPlane);
    m.at(2,3)=1.0f;
    m.at(3,2)=-(nearPlane*farPlane)/(farPlane-nearPlane);
    return m;
}
// HLSL constant buffers are 16-byte packed, and D3D12 CBV addresses require
// 256-byte alignment. One exactly aligned block also works for D3D11.
struct alignas(256) FrameConstants {
    float viewProjection[16]{};
    float cameraAndTime[4]{};
    float sunAndAmbient[4]{};
    float fogAndExposure[4]{};
    float skyColor[4]{};
};
static_assert(std::is_standard_layout_v<FrameConstants>);
static_assert(sizeof(FrameConstants)==256 && alignof(FrameConstants)==256);
static_assert(offsetof(FrameConstants,cameraAndTime)==64);
static_assert(offsetof(FrameConstants,sunAndAmbient)==80);
static_assert(offsetof(FrameConstants,fogAndExposure)==96);
static_assert(offsetof(FrameConstants,skyColor)==112);
inline FrameConstants fromView(const View& view,unsigned width,unsigned height,float elapsedSeconds){
    if(!width||!height)throw std::invalid_argument("cannot render a zero-area DX frame");
    if(!finite(view.sun)||!std::isfinite(view.ambient)||!std::isfinite(view.fog)||
       !std::isfinite(view.sky.r)||!std::isfinite(view.sky.g)||!std::isfinite(view.sky.b))
        throw std::invalid_argument("non-finite DirectX frame lighting");
    const Matrix worldToView=cameraMatrix(view.camera,view.forward,view.up);
    const auto clip=projection(view.fov,float(width)/float(height),
                               float(view.near),float(view.far));
    const auto combined=product(worldToView,clip);
    FrameConstants result{};
    std::copy(std::begin(combined.m),std::end(combined.m),result.viewProjection);
    result.cameraAndTime[0]=float(view.camera.x);
    result.cameraAndTime[1]=float(view.camera.y);
    result.cameraAndTime[2]=float(view.camera.z);
    result.cameraAndTime[3]=std::isfinite(elapsedSeconds)?elapsedSeconds:0;
    Vec sun=unit(view.sun);
    if(length(sun)<0.5)sun={0,1,0};
    result.sunAndAmbient[0]=float(sun.x);
    result.sunAndAmbient[1]=float(sun.y);
    result.sunAndAmbient[2]=float(sun.z);
    result.sunAndAmbient[3]=std::clamp(view.ambient,0.0f,1.0f);
    result.fogAndExposure[0]=float(std::clamp(view.fog*0.4,0.0,1.e6));
    result.fogAndExposure[1]=float(std::clamp(view.fog,0.01,1.e6));
    result.fogAndExposure[2]=1.0f; // future exposure integration
    result.skyColor[0]=view.sky.r;result.skyColor[1]=view.sky.g;
    result.skyColor[2]=view.sky.b;result.skyColor[3]=1.f;
    return result;
}
// The native preview is a small !Scale Geometry scene, not a world renderer.
// Keep it expressed through the same View contract that drives GL gameplay.
inline View previewView(float seconds){
    const float angle=seconds*0.17f;
    View view{};
    const Vec target{0,0.65,5};
    view.camera={std::sin(angle)*6.,2.15,std::cos(angle)*(-6.)+1.};
    view.forward=unit(target-view.camera);
    view.up={0,1,0};
    view.sun=unit({0.42+0.18*std::sin(seconds*0.07f),0.74,0.48});
    view.near=0.07;view.far=80;view.fog=40;
    view.fov=1.15f;view.ambient=0.45f;
    view.sky={0.12f,0.20f,0.32f};
    return view;
}
}

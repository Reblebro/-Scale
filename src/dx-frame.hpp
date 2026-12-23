#pragma once
// Portable DirectX view / frame bridge. No Windows SDK or GL context required.
// The row-vector, row-major matrix follows !Scale's existing View basis and
// fov scalar (the focal scale used by its OpenGL world vertex shader).
#include "render.hpp"
#include "water-frame.hpp"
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
    // Optional native replay illumination; zero keeps the legacy previews unchanged.
    float localRelic[4]{},sapRelic[2][4]{},roofCracks[2][4]{},replaySettings[4]{},waterSunTint[4]{},fieldAlignment[4]{};
};
static_assert(std::is_standard_layout_v<FrameConstants>);
static_assert(sizeof(FrameConstants)==256 && alignof(FrameConstants)==256);
// The WinSDK's older UCRT offsetof macro uses a reinterpret_cast under
// clang-cl. Use clang's constant-expression builtin for this ABI proof.
#if defined(__clang__)
static_assert(__builtin_offsetof(FrameConstants,cameraAndTime)==64);
static_assert(__builtin_offsetof(FrameConstants,sunAndAmbient)==80);
static_assert(__builtin_offsetof(FrameConstants,fogAndExposure)==96);
static_assert(__builtin_offsetof(FrameConstants,skyColor)==112);
static_assert(__builtin_offsetof(FrameConstants,localRelic)==128);
static_assert(__builtin_offsetof(FrameConstants,replaySettings)==208);
static_assert(__builtin_offsetof(FrameConstants,waterSunTint)==224);
static_assert(__builtin_offsetof(FrameConstants,fieldAlignment)==240);
#else
static_assert(offsetof(FrameConstants,cameraAndTime)==64);
static_assert(offsetof(FrameConstants,sunAndAmbient)==80);
static_assert(offsetof(FrameConstants,fogAndExposure)==96);
static_assert(offsetof(FrameConstants,skyColor)==112);
static_assert(offsetof(FrameConstants,localRelic)==128);
static_assert(offsetof(FrameConstants,replaySettings)==208);
static_assert(offsetof(FrameConstants,waterSunTint)==224);
static_assert(offsetof(FrameConstants,fieldAlignment)==240);
#endif
// v5 replay-only field uniforms. Preserve the original 256-byte prefix
// and DX11 allocation. Exact GL colours deliberately aren't quantized.
struct ReplayField {
    using Row=std::array<float,4>;
    std::array<Row,8> lamps{},tints{};
    std::array<Row,2> gates{};
    Row beam{},medium{},host{},flags{}; // host mode, gate count, lamp count, micro flag
};
struct alignas(256) ReplayFrameConstants {
    FrameConstants ordinary;
    ReplayField field;
    waterframe::Field water;
};
static_assert(sizeof(ReplayField)==352 && sizeof(ReplayFrameConstants)==768);
static_assert(alignof(ReplayFrameConstants)==256);
#if defined(__clang__)
static_assert(__builtin_offsetof(ReplayFrameConstants,field)==256);
static_assert(__builtin_offsetof(ReplayFrameConstants,water)==608);
static_assert(__builtin_offsetof(ReplayField,gates)==256);
static_assert(__builtin_offsetof(ReplayField,flags)==336);
#else
static_assert(offsetof(ReplayFrameConstants,field)==256);
static_assert(offsetof(ReplayFrameConstants,water)==608);
static_assert(offsetof(ReplayField,gates)==256);
static_assert(offsetof(ReplayField,flags)==336);
#endif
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
// Live captured gameplay uses the exact orthonormal frame already adopted
// by the GL renderer. Do not reconstruct its right axis through a different
// handedness convention, especially at nearly vertical camera pitch.
inline Matrix capturedBasis(const View& v){
    if(!finite(v.forward)||!finite(v.right)||!finite(v.up)||!finite(v.camera))
        throw std::invalid_argument("non-finite captured view");
    constexpr double tolerance=1e-5;
    for(Vec axis:{v.forward,v.right,v.up})
        if(std::abs(length(axis)-1.)>tolerance)
            throw std::invalid_argument("captured view basis is not unit length");
    if(std::abs(dot(v.forward,v.right))>tolerance||std::abs(dot(v.forward,v.up))>tolerance||
       std::abs(dot(v.right,v.up))>tolerance)
        throw std::invalid_argument("captured view basis is not orthogonal");
    Matrix m{};
    m.at(0,0)=float(v.right.x);m.at(1,0)=float(v.right.y);m.at(2,0)=float(v.right.z);
    m.at(0,1)=float(v.up.x);m.at(1,1)=float(v.up.y);m.at(2,1)=float(v.up.z);
    m.at(0,2)=float(v.forward.x);m.at(1,2)=float(v.forward.y);m.at(2,2)=float(v.forward.z);
    m.at(3,3)=1.f;
    return m;
}
inline Matrix capturedRelativeVP(const View& v,unsigned width,unsigned height){
    if(!width||!height)throw std::invalid_argument("captured viewport is empty");
    return product(capturedBasis(v),projection(v.fov,float(width)/float(height),
        float(v.near),float(v.far)));
}
inline FrameConstants fromCapturedView(const View& v,unsigned width,unsigned height,float elapsedSeconds){
    auto result=fromView(v,width,height,elapsedSeconds);
    const auto vp=capturedRelativeVP(v,width,height);
    std::copy(std::begin(vp.m),std::end(vp.m),result.viewProjection);
    result.cameraAndTime[0]=result.cameraAndTime[1]=result.cameraAndTime[2]=0.f;
    return result;
}
inline Vec orientCaptured(Vec p,double yaw,double pitch){
    if(!finite(p)||!std::isfinite(yaw)||!std::isfinite(pitch))
        throw std::invalid_argument("invalid captured geometry pose");
    const double c=std::cos(pitch),s=std::sin(pitch);
    p={p.x,c*p.y+s*p.z,-s*p.y+c*p.z};
    const double cy=std::cos(yaw),sy=std::sin(yaw);
    return {cy*p.x+sy*p.z,p.y,-sy*p.x+cy*p.z};
}
// Model-space gait and exact draw pose are applied before casting to floats.
// The 44um fractal grain and tiny hulls must never add local millimetres to a
// float absolute world coordinate.
inline Vec capturedPosition(const View& v,Vec origin,Vec local,double scale,
        double yaw,double pitch,double gait=0.){
    if(!finite(origin)||!finite(local)||!finite(v.camera)||!std::isfinite(scale)||
       scale<=0||!std::isfinite(gait))
        throw std::invalid_argument("invalid captured geometry position");
    if(gait!=0.)local.z+=gait*double((local.x>0.)-(local.x<0.))*
        std::clamp((.68-local.y)/.68,0.,1.);
    return (origin-v.camera)+orientCaptured(local,yaw,pitch)*scale;
}
inline std::array<float,4> projectCaptured(const View& v,unsigned w,unsigned h,Vec relative){
    if(!finite(relative))throw std::invalid_argument("non-finite eye-relative vertex");
    return transform({float(relative.x),float(relative.y),float(relative.z),1.f},
        capturedRelativeVP(v,w,h));
}
inline bool logarithmicDepth(const View& v){
    return std::isfinite(v.near)&&std::isfinite(v.far)&&v.near>0.&&v.far/v.near>2.e6;
}
inline double capturedDepth(const View& v,double forwardDistance){
    if(!(v.near>0.)||!(v.far>v.near)||!std::isfinite(v.near)||
       !std::isfinite(v.far)||!std::isfinite(forwardDistance)||forwardDistance<=0.)
        throw std::invalid_argument("invalid captured depth");
    if(logarithmicDepth(v))return std::clamp(
        std::log2(std::max(forwardDistance/v.near,1.))/std::log2(v.far/v.near),0.,1.);
    return std::clamp(v.far/(v.far-v.near)*(1.-v.near/forwardDistance),0.,1.);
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

#pragma once
#include "math.hpp"
#include <vector>
#include <string>
#include <cmath>
namespace rtbridge {
inline constexpr unsigned Width=320,Height=180;
inline constexpr size_t MaxVertices=600000,MaxBlocks=64;
struct Request{
    // 5 vec4s: forward/near, right/focal, up/aspect, sun/far, eye/unused.
    std::array<float,20> camera{};
    std::vector<float> vertices; // anchor-relative triangle soup, xyz
    std::vector<size_t> ends; // optional mesh boundaries, measured in floats
};
inline bool valid(const Request& r){
    if(r.vertices.empty()||r.vertices.size()%9||r.vertices.size()>MaxVertices*3)return false;
    if(r.ends.size()>MaxBlocks)return false;
    size_t prev=0;
    for(size_t end:r.ends){if(end<=prev||end>r.vertices.size()||end%9)return false;prev=end;}
    if(!r.ends.empty()&&prev!=r.vertices.size())return false;
    for(float x:r.camera)if(!std::isfinite(x))return false;
    for(float x:r.vertices)if(!std::isfinite(x))return false;
    return r.camera[3]>0&&r.camera[7]>0&&r.camera[11]>0&&r.camera[15]>r.camera[3];
}
// Keep local geometry stable during ordinary camera motion. The anchor is
// quantized before conversion to float, retaining double-precision subtraction.
inline bool supportedScale(double body){return std::isfinite(body)&&body>=1./1048576&&body<=1e6;}
// Binary scale buckets make anchor changes infrequent during smooth zoom.
// Keep the old metre-sized path for normal-size players.
inline double sceneUnit(double body){return body>=.25?1.:std::exp2(std::floor(std::log2(body)));}
inline Vec sceneAnchor(Vec eye,double unit=1){const double grid=8*unit;return {std::floor(eye.x/grid)*grid,std::floor(eye.y/grid)*grid,std::floor(eye.z/grid)*grid};}
inline double traceFar(double farPlane,double unit){return unit<1?std::min(farPlane/unit,256.):farPlane;}
inline bool outsideLocal(Vec a,Vec b,Vec c,double radius=512.){
    for(int i=0;i<3;++i)if(std::min({a[i],b[i],c[i]})>radius||std::max({a[i],b[i],c[i]})< -radius)return true;
    return false;
}
// Clip only the micro-scale working volume. This keeps huge parent
// triangles crossing the local neighbourhood without storing huge floats.
inline void localTriangle(std::vector<float>& out,Vec a,Vec b,Vec c,double radius=512.){
    if(outsideLocal(a,b,c,radius))return;
    const auto inside=[&](Vec p){return std::max({std::abs(p.x),std::abs(p.y),std::abs(p.z)})<=radius;};
    const auto emit=[&](Vec p,Vec q,Vec r){
        if(out.size()/3+3>MaxVertices)return;
        for(Vec v:{p,q,r})out.insert(out.end(),{float(v.x),float(v.y),float(v.z)});
    };
    if(inside(a)&&inside(b)&&inside(c)){emit(a,b,c);return;}
    std::array<Vec,12> p{},q{};p[0]=a;p[1]=b;p[2]=c;size_t n=3;
    for(int axis=0;axis<3;++axis)for(int sign:{-1,1}){
        size_t m=0;
        for(size_t i=0;i<n;++i){
            Vec x=p[i],y=p[(i+1)%n];
            double dx=radius-sign*x[axis],dy=radius-sign*y[axis];
            if(dx>=0)q[m++]=x;
            if((dx>=0)!=(dy>=0))q[m++]=x+(y-x)*(dx/(dx-dy));
        }
        p=q;n=m;if(n<3)return;
    }
    for(size_t i=1;i+1<n;++i)emit(p[0],p[i],p[i+1]);
}
inline Vec transform(Vec local,Vec relative,double scale,double yaw,double pitch,double gait){
    if(gait!=0)local.z+=gait*(local.x>0?1:local.x<0?-1:0)*std::clamp((.68-local.y)/.68,0.,1.);
    const double cy=std::cos(yaw),sy=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
    Vec tilted{local.x,cp*local.y+sp*local.z,-sp*local.y+cp*local.z};
    return relative+Vec{cy*tilted.x+sy*tilted.z,tilted.y,-sy*tilted.x+cy*tilted.z}*scale;
}
struct Stats {std::uint64_t builds{},reuses{},blockBuilds{},blockReuses{};};
bool shadows(const Request&,const char* shader,std::vector<float>& result,std::string& error,Stats* stats=nullptr);
}

#pragma once
#include "math.hpp"
#include <vector>
#include <string>
#include <cmath>
namespace rtbridge {
inline constexpr unsigned Width=320,Height=180;
inline constexpr size_t MaxVertices=600000,MaxBlocks=64;
using Transform=std::array<float,12>;
inline constexpr Transform Identity{1,0,0,0,0,1,0,0,0,0,1,0};
inline Transform instanceTransform(Vec relative,double scale,double yaw,double pitch){
    const double cy=std::cos(yaw),sy=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
    return {float(scale*cy),float(-scale*sy*sp),float(scale*sy*cp),float(relative.x),
        0,float(scale*cp),float(scale*sp),float(relative.y),
        float(-scale*sy),float(-scale*cy*sp),float(scale*cy*cp),float(relative.z)};
}
struct Request{
    // 5 vec4s: forward/near, right/focal, up/aspect, sun/far, eye/unused.
    std::array<float,20> camera{};
    std::vector<float> vertices; // anchor-relative triangle soup, xyz
    std::vector<size_t> ends; // optional mesh boundaries, measured in floats
    std::vector<Transform> transforms; // per-block local-to-scene matrix; empty means identity
};
inline bool valid(const Request& r){
    if(r.vertices.empty()||r.vertices.size()%9||r.vertices.size()>MaxVertices*3)return false;
    if(r.ends.size()>MaxBlocks||(!r.transforms.empty()&&r.transforms.size()!=r.ends.size()))return false;
    for(const auto& t:r.transforms){
        for(float x:t)if(!std::isfinite(x))return false;
        const double det=double(t[0])*(double(t[5])*t[10]-double(t[6])*t[9])-double(t[1])*(double(t[4])*t[10]-double(t[6])*t[8])+double(t[2])*(double(t[4])*t[9]-double(t[5])*t[8]);
        if(!std::isfinite(det)||det==0)return false;
    }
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
// The raster cut classifies an interpolated surface point minus its
// interpolated (rotated, not normalized) normal times the owner inset.
// Keep position and classification coordinates together across plane splits.
struct CutPoint {Vec position,owner;};
template<class Emit> void cutTriangle(std::array<CutPoint,3> triangle,Box cut,bool keepInside,Emit emit){
    std::array<CutPoint,16> remaining{},inside{},outside{};
    std::copy(triangle.begin(),triangle.end(),remaining.begin());
    size_t n=3;
    const auto fan=[&](const auto& p,size_t count){
        for(size_t i=1;i+1<count;++i){
            const Vec a=p[0].position,b=p[i].position,c=p[i+1].position;
            if(length(cross(b-a,c-a))>1e-18)emit(a,b,c);
        }
    };
    for(int axis=0;axis<3;++axis)for(int high=0;high<2;++high){
        size_t ni=0,no=0;
        const auto distance=[&](CutPoint p){return high?cut.hi[axis]-p.owner[axis]:p.owner[axis]-cut.lo[axis];};
        const auto contained=[&](double d){return high?d>0:d>=0;};
        for(size_t i=0;i<n;++i){
            const auto a=remaining[i],b=remaining[(i+1)%n];
            const double da=distance(a),db=distance(b);
            if(contained(da))inside[ni++]=a;else outside[no++]=a;
            if(contained(da)!=contained(db)){
                const double t=da/(da-db);
                const CutPoint p{a.position+(b.position-a.position)*t,a.owner+(b.owner-a.owner)*t};
                inside[ni++]=p;outside[no++]=p;
            }
        }
        if(!keepInside)fan(outside,no);
        remaining=inside;n=ni;
        if(n<3)return;
    }
    if(keepInside)fan(remaining,n);
}
inline Vec transform(Vec local,Vec relative,double scale,double yaw,double pitch,double gait){
    if(gait!=0)local.z+=gait*(local.x>0?1:local.x<0?-1:0)*std::clamp((.68-local.y)/.68,0.,1.);
    const double cy=std::cos(yaw),sy=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
    Vec tilted{local.x,cp*local.y+sp*local.z,-sp*local.y+cp*local.z};
    return relative+Vec{cy*tilted.x+sy*tilted.z,tilted.y,-sy*tilted.x+cy*tilted.z}*scale;
}
struct Stats {std::uint64_t builds{},reuses{},blockBuilds{},blockReuses{},pipelineBuilds{};};
bool shadows(const Request&,const char* shader,std::vector<float>& result,std::string& error,Stats* stats=nullptr);
}

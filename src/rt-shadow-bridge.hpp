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
inline Vec sceneAnchor(Vec eye){return {std::floor(eye.x/8)*8,std::floor(eye.y/8)*8,std::floor(eye.z/8)*8};}
inline Vec transform(Vec local,Vec relative,double scale,double yaw,double pitch,double gait){
    if(gait!=0)local.z+=gait*(local.x>0?1:local.x<0?-1:0)*std::clamp((.68-local.y)/.68,0.,1.);
    const double cy=std::cos(yaw),sy=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
    Vec tilted{local.x,cp*local.y+sp*local.z,-sp*local.y+cp*local.z};
    return relative+Vec{cy*tilted.x+sy*tilted.z,tilted.y,-sy*tilted.x+cy*tilted.z}*scale;
}
struct Stats {std::uint64_t builds{},reuses{},blockBuilds{},blockReuses{};};
bool shadows(const Request&,const char* shader,std::vector<float>& result,std::string& error,Stats* stats=nullptr);
}

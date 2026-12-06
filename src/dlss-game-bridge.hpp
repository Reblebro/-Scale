#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <stdexcept>
#include <vector>
namespace dlssgame {
struct Size {int width{},height{};bool operator==(const Size&)const=default;};
inline bool valid(Size s){return s.width>0&&s.height>0&&s.width<=4096&&s.height<=4096;}
inline size_t pixels(Size s){return size_t(s.width)*s.height;}
template<class T> void flipRows(std::vector<T>& data,Size s,size_t channels){
    if(!valid(s)||!channels||channels>4||data.size()!=pixels(s)*channels)throw std::invalid_argument("invalid frame rows");
    const size_t stride=size_t(s.width)*channels;
    for(int y=0;y<s.height/2;++y)
        std::swap_ranges(data.begin()+y*stride,data.begin()+(y+1)*stride,data.begin()+(s.height-1-y)*stride);
}
inline float normalizedDepth(float value,double nearPlane,double farPlane,bool logarithmic){
    if(!std::isfinite(value)||value<0||value>1||!(nearPlane>0)||!(farPlane>nearPlane))return 1;
    if(!logarithmic)return value;
    const double z=nearPlane*std::exp(double(value)*std::log(farPlane/nearPlane));
    return float(std::clamp((1-nearPlane/z)/(1-nearPlane/farPlane),0.,1.));
}
// Color/depth are top-down, ray pixels bottom-up and unjittered. Apply
// shadow before NGX, so it participates in neural reconstruction only once.
inline size_t applyRayShadows(std::vector<float>& color,const std::vector<float>& depth,Size in,
    const std::vector<float>& ray,Size mask,std::array<float,2> jitter,double nearPlane,double farPlane,bool logarithmic,double body=1){
    if(!valid(in)||!valid(mask)||color.size()!=pixels(in)*4||depth.size()!=pixels(in)||ray.size()!=pixels(mask)*2||
        !std::isfinite(jitter[0])||!std::isfinite(jitter[1])||!(nearPlane>0)||!(farPlane>nearPlane))
        throw std::invalid_argument("invalid ray composition inputs");
    size_t changed=0;
    for(int y=0;y<in.height;++y)for(int x=0;x<in.width;++x){
        const size_t i=size_t(y)*in.width+x;
        const double d=depth[i];
        if(!std::isfinite(d)||d<0||d>=1)continue;
        const double z=logarithmic?nearPlane*std::exp(d*std::log(farPlane/nearPlane)):nearPlane/(1-d+d*nearPlane/farPlane);
        const double u=(x+.5-jitter[0])/in.width,v=1-(y+.5-jitter[1])/in.height;
        if(u<0||u>=1||v<0||v>=1)continue;
        const size_t j=2*(size_t(v*mask.height)*mask.width+size_t(u*mask.width));
        if(ray[j]<=0||ray[j+1]!=1||z>=farPlane*.999||std::abs(ray[j]-z)>=std::max(.015*std::min(1.,body),z*.012))continue;
        for(int c=0;c<3;++c)color[i*4+c]*=.7f;
        ++changed;
    }
    return changed;
}
bool prepare(Size output,bool hdr,Size& input,std::string& error);
bool evaluate(const std::vector<float>& rgba,const std::vector<float>& depth,
              const std::vector<float>& motion,std::array<float,2> jitter,bool reset,float deltaMs,
              std::vector<std::uint16_t>& output,std::string& error);
}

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
bool prepare(Size output,bool hdr,Size& input,std::string& error);
bool evaluate(const std::vector<float>& rgba,const std::vector<float>& depth,
              const std::vector<float>& motion,std::array<float,2> jitter,bool reset,float deltaMs,
              std::vector<std::uint16_t>& output,std::string& error);
}

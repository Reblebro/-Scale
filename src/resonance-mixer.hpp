#pragma once
#include "math.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace scale::voice {
constexpr unsigned Rate=16000,Samples=320;
using Pcm=std::array<int16_t,Samples>;
using Stereo=std::array<float,Samples*2>;
inline double radius(double height){return 38.*std::clamp(height/1.5,1./1024.,1.);}
inline double pitchRatio(double height){return 1.+.35*std::clamp(std::log2(1.5/std::max(height,1.5/1024.))/10.,0.,1.);}
inline double proximity(double distance,double height){
    const double r=radius(height);
    if(!std::isfinite(distance)||distance<0||distance>=r)return 0;
    const double x=distance/r;
    return (1.-x*x)/(1.+std::pow(x/.15,2.));
}
struct Acoustics {double gain{},pan{},pitch=1.;bool wet=false,cavity=false;};
inline Acoustics spatial(Vec source,Vec listener,double yaw,double height,bool wet,bool blocked,bool cavity,bool shift=true){
    const Vec d=source-listener;const double dist=length(d);
    const double horiz=std::hypot(d.x,d.z);
    const double pan=horiz>1e-8?std::clamp((d.x*std::cos(yaw)+d.z*std::sin(yaw))/horiz,-1.,1.):0.;
    const double gain=proximity(dist,height)*(blocked?.17:1.)*(wet?.6:1.);
    return {gain,pan,shift?pitchRatio(height):1.,wet,cavity};
}
// Two overlapping variable-delay taps keep the playback clock fixed while
// independently shifting pitch. No allocation or device I/O in DSP.
class Pitch {
    std::array<float,1024> delay_{};unsigned head_=0;double phase_=0.;
    float sample(double delay) const{
        const double p=double(head_)+double(delay_.size())-delay;
        const unsigned i=unsigned(std::floor(p))%delay_.size();const float f=float(p-std::floor(p));
        return std::lerp(delay_[i],delay_[(i+1)%delay_.size()],f);
    }
public:
    float process(float in,double ratio){
        delay_[head_]=in;
        if(std::abs(ratio-1.)<=.0001){head_=(head_+1)%delay_.size();return in;}
        constexpr double window=288.;
        phase_+=1.-std::clamp(ratio,.65,1.35);
        if(phase_<0)phase_+=window;
        if(phase_>=window)phase_-=window;
        double other=phase_+window/2.;if(other>=window)other-=window;
        const double w=.5-.5*std::cos(2.*Pi*phase_/window);
        const auto out=float(w*sample(phase_+8.)+(1.-w)*sample(other+8.));
        head_=(head_+1)%delay_.size();return out;
    }
};
class SpatialMixer {
    Pitch pitch_;float filter_=0;std::array<float,947> reverb_{};unsigned echo_=0;
public:
    void mix(const Pcm& in,Stereo& output,const Acoustics& a){
        const float alpha=float(1.-std::exp(-2.*Pi*450./Rate));
        const float left=float(a.gain*std::sqrt((1.-a.pan)*.5)),right=float(a.gain*std::sqrt((1.+a.pan)*.5));
        for(unsigned i=0;i<Samples;++i){
            float s=pitch_.process(float(in[i])/32768.f,a.pitch);
            filter_+=alpha*(s-filter_);
            if(a.wet)s=filter_;
            const float tail=reverb_[echo_];reverb_[echo_]=a.cavity?s+tail*.26f:0.f;
            echo_=(echo_+1)%reverb_.size();if(a.cavity)s+=tail*.24f;
            output[2*i]+=left*s;output[2*i+1]+=right*s;
        }
    }
};
}

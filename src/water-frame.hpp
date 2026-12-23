#pragma once
#include "render.hpp"
#include "shore-waterline.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace waterframe {
// CPU-normalized source phases. World coordinates and clock reductions are
// double on both renderers; only bounded active uniform values become float.
using Row=std::array<float,4>;
struct Field {
    Row low{},curl{},chop{},fineCaustic{},ripple{},control{},lunar{},weather{},mist{},sun{};
    // low.w: valid packet. curl.w: 0 no coast, 1 coast, 2 organic coast.
    // control: capillary frequency, blend, amount, relative sea plane.
};
static_assert(sizeof(Field)==160);
template<class T,class Fn> void rows(T& f,const Fn& fn){
    fn(f.low);fn(f.curl);fn(f.chop);fn(f.fineCaustic);fn(f.ripple);fn(f.control);
    fn(f.lunar);fn(f.weather);fn(f.mist);fn(f.sun);
}
inline bool valid(const Field& f){
    bool ok=true;
    rows(f,[&](const auto& row){for(float x:row)ok=ok&&std::isfinite(x);});
    if(!ok||f.low[3]!=1.f||(f.curl[3]!=0.f&&f.curl[3]!=1.f&&f.curl[3]!=2.f)||
       f.control[0]<1.f||f.control[0]>1048576.f||f.control[1]<0.f||f.control[1]>1.f||
       f.control[2]<0.f||f.control[2]>1.f||std::abs(f.control[3])>1.e8f||
       f.lunar[3]<0.f||f.lunar[3]>1.f||f.weather[0]<0.f||f.weather[0]>4.f||
       std::abs(f.weather[1])>1.e8f||f.weather[2]<=0.f||f.weather[2]>1.e8f||f.weather[3]<0.f||f.weather[3]>1.f||
       f.mist[2]<0.f||f.mist[2]>1.f||std::abs(f.mist[3])>1.0001f||
       f.sun[3]<0.f||f.sun[3]>1.f)return false;
    for(unsigned j=0;j<3;++j)
        if(std::abs(f.sun[j])>1.0001f||std::abs(f.lunar[j])>1.0001f)return false;
    const double norm=double(f.sun[0])*f.sun[0]+double(f.sun[1])*f.sun[1]+double(f.sun[2])*f.sun[2];
    if(std::abs(norm-1.)>.01)return false;
    for(const auto* r:{&f.low,&f.curl,&f.chop,&f.fineCaustic,&f.ripple,&f.mist})
        for(float x:*r)if(std::abs(x)>3.141593f)return false;
    return true;
}
inline Field capture(const View& v,int detail){
    detail=std::clamp(detail,0,3);
    if(!std::isfinite(v.effectTime)||!std::isfinite(v.weather.shift)||!std::isfinite(v.camera.x)||
       !std::isfinite(v.camera.y)||!std::isfinite(v.camera.z)||!std::isfinite(v.detailBody)||
       std::abs(v.camera.x)>1.e12||std::abs(v.camera.z)>1.e12||!std::isfinite(v.fog)||v.fog<=0.||v.fog>1.e8)
        throw std::invalid_argument("invalid water view");
    Field f;
    constexpr double tau=6.28318530717958647692;
    const double time=std::fmod(v.effectTime,1200.)*(tau/1200.);
    const auto wave=[&](double x,double z,int cycle){return std::remainder(v.camera.x*x+v.camera.z*z-time*cycle,tau);};
    f.low={float(wave(.67,.39,151)),float(wave(-1.37,1.75,397)),float(wave(5.7,2.8,953)),1.f};
    const bool organic=v.coastalOptics&&detail>=2;
    f.curl[3]=v.coastalOptics?(organic?2.f:1.f):0.f;
    if(organic){
        const double drift=(v.weather.active?v.weather.shift:0.)*(tau/fieldweather::Period);
        const auto phase=[&](double x,double z,int cycle){return float(std::remainder(wave(x,z,cycle)-drift*cycle,tau));};
        f.curl[0]=phase(.36,.19,71);f.curl[1]=phase(-.31,.57,-137);f.curl[2]=phase(.79,-.49,229);
        f.chop={phase(.9550,.3288,269),phase(-.9899,.9151,-383),phase(-.7464,-1.6372,487),phase(2.3169,-.6322,-641)};
        f.fineCaustic[0]=phase(-.6656,3.1356,857);f.fineCaustic[1]=phase(-3.0657,-2.9844,-1093);
    }
    if(v.coastalOptics&&v.submerged){
        f.fineCaustic[2]=float(wave(4.1,2.7,397));f.fineCaustic[3]=float(wave(-3.6,4.9,-953));
    }
    const double zoom=std::log(1./std::clamp(v.detailBody,1.e-12,1.))/std::log(4.);
    const double octave=std::floor(zoom),fraction=zoom-octave,rippleOctave=std::min(octave,10.);
    const double frequency=std::pow(4.,rippleOctave);
    const double amount=std::min(1.,zoom)*std::array<float,4>{0.f,.65f,1.f,1.f}[detail];
    f.control={float(frequency),float(octave>=10.?0.:fraction*fraction*(3.-2.*fraction)),float(amount),
        float(shore_waterline::SeaY-v.camera.y)};
    if(amount>0.){
        const auto cap=[&](double x,double z,double k,int cycles){
            x*=k;z*=k;
            return float(std::remainder(std::remainder(v.camera.x,tau/std::abs(x))*x+
                std::remainder(v.camera.z,tau/std::abs(z))*z-time*cycles,tau));
        };
        const auto cycles=[](double o){return int(std::min(4800.,1200*std::pow(2.,o)));};
        const int c0=cycles(rippleOctave),c1=cycles(rippleOctave+1);
        f.ripple={cap(6.1,3.7,frequency,c0),cap(-3.9,7.2,frequency,c0+c0/2),
            cap(6.1,3.7,frequency*4.,c1),cap(-3.9,7.2,frequency*4.,c1+c1/2)};
    }
    const Vec moon=v.dayCycle?v.sun*-1.:Vec{-.474,.449,-.757};
    const double night=v.dayCycle?std::clamp(1.-v.daylight,0.,1.):double(v.skyMode==2);
    f.lunar={float(moon.x),float(moon.y),float(moon.z),float(v.skyMode?night*std::clamp(moon.y*2.,0.,1.):0.)};
    const bool weather=v.weather.active&&!v.submerged&&detail>=3;
    f.weather={weather?float(fieldweather::mist(v.weather,v.daylight,v.sun)):0.f,
        float(v.camera.y-shore_waterline::SeaY),float(v.fog),weather?float(v.weather.overcast):0.f};
    if(weather){
        const double age=std::remainder(v.effectTime+v.weather.shift,fieldweather::Period);
        const double clock=age*(2*Pi/fieldweather::Period);
        f.mist={float(std::remainder(v.camera.x*.092+v.camera.z*.048-clock*9,2*Pi)),
            float(std::remainder(-v.camera.x*.041+v.camera.z*.083+clock*7,2*Pi)),v.daylight,float(v.sun.y)};
    }
    // Existing mist row is inactive below water. -1 distinguishes an actual
    // open sea column without expanding the historical replay ABI.
    if(v.submerged&&v.coastalOptics&&v.verifiedSeaColumn&&detail>=2)f.mist[3]=-1.f;
    const Vec sun=(v.dayCycle||v.forestLighting)?v.sun:unit({.42,.86,.27});
    f.sun={float(sun.x),float(sun.y),float(sun.z),v.twilight};
    return f;
}
}

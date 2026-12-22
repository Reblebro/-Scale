#pragma once

#include "campaign-current.hpp"

// Presentation only. No movement, collision response, save, or game RNG writes.
namespace campaign_sensory {
constexpr double Smallest=1./65536.;
inline double bodyScale(double scale){
    return std::isfinite(scale)?std::clamp(scale,Smallest,1.):1.;
}
inline double micro(double scale){return -std::log2(bodyScale(scale))/16.;}

struct Bubble {
    Vec position{};
    double radius{},age{},lifetime{},body{};
    std::uint32_t key{};
    bool live() const{return age<lifetime;}
};
struct Cues {
    static constexpr std::size_t Capacity=18;
    std::array<Bubble,Capacity> bubbles{};
    std::size_t next{};
    std::uint32_t serial{};
    double stride{};
    void clear(){bubbles={};next=0;stride=0.;}
    bool active() const{
        return std::any_of(bubbles.begin(),bubbles.end(),[](const Bubble& b){return b.live();});
    }
    template<class Wet,class Flow> double advance(double elapsed,bool submerged,Vec eye,Vec right,Vec forward,
        Vec displacement,double size,double effort,const Wet& wet,const Flow& flow){
        if(!submerged||!std::isfinite(elapsed)||!campaign_water::finite(eye)||
           !campaign_water::finite(right)||!campaign_water::finite(forward)||!campaign_water::finite(displacement)){
            clear();return 0.;
        }
        if(elapsed<=0.)return 0.;
        // A paused or stalled frame cannot spawn a burst or throw particles
        // across an obstruction. Existing particles expire after a long gap.
        if(elapsed>.15){clear();return 0.;}
        size=bodyScale(size);
        const double dt=std::min(elapsed,.05);
        for(auto& b:bubbles)if(b.live()){
            b.age+=dt;
            if(!b.live()||b.body>4.*size||4.*b.body<size){b.age=b.lifetime;continue;}
            const Vec current=campaign_water::bounded(flow(b.position));
            // Scale-relative drift prevents even the widest world current
            // from ejecting inch-sized and microscopic cues in one frame.
            const Vec d=(current*.48+Vec{.044*std::sin(b.age*7.+double(b.key&15u)),
                           .47+.15*double((b.key>>4)&7u)/7.,0.})*(b.body*dt);
            if(!wet(b.position)||!wet(b.position+d*.5)||!wet(b.position+d))b.age=b.lifetime;
            else b.position+=d;
        }
        if(!std::isfinite(effort)||effort<.08){stride=0.;return 0.;}
        const double travel=std::min(length(displacement)/size,3.8*dt);
        if(travel<.12*dt)return 0.; // no cues when pressing into a solid wall
        stride+=travel*std::clamp(effort,.1,1.);
        const double gap=std::lerp(.96,.65,micro(size));
        if(stride<gap)return 0.;
        stride-=gap;
        ++serial;
        const Vec out=right*(serial%2u?.37:-.37);
        for(unsigned i=0;i<3;++i){
            const auto key=mix(serial*0x9e3779b9u+i);
            const double variation=double(key&255u)/255.;
            const Vec p=eye+(forward*(.78+.20*i)+out*(1.+variation*.5)+Vec{0,-.31+.05*i,0})*size;
            if(!wet(p))continue;
            bubbles[next]={p,size*(.024+.020*variation),0.,
                std::lerp(1.42,.88,micro(size))+.2*variation,size,key};
            next=(next+1)%Capacity;
        }
        return std::clamp(.30+.14*(travel/dt),.3,.88);
    }
};

struct Audio {
    static constexpr int Rate=24000;
    double wet{},target{},tonePhase{},rush{},wash{},muffled{},alpha=.02;
    double strokeRemaining{},strokeStrength{},strokePhase{},strokeHz=110;
    double hullGain{},hullTarget{},hullPhase{};
    void hull(double speed){
        hullTarget=std::isfinite(speed)?std::clamp(speed,0.,1.):0.;
    }
    void set(bool submerged,double scale){
        target=submerged?1.:0.;
        alpha=1.-std::exp(-2.*Pi*std::lerp(170.,490.,micro(scale))/Rate);
    }
    void stroke(double strength,double scale){
        if(!std::isfinite(strength)||strength<=0.)return;
        strokeStrength=std::min(1.,strength);
        strokeRemaining=std::lerp(.21,.11,micro(scale));strokePhase=0;
        strokeHz=std::lerp(96.,225.,micro(scale));
    }
    double sample(double ambient,double white){
        if(target==0.&&wet<1e-5){wet=0.;strokeRemaining=0.;hullGain=0.;return ambient;}
        wet+=(target-wet)*.0011;
        muffled+=(ambient-muffled)*alpha;
        rush+=(white-rush)*alpha*.38;
        wash+=(white-wash)*alpha*.075;
        tonePhase+=.0019;
        if(tonePhase>2.*Pi)tonePhase-=2.*Pi;
        double transient=0.;
        if(strokeRemaining>0.){
            strokePhase+=2.*Pi*strokeHz/Rate;
            strokeRemaining-=1./Rate;
            const double tail=std::clamp(strokeRemaining*30.,0.,1.);
            const double attack=std::min(1.,strokePhase*.15);
            transient=strokeStrength*attack*tail*(.044*rush+.020*std::sin(strokePhase));
        }
        double hullBody=0.;
        if(hullTarget>0.||hullGain>1e-5){
            hullGain+=(hullTarget-hullGain)*.00048;
            hullPhase+=2.*Pi*(51.+34.*hullGain)/Rate;
            if(hullPhase>2.*Pi)hullPhase-=2.*Pi;
            hullBody=hullGain*(.031*std::sin(hullPhase)+.009*std::sin(2.*hullPhase)+.044*wash);
        }
        const double underwater=muffled*.37+.16*rush+.23*wash*(.8+.2*std::sin(tonePhase))+transient+hullBody;
        return std::lerp(ambient,underwater,wet);
    }
};
}

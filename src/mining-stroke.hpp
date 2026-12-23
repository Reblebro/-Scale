#pragma once
#include "pulse-vfx.hpp"
#include <optional>

namespace miningstroke {
// Presentation clock only. Exact material admission, inventory and collision
// mutation stay exclusively with the existing collect()/place() transaction.
struct Target {
    Cell cell{};
    int hitTier{},editTier{},id{},family{},level{};
    bool exact{};
    bool operator==(const Target&) const=default;
};
inline double duration(int id,bool iron){
    double seconds=.46;
    switch(pulsefx::classifySurface(id)){
        case pulsefx::SurfaceKind::Soil:seconds=.19;break;
        case pulsefx::SurfaceKind::Wood:seconds=.32;break;
        case pulsefx::SurfaceKind::Metal:seconds=.58;break;
        case pulsefx::SurfaceKind::Crystal:seconds=.53;break;
        default:break;
    }
    return seconds*(iron?.73:1.);
}
struct Stroke {
    std::optional<Target> target;
    Vec point{},normal{};
    double age{},seconds{},scale{};
    int emittedStage=-1;
    void cancel(){*this={};}
    bool start(Target next,Vec at,Vec n,double size,bool iron){
        if(target&&*target==next)return false;
        *this={};target=next;point=at;normal=unit(n);scale=size;
        seconds=duration(next.id,iron);return true;
    }
    int stage() const{
        if(!target||seconds<=0.)return -1;
        return std::clamp(int(age/seconds*3.),0,2);
    }
    bool advance(double dt,const std::optional<Target>& current){
        if(!target)return false;
        if(!current||*current!=*target||!std::isfinite(dt)||dt<0.){cancel();return false;}
        age=std::min(seconds,age+dt);
        return age+1.e-10>=seconds;
    }
};
inline void crackArt(Geometry& out,pulsefx::SurfaceKind surface,int stage){
    const int branches=2+2*std::clamp(stage,0,2);
    const double growth=.48+.22*stage;
    const Color cut=surface==pulsefx::SurfaceKind::Wood?Color{.035f,.018f,.011f}:Color{.023f,.026f,.029f};
    const Color rim=surface==pulsefx::SurfaceKind::Soil?Color{.25f,.18f,.10f}:Color{.37f,.34f,.29f};
    const auto strip=[&](Vec a,Vec b,double wide){
        const Vec tangent=unit(b-a),side{-tangent.y,tangent.x,0};
        out.quad(a-side*wide,b-side*wide,b+side*wide,a+side*wide,FractureTraceTexture,rim);
        const Vec off{0,0,.0015};
        out.quad(a-side*wide*.52+off,b-side*wide*.52+off,b+side*wide*.52+off,a+side*wide*.52+off,FractureTraceTexture,cut);
    };
    for(int i=0;i<branches;++i){
        const unsigned seed=mix(std::uint32_t(i*829+int(surface)*331));
        const double turn=double(i)*Pi/3.+double(seed&255u)*.0011;
        const Vec direction{std::cos(turn),std::sin(turn),0},across{-direction.y,direction.x,0};
        const double length=(.21+double((seed>>8)&255u)*.00064)*growth;
        Vec a{};
        for(int j=1;j<=4;++j){
            const double t=j/4.;
            const Vec b=direction*(length*t)+across*(std::sin(j*2.7+double(seed&31u))*.036*t);
            strip(a,b,.012*(1.-.72*t));a=b;
            if(j==2&&stage>0)strip(a,a+direction*(length*.27)+across*((i%2?-.09:.09)*growth),.005);
        }
    }
}
inline void dustArt(Geometry& out,pulsefx::SurfaceKind surface){
    const auto tint=pulsefx::tint(pulsefx::Impact::Terrain,surface);
    const std::array<Vec,4> quad{{{-.5,-.5,0},{.5,-.5,0},{.5,.5,0},{-.5,.5,0}}};
    for(int i:{0,1,2,0,2,3}){
        const auto p=quad[i];out.points.push_back({float(p.x),float(p.y),0,0,0,1,float(p.x+.5),float(p.y+.5),float(ToolDustTexture),tint.r,tint.g,tint.b});
    }
}
}

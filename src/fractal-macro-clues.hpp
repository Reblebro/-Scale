#pragma once

#include "fractal-dimensions.hpp"
#include "render.hpp"
#include "shore-story.hpp"
#include <limits>

namespace fractal::clues {
// Sparse, non-emissive mineral flecks, exposed cambium and worn inlay.
// Never an arrow, waypoint, light or trigger. Bounds are visual only.
inline constexpr std::size_t Limit=4;
inline constexpr double Reach=2.0;
inline constexpr unsigned Dashes=3;
inline constexpr double SurfaceLift=.008;

template<class Surface>
unsigned emit(Geometry& out,const Site& admitted,Vec origin,const Surface& surface){
    const auto& a=admitted.anchor;
    const unsigned hash=mix(a.key^0xc2f10a3du);
    constexpr double tau=6.28318530717958647692;
    const double angle=(hash&4095u)*(tau/4096.);
    const bool coast=a.kind==Kind::Coast,root=a.kind==Kind::Root;
    const double radius=coast?.65:root?.35:.54;
    const double width=coast?.016:root?.012:.015;
    const int material=coast?Quartz:root?Timber:Enamel;
    const Color tint=coast?Color{.59f,.64f,.61f}:root?Color{.58f,.47f,.29f}:Color{.49f,.57f,.56f};
    unsigned count=0;
    for(unsigned i=0;i<Dashes;++i){
        // Sparse around the host, rather than a cluster hidden from the
        // opposite approach. Jitter breaks an obvious symmetrical glyph.
        const double t=angle+double(i)*(tau/3.)+.24*(double((hash>>(21+3*i))&7u)/7.-.5);
        const double r=radius+.025*double((hash>>(12+3*i))&7u)/7.;
        const Vec radial{std::cos(t),0.,std::sin(t)},tangent{-radial.z,0.,radial.x};
        const double half=(coast?.075:root?.070:.068)*(1.-.16*std::abs(double(i)-1.));
        const Vec center=a.base+radial*r;
        std::array<Vec,4> p{
            center-tangent*half-radial*width*.6,center+tangent*half-radial*width,
            center+tangent*half*.72+radial*width*.76,center-tangent*half*.77+radial*width
        };
        bool supported=true;
        for(auto& v:p){
            v.y=surface(v.x,v.z);
            supported=supported&&std::isfinite(v.y);
            v.y+=SurfaceLift;
        }
        // No bridge across a sharp contour, even where the site itself is
        // valid. Match the normal-facing terrain winding.
        if(!supported||std::abs(p[0].y-p[2].y)>.052||std::abs(p[1].y-p[3].y)>.052)continue;
        out.quad(p[0]-origin,p[1]-origin,p[2]-origin,p[3]-origin,material,tint);
        ++count;
    }
    return count;
}
inline double environmentalSurface(const World& world,double x,double z){
    const double bad=std::numeric_limits<double>::quiet_NaN();
    const double y=shorestory::roofAt(world,{x,0,z});
    if(!std::isfinite(y)||world.waterAt({x,y+.008,z}))return bad;
    const auto cell=floorCell({x,y-.006,z});
    if(world.altered(cell)||world.editedChildren(cell))return bad;
    const auto hit=world.ray({x,y+.08,z},{0,-1,0},0,.10);
    if(!hit||hit->id==Timber||std::abs(hit->distance-.08)>.014)return bad;
    return y;
}
template<class Candidates,class Admit>
unsigned build(Geometry& out,const Candidates& candidates,const Admit& admit,
               const World& world,Vec origin,Vec center){
    std::size_t admitted=0;
    unsigned dashes=0;
    for(const auto& anchor:candidates){
        if(admitted>=Limit)break;
        if(length(anchor.base-center)>Reach)continue;
        const auto site=admit(anchor);
        if(!site)continue;
        ++admitted;
        dashes+=emit(out,*site,origin,[&](double x,double z){return environmentalSurface(world,x,z);});
    }
    return dashes;
}
}

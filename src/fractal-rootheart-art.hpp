#pragma once
#include "fractal-dimensions.hpp"
#include "render.hpp"

// Artwork only. Identify the authored paired altar riser caps by their exact
// shape; shorter planter stems and all authored collision boxes stay intact.
namespace fractal::rootheart {
inline constexpr float SapTag=.2275390625f, MossTag=.234375f;
inline constexpr float GlowRadius=.074f;
inline bool altarCap(const Site& site,const Part& p){
    if(site.anchor.kind!=Kind::Root||p.material!=Leaves||p.relic)return false;
    const Vec extent=p.box.hi-p.box.lo;
    return std::abs(extent.x-.062)<1e-8&&std::abs(extent.y-.018)<1e-8&&std::abs(extent.z-.057)<1e-8;
}
inline Vec light(const Part& p){
    const Vec center=(p.box.lo+p.box.hi)*.5;
    return {center.x,p.box.hi.y+.004,center.z+.004};
}
inline Color shade(Color c,double v){return {float(c.r*v),float(c.g*v),float(c.b*v)};}
inline void tuft(Geometry& out,Box box,Vec base,Vec radii,double height,double turn,
                 int material,Color tint,bool crystal,int sides){
    const auto point=[&](Vec p){
        for(int i=0;i<3;++i)p[i]=std::lerp(box.lo[i],box.hi[i],p[i]);
        return p;
    };
    const auto ring=[&](int i,double y,double radius,double drift){
        const double a=2.*Pi*double(i)/sides+turn;
        return point(base+Vec{std::cos(a)*radii.x*radius+drift,y,
                              std::sin(a)*radii.z*radius-drift*.64});
    };
    const auto first=out.points.size();
    const Vec tip=point(base+Vec{.039,height,-.025});
    for(int i=0;i<sides;++i){
        const Vec a=ring(i,0.,.70,0.),b=ring(i+1,0.,.70,0.);
        const Vec c=ring(i+1,height*.47,1.,.014),d=ring(i,height*.47,1.,.014);
        const Vec e=ring(i+1,height*.73,crystal?.65:.70,.025),f=ring(i,height*.73,crystal?.65:.70,.025);
        const double tone=.67+.34*double((i*5+1)%7)/6.;
        out.quad(a,d,c,b,material,shade(tint,tone));
        out.quad(d,f,e,c,material,shade(tint,tone*(crystal?1.18:1.05)));
        out.triangle(f,tip,e,material,shade(tint,tone*(crystal?1.33:1.08)));
    }
    for(auto i=first;i<out.points.size();++i)out.points[i].id+=crystal?SapTag:MossTag;
}
inline void build(Geometry& out,const Part& cap,bool rich){
    const auto& b=cap.box;
    // A shallow dark-brown fibrous bed obscures the pillar seam, crowned by
    // irregular woody nodules and clustered pale amber crystals. Nothing
    // extends beyond the exact source-cap envelope.
    tuft(out,b,{.48,0.,.51},{.46,0,.44},.55,.26,Timber,{.34f,.21f,.10f},false,8);
    constexpr Vec roots[]{{.21,0,.26},{.71,0,.19},{.73,0,.74},{.22,0,.75},{.45,0,.81},{.52,0,.27}};
    for(int i=0;i<(rich?6:4);++i)
        tuft(out,b,roots[i],{.18,0,.17},.34+.07*(i%3),.31+i*.83,Enamel,
             i%2?Color{.80f,.46f,.14f}:Color{.88f,.62f,.21f},false,rich?6:4);
    constexpr Vec crystals[]{{.50,.25,.48},{.30,.21,.57},{.67,.24,.52},{.43,.20,.27},{.53,.18,.73}};
    constexpr double tops[]{.75,.51,.57,.47,.42};
    for(int i=0;i<(rich?5:3);++i)
        tuft(out,b,crystals[i],{.113-.008*i,0,.112-.006*i},tops[i],i*.84,
             Quartz,i==0?Color{1.30f,.77f,.24f}:Color{1.12f,.53f,.12f},true,rich?6:5);
}
}

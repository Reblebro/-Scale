#pragma once
// !Scale pulse-rifle visual simulation. Hit classification is supplied by the
// existing gameplay ray only. These deterministic effects cannot edit matter,
// change damage, affect target priority, award ammunition or change saves.
#include "render.hpp"
#include "world.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pulsefx {
enum class Impact : std::uint8_t {None, Terrain, Creature, Witness};
enum class SurfaceKind : std::uint8_t {Stone, Soil, Wood, Metal, Crystal};
constexpr double Flight=.085; // legacy/default duration for isolated tests
constexpr double ImpactGlow=.085;
constexpr double ParticleLife=.34;
constexpr double MarkLife=.46;
constexpr double MarkEnd=Flight+MarkLife;
constexpr double GlowEnd=Flight+ImpactGlow;

inline double clamp01(double value){return std::clamp(value,0.0,1.0);}
inline double flightTime(double travelDistance,double playerScale){
    // Pulse exits at roughly 600 player heights per second, at any zoom tier.
    // Very close impacts still get a frame of observable feedback.
    return std::clamp(travelDistance/(600.0*std::max(playerScale,1e-8)),.012,.085);
}
inline double travel(double age,double flight=Flight){
    return clamp01(age/std::max(flight,.001));
}
inline double impactAge(double age,double flight=Flight){return std::max(0.0,age-flight);}
inline bool impactVisible(Impact impact,double age,double flight=Flight){
    return impact!=Impact::None && age>=flight && age<flight+MarkLife;
}
inline double glow(double age,double flight=Flight){
    if(age<flight || age>=flight+ImpactGlow)return 0;
    const double t=(age-flight)/ImpactGlow;
    return (1-t)*(1-t);
}
inline int trailSamples(int detail,int bloom){
    return detail>=3 && bloom>=2 ? 8 : detail>=2 ? 5 : 2;
}
inline int sparkPasses(int detail,int bloom){
    return detail>=3 && bloom>=2 ? 3 : detail>=2 ? 2 : 1;
}
inline int fragmentCount(int detail,int bloom){
    return detail>=3 && bloom>=2 ? 14 : detail>=2 ? 8 : 4;
}
inline Vec outwardNormal(Vec surface,Vec shot){
    const Vec n=unit(surface);
    return length(n)>0.5?n:unit(shot*-1.0);
}
// Renderer incline rotates local +Z toward -Y. Negate elevation to align
// flashes, projectiles and surface marks to the actual world-space direction.
inline double visualPitch(Vec axis){
    return -std::atan2(axis.y,std::hypot(axis.x,axis.z));
}
inline SurfaceKind classifySurface(int material){
    switch(material){
        case Grass:case Dirt:case Sand:case Clay:return SurfaceKind::Soil;
        case Timber:case Leaves:case Plank:case SlopedPlank:case RoofTile:
        case SlopedTile:return SurfaceKind::Wood;
        case Iron:case Copper:case Steel:case IronOre:case CopperOre:case Cable:case Socket:case Enamel:
        case Generator:case Magnet:case Crank:case Switch:return SurfaceKind::Metal;
        case Quartz:case PulseCrystal:return SurfaceKind::Crystal;
        default:return SurfaceKind::Stone;
    }
}
inline Color tint(Impact impact,SurfaceKind kind=SurfaceKind::Stone){
    if(impact==Impact::Creature)return {.69f,.22f,.20f};
    if(impact==Impact::Witness)return {.53f,.78f,1.4f};
    if(impact!=Impact::Terrain)return {.62f,.77f,.91f};
    switch(kind){
        case SurfaceKind::Soil:return {.73f,.59f,.40f};
        case SurfaceKind::Wood:return {.88f,.56f,.32f};
        case SurfaceKind::Metal:return {1.18f,.78f,.38f};
        case SurfaceKind::Crystal:return {.48f,.89f,1.22f};
        default:return {.82f,.79f,.71f};
    }
}
// Every shot has an immutable seed. Particles are evaluated analytically,
// with no RNG state, collision queries, allocations or per-frame GPU uploads.
struct Scatter { double spread, rebound, drag, gravity; };
inline Scatter scatter(Impact impact,SurfaceKind kind){
    if(impact==Impact::Creature)return {.65,.6,3,3.2};
    if(impact==Impact::Witness)return {1.35,1.6,5,.4};
    switch(kind){
        case SurfaceKind::Soil:return {1.3,.55,5,2.6};   // spreading dust
        case SurfaceKind::Wood:return {.7,1.12,1.7,3.0}; // coherent chips
        case SurfaceKind::Metal:return {.92,1.65,1,2.0}; // hot spray
        case SurfaceKind::Crystal:return {1.2,1.24,2,1.7};
        default:return {1,1,0,3.2};
    }
}
inline double confirmation(Impact impact,double age,double flight){
    if((impact!=Impact::Creature && impact!=Impact::Witness) || age<flight)return 0;
    const double left=1-clamp01((age-flight)/.145);
    return left*left;
}
inline double flash(double recoilRemaining){
    const double age=(1-clamp01(recoilRemaining))/4.;
    const double core=1-clamp01(age/.06);
    return core*core;
}
inline Vec fragmentOffset(Vec normal,std::uint32_t seed,int index,double age,double scale,
                          Impact impact=Impact::Terrain,SurfaceKind kind=SurfaceKind::Stone){
    const Vec n=outwardNormal(normal,{0,0,-1});
    const Vec reference=std::abs(n.y)<.9?Vec{0,1,0}:Vec{1,0,0};
    const Vec side=unit(cross(n,reference)),other=cross(n,side);
    const std::uint32_t hash=mix(seed*0x9e3779b9u+std::uint32_t(index)*0x85ebca6bu);
    const double angle=2*Pi*double(hash&65535u)/65535.0;
    const double spread=.42+.50*double((hash>>16)&255u)/255.0;
    const double rebound=.43+.60*double((hash>>24)&255u)/255.0;
    const auto type=scatter(impact,kind);
    const Vec velocity=n*(rebound*type.rebound)+(side*std::cos(angle)+other*std::sin(angle))*(spread*type.spread);
    const double travel=type.drag>0?-std::expm1(-type.drag*age)/type.drag:age;
    return (n*.027+velocity*travel+Vec{0,-type.gravity*age*age,0})*scale;
}
inline constexpr double WaterLife=.34,ToolLife=.30;
struct Bubble {bool visible{};double along{},lift{},radius{},glow{};};
inline Bubble cavitation(int index,int count,double front,double wetFrom,double age,
                         std::uint32_t seed,double scale){
    if(index<0||index>=count||count<=0||count>8||!std::isfinite(front)||!std::isfinite(wetFrom)||
       !std::isfinite(age)||!std::isfinite(scale)||front<wetFrom||wetFrom<0||wetFrom>1||age<0||age>=WaterLife||scale<=0)return {};
    const double along=std::lerp(wetFrom,std::clamp(front,wetFrom,1.),(index+.45)/count);
    const double variant=double(mix(seed^unsigned(index*97))&255u)/255.;
    const double fade=1.-age/WaterLife;
    return {true,along,scale*age*(.22+.38*variant),scale*(.12+.13*variant)*fade,.72*fade};
}
inline double armorFlash(double age){
    if(age<0||age>=.16)return 0.;
    const double t=1.-age/.16;return t*t;
}
inline int toolFragments(int quality){return quality>=3?7:quality>=2?4:2;}
inline int waterDrops(int quality){return quality>=3?6:quality>=2?3:0;}
template<class Wet> double waterEntry(Wet wet,double denseEnd=1.){
    if(wet(0.))return -1;
    // Read-only visual probe along the game-owned travel segment; excludes
    // underwater origins and never invents any blocking collision.
    denseEnd=clamp01(denseEnd);
    double previous=0.;
    const int samples=denseEnd<1.?24:12;
    for(int i=1;i<=samples;++i){
        double hi=i<=12?denseEnd*double(i)/12:
                        std::lerp(denseEnd,1.,double(i-12)/12);
        if(!wet(hi)){previous=hi;continue;}
        double lo=previous;
        for(int step=0;step<6;++step){
            const double mid=(lo+hi)*.5;
            if(wet(mid))hi=mid;else lo=mid;
        }
        return hi;
    }
    return -1;
}
inline Vec droplet(int i,double t,double scale){
    const double a=i*2.39996322973;
    const double lift=1.05+.14*double(i%3);
    return Vec{std::cos(a)*t*.85,std::max(0.,lift*t-4.5*t*t),std::sin(a)*t*.85}*scale;
}
inline void contactMark(Geometry& out,SurfaceKind kind){
    // Small chipped pigment lines on the actual impact plane, not a bullet-hole mesh.
    const bool wood=kind==SurfaceKind::Wood;
    const Color ink=wood?Color{.38f,.24f,.13f}:Color{.36f,.28f,.19f};
    for(int i=0;i<(wood?4:6);++i){
        const double a=wood?1.55+(i-1.5)*.17:2*Pi*i/6.;
        const Vec d{std::cos(a),std::sin(a),0}, across{-d.y,d.x,0};
        const Vec tip=d*(.075+.009*(i%3));
        const Vec start=d*.018+across*(wood?.009*(i-1.5):0.);
        out.triangle(start+across*.007,start-across*.005,tip,RifleGripTexture,ink);
    }
}
inline double fragmentSize(double age,double lifetime){
    const double t=clamp01(age/lifetime);
    return std::max(0.,1-t*t);
}
inline void ring(Geometry& out,double radius,double thickness,Color shade,int steps=20){
    for(int i=0;i<steps;i++){
        const double a=2*Pi*i/steps,b=2*Pi*(i+1)/steps;
        out.tube({radius*std::cos(a),radius*std::sin(a),0},
                 {radius*std::cos(b),radius*std::sin(b),0},thickness,Lamp,shade,5);
    }
}
inline void build(Geometry& wake,Geometry& core,Geometry& shock,
                  Geometry& sparks,Geometry& ember,Geometry& scorch,Geometry& muzzle){
    const Color ion{.37f,.82f,1.23f},white{1.30f,1.44f,1.58f},warm{1.6f,.94f,.48f};
    // One slim, localized pulse front: no giant luminous cigar or permanent
    // screen-wide streak. Bloom comes from the existing HDR postprocess.
    wake.tube({0,0,-.27},{0,0,.015},.008,Lamp,ion,6);
    core.tube({0,0,-.065},{0,0,.085},.018,Lamp,ion,8);
    core.stone({0,0,.045},.026,Lamp,white,3,8);
    // A small transient electrical corona is reserved for exotic impacts.
    ring(shock,.095,.007,ion,18);
    ring(ember,.042,.005,white,16);
    // The separate fragments below supply physically traveling sparks.
    sparks.tube({0,0,-.055},{0,0,.050},.005,Lamp,warm,5);
    // A near-surface mark on hard substrates; not a permanent terrain edit.
    for(int i=0;i<10;i++){
        const double a=2*Pi*i/10,b=2*Pi*(i+1)/10;
        const double r=i%3==0?.090:.065;
        scorch.triangle({0,0,0},{r*std::cos(a),r*std::sin(a),0},
                        {r*std::cos(b),r*std::sin(b),0},
                        RifleGripTexture,{.17f,.17f,.17f});
    }
    // Hot center followed by three asymmetric, forward-facing jets, not a
    // symmetrical starburst that looks identical from every viewpoint.
    muzzle.stone({},.055,Lamp,white,4,10);
    for(int i=0;i<3;i++){
        const double a=(i+.3)*2*Pi/3;
        const double radius=.055+double(i%2)*.015;
        muzzle.tube({radius*std::cos(a),radius*std::sin(a),0},
                    {(.09+i*.015)*std::cos(a),(.09+i*.015)*std::sin(a),
                     .17+i*.045},.012,Lamp,i==1?ion:warm,6);
    }
}
inline void buildFragments(Geometry& soil,Geometry& stone,Geometry& wood,
                           Geometry& metal,Geometry& crystal,Geometry& flesh){
    soil.stone({},.037,Dirt,{.67f,.55f,.42f},3,6);
    stone.stone({},.038,Stone,{.77f,.77f,.73f},3,6);
    wood.tube({0,0,-.075},{0,0,.075},.011,Timber,{.69f,.44f,.25f},5);
    metal.tube({0,0,-.050},{0,0,.065},.004,Lamp,{1.9f,1.08f,.52f},5);
    crystal.stone({},.032,Quartz,{.56f,.85f,1.10f},3,6);
    flesh.stone({},.030,FeedingBloodTexture,{.48f,.14f,.13f},3,6);
}
} // namespace pulsefx

#pragma once
// !Scale S9: hand-built lantern geometry shared by the menu, world trails,
// and placeable furniture. Fixed geometry; no extra renderer passes or shaders.
#include "world.hpp"
#include "render.hpp"
#include <array>
#include <cmath>
#include <algorithm>

namespace lanternart {
inline constexpr Color DarkMetal{.23f,.25f,.25f},Patina{.33f,.29f,.25f},
    Bronze{.49f,.37f,.27f},EdgeGold{.70f,.54f,.35f},
    Iron{.36f,.38f,.38f},SootGlass{.34f,.29f,.23f},GlassHighlight{.51f,.48f,.40f},
    Flame{1.24f,.60f,.23f},FlameCore{1.55f,1.04f,.52f},Wood{.31f,.24f,.20f};
inline constexpr double TrailCageSize=.31;
inline constexpr double WickLightHeight=-.075;
inline Vec ring(Vec c,double radius,double offset,int index,int sides=8){
    const double angle=2*Pi*double(index)/sides;
    return {c.x+radius*std::cos(angle),c.y+offset,c.z+radius*std::sin(angle)};
}
inline void loop(Geometry& frame,Vec center,double radius,bool crosswise,int segments=10){
    // Visible chain links instead of a single solid wire. The links alternate
    // along perpendicular vertical planes to read as an actual suspended chain.
    for(int i=0;i<segments;i++){
        const double a=2*Pi*i/segments,b=2*Pi*(i+1)/segments;
        const Vec p=center+Vec{crosswise?0.:radius*std::sin(a),radius*.7*std::cos(a),crosswise?radius*std::sin(a):0.};
        const Vec q=center+Vec{crosswise?0.:radius*std::sin(b),radius*.7*std::cos(b),crosswise?radius*std::sin(b):0.};
        frame.tube(p,q,.005,BrassTexture,Patina,5);
    }
}
// The world mesh is opaque. Short glazing lips and one etched reflection
// suggest smoke glass without painting a solid pane over the flame. The clear
// part is actual open geometry, so it works from every angle on Low too.
// When requested, the High/Ultra pass fills it with lightly tinted glass.
inline void glazing(Geometry& frame,Vec center,double radius,double size,int i,int j,Geometry* glass=nullptr){
    const Vec p=ring(center,radius*.96,0,i),q=ring(center,radius*.96,0,j);
    const auto point=[&](double u,double v){return p+(q-p)*u+Vec{0,v*size,0};};
    const auto strip=[&](double x,double y,double w,double h,Color color){
        frame.quad(point(x,y),point(x,y+h),point(x+w,y+h),point(x+w,y),BrassTexture,color);
    };
    strip(.02,-.37,.96,.095,SootGlass);
    strip(.02,.29,.96,.077,SootGlass);
    strip(.02,-.275,.09,.565,SootGlass);
    strip(.89,-.275,.09,.565,SootGlass);
    frame.quad(point(.68,.29),point(.78,.29),point(.93,.10),point(.86,.10),
               BrassTexture,GlassHighlight);
    if(glass)glass->quad(point(.105,-.278),point(.105,.295),point(.895,.295),
                         point(.895,-.278),LanternGlassTexture,{.45f,.37f,.27f});
}
inline void cage(Geometry& frame,Geometry& glow,Vec center,double size,Geometry* glass=nullptr){
    constexpr int sides=8;
    const double radius=size*.36,lower=-size*.47,upper=size*.43;
    for(int i=0;i<sides;i++){
        const int j=(i+1)%sides;
        glazing(frame,center,radius,size,i,j,glass);
        // Cast-iron uprights and collars, with small brass fasteners rather
        // than broad brass rails that read as bright stripes at night.
        frame.tube(ring(center,radius,lower*.97,i),ring(center,radius,upper*.95,i),
                   size*.026,Steel,Iron,5);
        frame.tube(ring(center,radius,lower,i),ring(center,radius,lower,j),
                   size*.042,Steel,DarkMetal,5);
        frame.tube(ring(center,radius,upper,i),ring(center,radius,upper,j),
                   size*.036,Steel,Iron,5);
        const Vec ridge=center+Vec{0,upper+size*.24,0};
        frame.triangle(ring(center,radius*1.18,upper+size*.035,j),
                       ring(center,radius*1.18,upper+size*.035,i),ridge,Steel,DarkMetal);
        frame.tube(ring(center,radius*1.18,upper+size*.035,i),
                   ring(center,radius*1.18,upper+size*.035,j),size*.018,Steel,Iron,5);
        const Vec drip=center+Vec{0,lower-size*.13,0};
        frame.triangle(ring(center,radius*1.10,lower-size*.025,i),
                       ring(center,radius*1.10,lower-size*.025,j),drip,Steel,DarkMetal);
        frame.stone(ring(center,radius,upper,i),size*.018,BrassTexture,Bronze,3,5);
    }
    const Vec burner=center+Vec{0,-size*.32,0};
    frame.tube(burner,burner+Vec{0,size*.105,0},size*.125,Steel,DarkMetal,8);
    frame.tube(burner+Vec{0,size*.105,0},burner+Vec{0,size*.18,0},
               size*.015,Steel,DarkMetal,5);
    // A pale, teardrop wick inside warm lobes, not a straight orange column.
    const Vec base=center+Vec{0,-size*.15,0};
    const Vec belly=center+Vec{0,-size*.053,0};
    const Vec tip=center+Vec{size*.051,size*.21,0};
    for(int i=0;i<6;i++){
        const int j=(i+1)%6;
        const Vec a=ring(belly,size*.083,0,i,6),b=ring(belly,size*.083,0,j,6);
        glow.triangle(a,b,base,FluxTexture,FlameCore);
        glow.triangle(b,a,tip,FluxTexture,Flame);
    }
    frame.stone(center+Vec{0,upper+size*.26,0},size*.046,Steel,Iron,4,8);
    frame.tube(center+Vec{0,upper+size*.26,0},center+Vec{0,upper+size*.33,0},
               size*.021,Steel,Iron,6);
}
inline Vec hangingCenter(Vec foot,double height,int orientation){
    return foot+Vec{(orientation<0?-1.:1.)*.46,height-.29,0};
}
inline Vec trailLightSource(Vec foot,double height,int orientation){
    return hangingCenter(foot,height,orientation)+Vec{0,WickLightHeight*TrailCageSize,0};
}
inline float trailLightStrength(double daylight,double time,Vec source){
    constexpr double tau=2*Pi;
    const double phase=std::remainder(source.x*.671+source.z*.371,tau);
    const double drift=.035*std::sin(time*2.3+phase)+.028*std::sin(time*5.4+phase*2);
    return float(std::lerp(2.65,.34,std::clamp(daylight,0.,1.))*(1+drift));
}
inline constexpr double HangingLength=.40;
inline double trailSway(double time,Vec pivot){
    const double phase=std::remainder(pivot.x*.46+pivot.z*.73,2*Pi);
    return .055*std::sin(time*1.75+phase)+.018*std::sin(time*2.72+phase*.43);
}

inline double weatherSway(double time,Vec pivot,const fieldweather::State& weather){
    if(!weather.active)return trailSway(time,pivot);
    // Precisely the same hinge transform for glass, cage, wick and emitter.
    // The common weather clock accelerates gently under a moving front.
    return trailSway(time+weather.shift,pivot)*std::clamp(weather.wind,.66,1.36);
}
inline Vec swayPoint(Vec local,double tilt){
    const auto c=std::cos(tilt),s=std::sin(tilt);
    return {local.x,c*local.y+s*local.z,-s*local.y+c*local.z};
}
inline Vec trailPivot(Vec foot,double height,int direction){
    return hangingCenter(foot,height,direction)+Vec{0,HangingLength,0};
}
inline void suspension(Geometry& frame,Geometry& glow,Vec lantern,Geometry* glass=nullptr){
    for(int i=0;i<3;i++){
        Vec middle=lantern+Vec{0,.356-i*.047,0};
        loop(frame,middle,.036,i%2!=0);
    }
    cage(frame,glow,lantern,TrailCageSize,glass);
}
inline void post(Geometry& frame,Geometry& glow,Vec foot,double height,int orientation=1,
                 Geometry* glass=nullptr,Geometry* hangingFrame=nullptr){
    const double side=orientation<0?-1.:1.;
    const Vec cap=foot+Vec{0,height,0};
    // Foundation, raised post grain, dark side channels and bronze plaques.
    frame.box(foot+Vec{-.17,-.04,-.17},foot+Vec{.17,.10,.17},Stone,{.30f,.30f,.30f});
    frame.box(foot+Vec{-.082,.08,-.082},cap+Vec{.082,0,.082},Timber,Wood);
    for(double dx:{-.065,.065}){
        frame.tube(foot+Vec{dx,.14,.083},foot+Vec{dx*.9,height-.16,.084},
                   .009,Timber,{.47f,.31f,.20f},5);
    }
    for(double y:{.13,height-.19}){
        frame.box(foot+Vec{-.098,y,-.096},foot+Vec{.098,y+.077,.096},
                  BrassTexture,Patina);
        for(double x:{-.080,.080})for(double z:{-.080,.080}){
            frame.stone(foot+Vec{x,y+.040,z},.012,BrassTexture,EdgeGold,3,5);
        }
    }
    // Continuous relief carving. More distinct than short chevron scratches.
    for(int k=0;k<4;k++){
        const double y=.32+k*.17;
        if(y>height-.24)break;
        frame.tube(foot+Vec{-.037,y,.085},foot+Vec{0,y+.065,.091},.008,
                   BrassTexture,Bronze,5);
        frame.tube(foot+Vec{0,y+.065,.091},foot+Vec{.037,y,.085},.008,
                   BrassTexture,Bronze,5);
    }
    // The hanging bracket is a curved timber spar and a load-bearing, bowed
    // bronze gusset, not a rigid 90-degree bar floating above the post.
    frame.stone(cap+Vec{0,.023,0},.102,BrassTexture,EdgeGold,4,8);
    const Vec brace0=cap+Vec{0,-.15,0};
    const Vec elbow=cap+Vec{side*.16,.115,0};
    const Vec tip=cap+Vec{side*.53,.10,0};
    frame.tube(cap,elbow,.052,Timber,Wood,8);
    frame.tube(elbow,tip,.044,Timber,Wood,8);
    const Vec brace1=cap+Vec{side*.13,-.055,0};
    const Vec brace2=cap+Vec{side*.39,.030,0};
    frame.tube(brace0,brace1,.021,BrassTexture,Patina,6);
    frame.tube(brace1,brace2,.018,BrassTexture,Bronze,6);
    frame.tube(brace2,tip,.013,BrassTexture,EdgeGold,6);
    frame.stone(brace1,.022,BrassTexture,EdgeGold,3,6);
    frame.stone(brace2,.018,BrassTexture,EdgeGold,3,6);
    // Actual small chain links below the bracket, terminating at the finial.
    const Vec lantern=hangingCenter(foot,height,orientation);
    suspension(hangingFrame?*hangingFrame:frame,glow,lantern,glass);
}
// Excavation-resistant trail footing. Extends below the original lantern
// base to the next existing stone so the post does not look suspended when
// the player digs a path out from under it. Mesh-built, never per-frame.
inline void groundedFooting(Geometry& frame,Vec foot,double stableY){
    if(stableY>=foot.y-.075)return;
    const double bottom=std::max(0.,std::min(stableY,foot.y));
    frame.box({foot.x-.105,bottom,foot.z-.105},
              {foot.x+.105,foot.y+.045,foot.z+.105},Timber,Wood);
    frame.box({foot.x-.21,bottom-.04,foot.z-.21},
              {foot.x+.21,bottom+.18,foot.z+.21},Stone,{.41f,.40f,.37f});
    if(foot.y-bottom>2.){
        for(double side:{-1.,1.})
            frame.tube({foot.x+side*.16,bottom+.16,foot.z},
                       {foot.x,bottom+std::min(1.3,foot.y-bottom),foot.z},
                       .045,Timber,Wood,7);
    }
}
inline void portable(Geometry& frame,Vec p){
    Geometry wick;
    const Vec center=p+Vec{.5,.31,.5};
    frame.box(p+Vec{.29,.015,.29},p+Vec{.71,.082,.71},Steel,DarkMetal);
    cage(frame,wick,center,.38);
    // Pivoting handle and raised leaf-shaped feet.
    for(int i=0;i<6;i++){
        const double a=Pi*i/5.;
        const Vec u=center+Vec{.16*std::cos(a),.30+.10*std::sin(a),0};
        const Vec v=center+Vec{.16*std::cos(a+Pi/5),.30+.10*std::sin(a+Pi/5),0};
        frame.tube(u,v,.009,BrassTexture,Bronze,5);
    }
    for(double x:{.33,.67})for(double z:{.33,.67})
        frame.stone(p+Vec{x,.045,z},.045,BrassTexture,Patina,3,5);
    frame.points.insert(frame.points.end(),wick.points.begin(),wick.points.end());
}
}

#pragma once
// !Scale S9: hand-built lantern geometry shared by the menu, world trails,
// and placeable furniture. Fixed geometry; no extra renderer passes or shaders.
#include "world.hpp"
#include "render.hpp"
#include <array>
#include <cmath>
#include <algorithm>

namespace lanternart {
inline constexpr Color DarkMetal{.26f,.21f,.17f},Patina{.33f,.28f,.22f},
    Bronze{.49f,.37f,.27f},EdgeGold{.70f,.54f,.35f},
    SootGlass{.31f,.19f,.11f},GlassHighlight{.58f,.35f,.16f},
    Flame{1.23f,.72f,.27f},Wood{.31f,.24f,.20f};
inline Vec ring(Vec c,double radius,double offset,int index,int sides=8){
    const double angle=2*Pi*double(index)/sides;
    return {c.x+radius*std::cos(angle),c.y+offset,c.z+radius*std::sin(angle)};
}
inline void octagon(Geometry& out,Vec center,double radius,double y0,double y1,int id,Color color){
    for(int i=0;i<8;i++){
        const int j=(i+1)%8;
        out.quad(ring(center,radius,y0,i),ring(center,radius,y0,j),
                 ring(center,radius,y1,j),ring(center,radius,y1,i),id,color);
    }
}
inline void loop(Geometry& frame,Vec center,double radius,int segments=10){
    // Visible chain links instead of a single solid wire. The links alternate
    // along the two horizontal planes to read as an actual suspended chain.
    for(int i=0;i<segments;i++){
        const double a=2*Pi*i/segments,b=2*Pi*(i+1)/segments;
        const Vec p=center+Vec{radius*std::sin(a),radius*.7*std::cos(a),0};
        const Vec q=center+Vec{radius*std::sin(b),radius*.7*std::cos(b),0};
        frame.tube(p,q,.005,BrassTexture,Patina,5);
    }
}
inline void cage(Geometry& frame,Geometry& glow,Vec center,double size){
    constexpr int sides=8;
    const double radius=size*.36,lower=-size*.47,upper=size*.43;
    // Soften the previous solid, neon-orange lamps: dark smoke-amber panes
    // enclosing a small separate incandescent wick. Frame geometry catches
    // nearby light while the glass is not a giant emissive surface.
    for(int i=0;i<sides;i++){
        const int j=(i+1)%sides;
        const double shade=(i%3==0)?.84:1.0;
        frame.quad(ring(center,radius*.95,lower*.84,i),ring(center,radius*.95,lower*.84,j),
                   ring(center,radius*.95,upper*.81,j),ring(center,radius*.95,upper*.81,i),
                   Lamp,{float(SootGlass.r*shade),float(SootGlass.g*shade),float(SootGlass.b*shade)});
        // Two faint seams catch the candle through the smoked glass.
        frame.tube(ring(center,radius*.964,lower*.15,i),
                   ring(center,radius*.964,lower*.15,j),size*.008,
                   BrassTexture,Patina,4);
        frame.tube(ring(center,radius*.96,upper*.17,i),
                   ring(center,radius*.96,upper*.17,j),size*.008,
                   BrassTexture,Patina,4);
        // An eight-point brass skeleton with raised glass retainers.
        frame.tube(ring(center,radius,lower*.97,i),ring(center,radius,upper*.95,i),
                   size*.030,BrassTexture,Bronze,6);
        frame.tube(ring(center,radius,lower,i),ring(center,radius,lower,j),
                   size*.043,BrassTexture,DarkMetal,6);
        frame.tube(ring(center,radius,upper,i),ring(center,radius,upper,j),
                   size*.039,BrassTexture,EdgeGold,6);
        // Stepped eaves. Roof panels are angled towards a small crown, giving
        // the lamp a recognizable silhouette at menu-preview scale.
        const Vec ridge=center+Vec{0,upper+size*.24,0};
        frame.triangle(ring(center,radius*1.17,upper+size*.035,i),
                       ring(center,radius*1.17,upper+size*.035,j),ridge,
                       BrassTexture,Patina);
        frame.tube(ring(center,radius*1.17,upper+size*.035,i),
                   ring(center,radius*1.17,upper+size*.035,j),size*.017,
                   BrassTexture,Bronze,5);
        const Vec drip=center+Vec{0,lower-size*.13,0};
        frame.triangle(ring(center,radius*1.10,lower-size*.025,j),
                       ring(center,radius*1.10,lower-size*.025,i),drip,
                       BrassTexture,DarkMetal);
        frame.stone(ring(center,radius,upper,i),size*.022,
                    BrassTexture,EdgeGold,3,5);
    }
    octagon(frame,center,radius*.97,lower*.84,lower*.72,BrassTexture,Patina);
    octagon(frame,center,radius*.97,upper*.71,upper*.81,BrassTexture,Bronze);
    // Little suspended soot tray and a glass-covered flame. The center is
    // brighter than the cage; the whole object is no longer a glowing cube.
    frame.tube(center+Vec{0,lower*.72,0},center+Vec{0,lower*.58,0},
               size*.12,BrassTexture,DarkMetal,8);
    glow.tube(center+Vec{0,-size*.14,0},center+Vec{0,size*.08,0},
              size*.061,FluxTexture,Flame,8);
    glow.stone(center+Vec{0,size*.045,0},size*.068,FluxTexture,
               {1.30f,.86f,.41f},5,8);
    frame.stone(center+Vec{0,upper+size*.26,0},size*.05,BrassTexture,EdgeGold,4,8);
    frame.tube(center+Vec{0,upper+size*.26,0},center+Vec{0,upper+size*.33,0},
               size*.021,BrassTexture,EdgeGold,6);
}
inline Vec hangingCenter(Vec foot,double height,int orientation){
    return foot+Vec{(orientation<0?-1.:1.)*.46,height-.29,0};
}
inline void post(Geometry& frame,Geometry& glow,Vec foot,double height,int orientation=1){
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
    for(int i=0;i<3;i++){
        Vec middle=foot+Vec{side*.46,height+.025-i*.073,0};
        loop(frame,middle,.036,10);
    }
    cage(frame,glow,lantern,.31);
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

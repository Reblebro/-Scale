#pragma once
#include "render.hpp"
#include "world.hpp"

// Authored in millimetres and uploaded once. The three final meshes fit
// inside the existing fauna hulls; no extra draw passes or simulated limbs.
namespace fractal_fauna_art {
inline Vec mm(Vec p){return p*.001;}
inline void segment(Geometry& g,Vec center,Vec radius,int material,Color color,int rings=4,int slices=8){
    const auto first=g.points.size();
    g.stone({},1.,material,color,rings,slices);
    for(auto i=first;i<g.points.size();++i){
        auto& p=g.points[i];
        const Vec v=mm(center+Vec{radius.x*p.x,radius.y*p.y,radius.z*p.z});
        const Vec n=unit({p.nx/radius.x,p.ny/radius.y,p.nz/radius.z});
        p.x=v.x;p.y=v.y;p.z=v.z;p.nx=n.x;p.ny=n.y;p.nz=n.z;
    }
}
inline void joint(Geometry& g,Vec a,Vec b,Vec c,double r,int mat,Color tint){
    g.tube(mm(a),mm(b),r*.001,mat,tint,4);
    g.tube(mm(b),mm(c),r*.00069,mat,tint,4);
}
inline void springtail(Geometry& g){
    const Color orchid{.59f,.36f,.65f},plum{.32f,.19f,.41f},
                pearlescent{.88f,.67f,.87f},chitin{.58f,.47f,.53f};
    segment(g,{0,2.38,-1.29},{1.23,1.16,1.40},Enamel,orchid);
    segment(g,{0,2.35,.20},{.99,.91,.80},Enamel,plum);
    segment(g,{0,2.52,1.46},{.82,.75,.76},Enamel,pearlescent);
    for(double side:{-1.,1.}){
        for(int i=0;i<3;++i){
            const double z=-.66+i*.63;
            joint(g,{side*.60,2.22,z},{side*(1.69+i*.23),1.27,z-.25+i*.22},
                    {side*(2.26+i*.14),.17,z-.49+i*.37},.19,Enamel,chitin);
        }
        joint(g,{side*.38,2.96,1.86},{side*.96,3.87,2.19},{side*1.50,4.75,2.46},.135,BrassTexture,pearlescent);
        segment(g,{side*.60,2.68,1.96},{.17,.19,.15},Lamp,{.83f,.44f,1.05f},3,5);
        joint(g,{side*.34,1.57,-1.74},{side*.72,.95,-2.23},{side*.82,.60,-2.77},.13,Enamel,chitin);
    }
}
inline void tideMite(Geometry& g){
    const Color ember{.83f,.44f,.25f},shell{.50f,.19f,.16f},
                dark{.24f,.17f,.22f},bright{.99f,.71f,.43f};
    segment(g,{0,1.75,-.90},{1.40,1.24,1.57},Enamel,shell);
    segment(g,{0,2.17,-.90},{1.19,.85,1.36},Copper,ember);
    segment(g,{0,1.55,.38},{.95,.82,.80},Enamel,dark);
    segment(g,{0,1.46,1.34},{.68,.61,.65},Enamel,ember);
    for(double side:{-1.,1.}){
        for(int i=0;i<4;++i){
            const double z=-1.19+i*.60;
            joint(g,{side*.84,1.51,z},{side*(1.73+.17*(i%2)),1.25,z-.38+i*.17},
                    {side*(2.30+.15*(i%2)),.15,z-.66+i*.29},.16,Enamel,dark);
        }
        joint(g,{side*.28,1.56,1.80},{side*.53,1.92,2.26},{side*.83,1.75,2.61},.115,Copper,bright);
        segment(g,{side*.49,1.67,1.72},{.15,.14,.14},Lamp,{1.28f,.70f,.29f},3,5);
        segment(g,{side*.55,2.86,-1.08},{.16,.10,.24},Enamel,bright,3,5);
    }
}
inline void mote(Geometry& g){
    const Color cyan{.51f,1.16f,1.43f},mint{.86f,1.40f,1.38f},veil{.46f,.86f,1.02f};
    segment(g,{0,1.63,-.57},{.55,.55,.72},Lamp,cyan);
    segment(g,{0,1.69,.32},{.46,.43,.49},Enamel,{.25f,.51f,.57f});
    segment(g,{0,1.83,.86},{.37,.40,.35},Lamp,mint);
    for(double side:{-1.,1.}){
        const Vec root{side*.34,1.58,.18}, ridge{side*1.38,1.91,-.23},
                  tip{side*2.14,1.73,-.81},tail{side*.80,1.26,-1.32};
        const auto plane=[&](Vec a,Vec b,Vec c,Color shade){
            g.triangle(mm(a),mm(b),mm(c),Enamel,shade);
            g.triangle(mm(c),mm(b),mm(a),Enamel,shade);
        };
        plane(root,ridge,tip,mint);
        plane(root,tip,tail,veil);
        joint(g,root,ridge,tip,.055,BrassTexture,mint);
        joint(g,{side*.17,1.99,1.01},{side*.46,2.38,1.23},{side*.68,2.57,1.22},.07,Enamel,veil);
        segment(g,{side*.46,2.38,1.23},{.09,.10,.10},Lamp,cyan,3,5);
    }
}
}

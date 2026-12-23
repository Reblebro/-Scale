#pragma once
#include "render.hpp"
#include "world.hpp"

// Authored in millimetres and uploaded once. The three final meshes fit
// inside existing fauna hulls; eight cached articulation poses, one draw each.
namespace fractal_fauna_art {
inline Vec mm(Vec p){return p*.001;}
inline void segment(Geometry& g,Vec center,Vec radius,int material,Color color,int rings=5,int slices=10){
    const auto first=g.points.size();
    g.stone({},1.,material,color,rings,slices);
    for(auto i=first;i<g.points.size();++i){
        auto& p=g.points[i];
        const Vec v=mm(center+Vec{radius.x*p.x,radius.y*p.y,radius.z*p.z});
        // Analytic smooth ellipsoid normal, rather than the source triangle
        // normal: specular moves continuously across neighboring shell facets.
        const Vec n=unit({p.x/radius.x,p.y/radius.y,p.z/radius.z});
        p.x=v.x;p.y=v.y;p.z=v.z;p.nx=n.x;p.ny=n.y;p.nz=n.z;
    }
}
inline void smoothLimb(Geometry& g,Vec a,Vec b,double r,int mat,Color tint){
    a=mm(a);b=mm(b);const auto first=g.points.size();
    g.tube(a,b,r*.001,mat,tint,5);
    const Vec axis=unit(b-a);
    for(std::size_t i=first;i<g.points.size();++i){
        // Geometry::tube emits two side triangles then two end caps per
        // segment. Keep the cap normal; smooth the curved chitin side.
        if((i-first)%12>=6)continue;
        auto& p=g.points[i];const Vec d=Vec{p.x,p.y,p.z}-a;
        const Vec n=unit(d-axis*dot(d,axis));p.nx=n.x;p.ny=n.y;p.nz=n.z;
    }
}
inline void joint(Geometry& g,Vec a,Vec b,Vec c,double r,int mat,Color tint){
    smoothLimb(g,a,b,r,mat,tint);
    smoothLimb(g,b,c,r*.69,mat,tint);
}
inline constexpr std::size_t GaitFrames=8;
inline std::pair<Vec,Vec> legStep(Vec knee,Vec tip,double phase,int index,int sideCount){
    const double angle=phase+Pi*((index+sideCount)&1);
    const double lift=std::max(0.,std::sin(angle));
    const double forward=.20*std::cos(angle);
    knee.y+=.12*lift;knee.z+=forward*.32;
    tip.y+=.32*lift;tip.z+=forward;
    return {knee,tip};
}
inline void springtail(Geometry& g,double phase=0.){
    const Color orchid{.59f,.36f,.65f},plum{.32f,.19f,.41f},
                pearlescent{.88f,.67f,.87f},chitin{.58f,.47f,.53f};
    segment(g,{0,2.38,-1.29},{1.23,1.16,1.40},FractalChitinTexture,orchid,5,10);
    for(int i=0;i<3;++i){
        const double z=-2.2+i*.57;
        segment(g,{0,2.48,z},{1.08-.15*std::abs(i-1),1.03,.36},FractalChitinTexture,i%2?orchid:plum,4,8);
    }
    segment(g,{0,2.35,.20},{.99,.91,.80},FractalChitinTexture,plum);
    segment(g,{0,2.52,1.46},{.82,.75,.76},FractalChitinTexture,pearlescent);
    for(double side:{-1.,1.}){
        for(int i=0;i<3;++i){
            const double z=-.66+i*.63;
            const auto [knee,tip]=legStep({side*(1.69+i*.23),1.27,z-.25+i*.22},
                    {side*(2.26+i*.14),.17,z-.49+i*.37},phase,i,side>0);
            joint(g,{side*.60,2.22,z},knee,tip,.19,FractalChitinTexture,chitin);
            segment(g,knee,{.19,.17,.20},FractalChitinTexture,plum,3,6);
        }
        joint(g,{side*.38,2.96,1.86},{side*.96,3.87,2.19},{side*1.50,4.75,2.46},.135,BrassTexture,pearlescent);
        segment(g,{side*.60,2.68,1.96},{.17,.19,.15},Lamp,{.83f,.44f,1.05f},3,5);
        joint(g,{side*.34,1.57,-1.74},{side*.72,.95,-2.23},{side*.82,.60,-2.77},.13,FractalChitinTexture,chitin);
    }
}
inline void tideMite(Geometry& g,double phase=0.){
    const Color ember{.83f,.44f,.25f},shell{.50f,.19f,.16f},
                dark{.24f,.17f,.22f},bright{.99f,.71f,.43f};
    segment(g,{0,1.75,-.90},{1.40,1.24,1.57},FractalChitinTexture,shell,5,10);
    segment(g,{0,2.17,-.90},{1.19,.85,1.36},Copper,ember);
    segment(g,{0,1.55,.38},{.95,.82,.80},FractalChitinTexture,dark);
    segment(g,{0,1.46,1.34},{.68,.61,.65},FractalChitinTexture,ember);
    for(double side:{-1.,1.}){
        for(int i=0;i<4;++i){
            const double z=-1.19+i*.60;
            const auto [knee,tip]=legStep({side*(1.73+.17*(i%2)),1.25,z-.38+i*.17},
                    {side*(2.30+.15*(i%2)),.15,z-.66+i*.29},phase,i,side>0);
            joint(g,{side*.84,1.51,z},knee,tip,.16,FractalChitinTexture,dark);
            segment(g,knee,{.15,.13,.16},FractalChitinTexture,shell,3,6);
        }
        joint(g,{side*.28,1.56,1.80},{side*.53,1.92,2.26},{side*.83,1.75,2.61},.115,Copper,bright);
        segment(g,{side*.49,1.67,1.72},{.15,.14,.14},Lamp,{1.28f,.70f,.29f},3,5);
        for(int i=0;i<3;++i)segment(g,{side*(.38+.10*i),2.80-.075*i,-1.62+.50*i},{.16,.10,.24},FractalChitinTexture,bright,3,5);
    }
}
inline void mote(Geometry& g,double phase=0.){
    const Color cyan{.51f,1.16f,1.43f},mint{.86f,1.40f,1.38f},veil{.46f,.86f,1.02f};
    segment(g,{0,1.63,-.57},{.55,.55,.72},Lamp,cyan);
    segment(g,{0,1.69,.32},{.46,.43,.49},FractalChitinTexture,{.25f,.51f,.57f});
    segment(g,{0,1.83,.86},{.37,.40,.35},Lamp,mint);
    for(double side:{-1.,1.}){
        const double flap=.22*std::sin(phase);
        const Vec root{side*.34,1.58,.18}, ridge{side*1.38,1.91+flap*.50,-.23},
                  tip{side*2.14,1.73+flap,-.81},tail{side*.80,1.26+flap*.28,-1.32};
        const auto plane=[&](Vec a,Vec b,Vec c,Color shade){
            g.triangle(mm(a),mm(b),mm(c),FractalChitinTexture,shade);
            g.triangle(mm(c),mm(b),mm(a),FractalChitinTexture,shade);
        };
        plane(root,ridge,tip,mint);
        plane(root,tip,tail,veil);
        joint(g,root,ridge,tip,.055,BrassTexture,mint);
        const Vec mid=(root+tip)*.5+Vec{0,.065,0};
        smoothLimb(g,root,mid,.035,FractalChitinTexture,mint);
        smoothLimb(g,mid,tail,.028,FractalChitinTexture,veil);
        smoothLimb(g,mid,tip,.021,FractalChitinTexture,mint);
        joint(g,{side*.17,1.99,1.01},{side*.46,2.38,1.23},{side*.68,2.57,1.22},.07,FractalChitinTexture,veil);
        segment(g,{side*.46,2.38,1.23},{.09,.10,.10},Lamp,cyan,3,5);
    }
}
}

#pragma once
#include "render.hpp"
#include "world.hpp"
#include "fractal-fauna.hpp"

// All coordinates below are authored millimetres. These detailed shells and
// articulated cuticle parts are cached in eight fixed-topology poses, bounded
// by the existing simulation hull; the mesh never owns movement/collision.
namespace fractal_fauna_art {
inline Vec mm(Vec p){return p*.001;}
inline Color shade(Color c,double amount){return {float(c.r*amount),float(c.g*amount),float(c.b*amount)};}
inline void segment(Geometry& g,Vec center,Vec radius,int material,Color color,int rings=5,int slices=10,bool facets=false){
    const auto first=g.points.size();
    g.stone({},1.,material,color,rings,slices);
    for(auto i=first;i<g.points.size();++i){
        auto& p=g.points[i];
        const Vec local{p.x,p.y,p.z},v=mm(center+Vec{radius.x*p.x,radius.y*p.y,radius.z*p.z});
        const Vec n=facets?unit({p.nx/radius.x,p.ny/radius.y,p.nz/radius.z}):
            unit({p.x/radius.x,p.y/radius.y,p.z/radius.z});
        // Anatomical mottling and stable mm-local UV, not world coordinates.
        const double mottling=.85+.18*std::sin(local.x*9.+center.z*2.3)*std::cos(local.z*11.+local.y*7.);
        const Color pigment=shade(color,mottling);
        p.x=v.x;p.y=v.y;p.z=v.z;p.nx=n.x;p.ny=n.y;p.nz=n.z;
        p.u=float((center.x+radius.x*local.x)*.86+(center.z+radius.z*local.z)*.29);
        p.v=float((center.y+radius.y*local.y)*.86-(center.z+radius.z*local.z)*.37);
        p.r=pigment.r;p.g=pigment.g;p.b=pigment.b;
    }
}
inline void taper(Geometry& g,Vec a,Vec b,double r0,double r1,int mat,Color tint,int sides=6){
    const Vec axis=unit(b-a);
    const Vec x=unit(cross(axis,std::abs(axis.y)<.85?Vec{0,1,0}:Vec{1,0,0})),z=cross(axis,x);
    const auto point=[&](int i,bool end){
        const double angle=2.*Pi*i/sides;
        const Vec radial=x*std::cos(angle)+z*std::sin(angle);
        const Vec p=mm((end?b:a)+radial*(end?r1:r0));
        const Vec n=unit(radial+axis*((r0-r1)/length(b-a)));
        const Color c=shade(tint,.83+.17*std::cos(angle+.4));
        return Vertex{float(p.x),float(p.y),float(p.z),float(n.x),float(n.y),float(n.z),
            float(i)/sides,end?1.f:0.f,float(mat),c.r,c.g,c.b};
    };
    for(int i=0;i<sides;++i){
        auto a0=point(i,false),a1=point(i+1,false),b1=point(i+1,true),b0=point(i,true);
        const Vec normal{a0.nx,a0.ny,a0.nz};
        if(dot(cross(Vec{a1.x-a0.x,a1.y-a0.y,a1.z-a0.z},Vec{b1.x-a0.x,b1.y-a0.y,b1.z-a0.z}),normal)<0)
            g.points.insert(g.points.end(),{a0,b1,a1,a0,b0,b1});
        else g.points.insert(g.points.end(),{a0,a1,b1,a0,b1,b0});
    }
}
inline void hair(Geometry& g,Vec a,Vec tip,double thickness,Color c){
    taper(g,a,tip,thickness,.003,FractalChitinTexture,c,3);
}
inline void joint(Geometry& g,Vec a,Vec b,Vec c,double r,int mat,Color tint){
    const Vec ankle=c+(b-c)*.23;
    taper(g,a,b,r,r*.68,mat,tint);
    taper(g,b,ankle,r*.68,r*.36,mat,shade(tint,.80));
    taper(g,ankle,c,r*.37,r*.12,mat,shade(tint,.72),5);
    segment(g,b,{r*.77,r*.70,r*.77},mat,shade(tint,.66),3,6);
    segment(g,ankle,{r*.39,r*.34,r*.39},mat,shade(tint,.70),3,5);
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
inline std::pair<Vec,Vec> springLeg(double side,int i,double phase){
    const double z=-.66+i*.63;
    return legStep({side*(1.69+i*.23),1.27,z-.25+i*.22},
                   {side*(2.26+i*.14),.045,z-.49+i*.37},phase,i,side>0);
}
inline std::pair<Vec,Vec> miteLeg(double side,int i,double phase){
    const double z=-1.19+i*.60;
    return legStep({side*(1.73+.17*(i%2)),1.25,z-.38+i*.17},
                   {side*(2.30+.15*(i%2)),.045,z-.66+i*.29},phase,i,side>0);
}
inline void springtail(Geometry& g,double phase=0.){
    const Color bronze{.48f,.35f,.21f},slate{.23f,.29f,.34f},seam{.115f,.105f,.094f},
                amber{.64f,.46f,.24f},cuticle{.34f,.28f,.24f};
    // Overlapping abdominal tergites step down towards the furcula.
    segment(g,{0,2.30,-1.30},{1.10,1.03,1.35},FractalChitinTexture,seam);
    for(int i=0;i<4;++i){
        const double t=double(i)/3,z=-2.19+i*.56;
        const double width=.77+.35*std::sin(t*Pi*.95);
        segment(g,{0,2.48,z},{width,.81+.19*std::sin(Pi*t),.49},
            FractalChitinTexture,i%2?bronze:shade(slate,1.17),7,16);
        for(double side:{-1.,1.})for(int j=0;j<2;++j){
            const Vec a{side*(width*.72),2.92-.13*j,z-.10*j};
            hair(g,a,a+Vec{side*.26,.29,-.12-.07*j},.018,amber);
        }
    }
    segment(g,{0,2.28,.24},{.91,.78,.72},FractalChitinTexture,slate,7,16);
    segment(g,{0,2.51,1.43},{.79,.69,.73},FractalChitinTexture,bronze,8,16);
    for(double side:{-1.,1.}){
        for(int i=0;i<3;++i){
            const double z=-.66+i*.63;
            const auto [knee,tip]=springLeg(side,i,phase);
            const Vec root{side*.58,2.22,z};
            joint(g,root,knee,tip,.17,FractalChitinTexture,cuticle);
            for(int j=0;j<3;++j){
                const Vec a=knee+(tip-knee)*(.20+.18*j);
                hair(g,a,a+Vec{side*.14,.06,-.14},.014,amber);
            }
            taper(g,tip+Vec{0,.025,0},tip+Vec{side*.12,0,.10},.042,.009,FractalChitinTexture,seam,4);
        }
        const Vec a{side*.37,2.95,1.84},b{side*.73,3.48,2.05},c{side*1.09,4.10,2.29},d{side*1.50,4.75,2.46};
        taper(g,a,b,.115,.083,FractalChitinTexture,bronze);taper(g,b,c,.083,.053,FractalChitinTexture,slate);
        taper(g,c,d,.053,.016,FractalChitinTexture,amber);
        segment(g,{side*.59,2.70,1.93},{.22,.23,.185},FractalChitinTexture,{.071f,.085f,.086f},4,8,true);
        segment(g,{side*.64,2.768,2.066},{.055,.045,.044},Lamp,{.27f,.19f,.10f},3,5);
        taper(g,{side*.20,2.14,1.94},{side*.15,1.89,2.20},.10,.033,FractalChitinTexture,slate);
        joint(g,{side*.32,1.50,-1.72},{side*.65,.85,-2.22},{side*.82,.60,-2.77},.115,FractalChitinTexture,cuticle);
    }
}
inline void tideMite(Geometry& g,double phase=0.){
    const Color rust{.57f,.27f,.12f},umber{.34f,.17f,.089f},dark{.19f,.125f,.11f},ochre{.67f,.43f,.21f};
    segment(g,{0,1.66,-.82},{1.40,1.19,1.46},FractalChitinTexture,dark,7,16);
    // Broad, mottled armoured shell plates separated by dark cuticle seams.
    for(int i=0;i<4;++i){
        const double t=double(i)/3,z=-1.77+i*.62;
        const double width=.86+.43*std::sin(Pi*t*.95);
        segment(g,{0,2.03,z},{width,.83+.17*std::sin(Pi*t),.52},FractalChitinTexture,i%2?umber:rust,7,16);
        for(double side:{-1.,1.}){
            segment(g,{side*width*.72,2.18,z},{.28,.32,.37},FractalChitinTexture,shade(rust,.82+.12*i),3,7);
            hair(g,{side*width*.68,2.45,z},{side*(width*.83+.14),2.78,z-.12},.022,ochre);
        }
    }
    segment(g,{0,1.52,.42},{.93,.76,.75},FractalChitinTexture,umber);
    segment(g,{0,1.47,1.34},{.68,.59,.65},FractalChitinTexture,rust,7,16);
    for(double side:{-1.,1.}){
        for(int i=0;i<4;++i){
            const double z=-1.19+i*.60;
            const auto [knee,tip]=miteLeg(side,i,phase);
            joint(g,{side*.84,1.51,z},knee,tip,.145,FractalChitinTexture,dark);
            for(int j=0;j<2;++j){
                const Vec a=knee+(tip-knee)*(.21+.25*j);
                hair(g,a,a+Vec{side*.13,.10,-.12},.016,ochre);
            }
            taper(g,tip+Vec{0,.02,0},tip+Vec{side*.11,0,.10},.037,.007,FractalChitinTexture,umber,4);
        }
        const Vec root{side*.28,1.50,1.77},elbow{side*.53,1.83,2.23},pincer{side*.75,1.69,2.46};
        taper(g,root,elbow,.12,.085,FractalChitinTexture,ochre);
        taper(g,elbow,pincer,.085,.058,FractalChitinTexture,umber);
        taper(g,pincer,{side*.89,1.62,2.67},.070,.008,FractalChitinTexture,dark);
        taper(g,pincer,{side*.64,1.58,2.64},.055,.009,FractalChitinTexture,rust);
        segment(g,{side*.46,1.70,1.76},{.18,.17,.15},FractalChitinTexture,{.088f,.057f,.041f},4,8,true);
        segment(g,{side*.50,1.745,1.882},{.048,.045,.042},Lamp,{.23f,.115f,.042f},3,5);
    }
}
inline void mote(Geometry& g,double phase=0.){
    const Color ochre{.64f,.44f,.19f},amber{.77f,.53f,.21f},dust{.42f,.34f,.24f},dark{.22f,.18f,.13f};
    for(int i=0;i<4;++i){
        const double f=double(i)/3;
        segment(g,{0,1.58,-1.04+.30*i},{.34+.18*f,.34+.19*f,.25},FractalChitinTexture,i%2?ochre:dust,4,9);
    }
    segment(g,{0,1.69,.32},{.46,.43,.49},FractalChitinTexture,dark,5,10);
    segment(g,{0,1.83,.86},{.37,.40,.35},FractalChitinTexture,ochre,5,10);
    for(double side:{-1.,1.}){
        const double flap=.22*std::sin(phase);
        const Vec root{side*.30,1.58,.18},ridge{side*1.28,1.95+flap*.50,-.19},
                  tip{side*2.14,1.73+flap,-.81},tail{side*.80,1.26+flap*.28,-1.32};
        const std::array<Vec,5> rim={ridge,tip,Vec{side*1.64,1.52+flap*.70,-1.18},tail,Vec{side*.43,1.38,-.61}};
        const Vec middle{side*.97,1.63+flap*.36,-.59};
        const auto plane=[&](Vec a,Vec b,Vec c,Color tint){
            g.triangle(mm(a),mm(b),mm(c),FractalChitinTexture,tint,1);
            g.triangle(mm(c),mm(b),mm(a),FractalChitinTexture,tint,1);
        };
        for(std::size_t i=0;i<rim.size()-1;++i){
            plane(root,rim[i],middle,shade(amber,.72+.10*i));
            plane(middle,rim[i],rim[i+1],shade(dust,1.20+.10*i));
            taper(g,middle,rim[i],.029,.009,FractalChitinTexture,dark,4);
        }
        plane(root,middle,rim.back(),shade(ochre,.8));
        taper(g,root,middle,.045,.031,FractalChitinTexture,ochre,5);
        taper(g,root,ridge,.055,.021,FractalChitinTexture,ochre,5);
        for(std::size_t i=0;i+1<rim.size();++i){
            taper(g,rim[i],rim[i+1],.021,.012,FractalChitinTexture,amber,4);
            const Vec vein=(rim[i]+rim[i+1])*.5;
            taper(g,middle+(rim[i]-middle)*.35,vein,.017,.007,FractalChitinTexture,dark,3);
        }
        for(int i=0;i<3;++i){
            const Vec a{side*.32,1.54,.45-.37*i},b{side*(.62+.09*i),1.18,.22-.34*i},
                tipLeg{side*(.81+.06*i),.91,.02-.31*i};
            joint(g,a,b,tipLeg,.075,FractalChitinTexture,dust);
        }
        taper(g,{side*.16,2.03,1.00},{side*.45,2.37,1.22},.070,.039,FractalChitinTexture,ochre);
        taper(g,{side*.45,2.37,1.22},{side*.68,2.57,1.22},.039,.012,FractalChitinTexture,amber);
        segment(g,{side*.26,1.89,1.07},{.16,.18,.15},FractalChitinTexture,{.09f,.065f,.038f},4,8,true);
        segment(g,{side*.30,1.96,1.18},{.05,.044,.044},Lamp,{.31f,.20f,.07f},3,5);
        taper(g,{side*.10,1.62,1.16},{side*.13,1.47,1.38},.061,.01,FractalChitinTexture,dark,5);
        for(int i=0;i<4;++i){
            const Vec a{side*.36,1.71,-.65+.19*i};
            hair(g,a,a+Vec{side*.16,.15,-.07},.014,ochre);
        }
    }
}
// An authored projected soft contact footprint. The game submits only
// onto the actual admitted terrain support, using normal depth testing.
inline void shadowDisc(Geometry& g,Vec center,double rx,double rz,float strength){
    const auto vertex=[&](double x,double z,float u,float v){
        const Vec p=mm(center+Vec{x*rx,0,z*rz});
        return Vertex{float(p.x),float(p.y),float(p.z),0,1,0,u,v,float(FractalContactTexture),strength,0,0};
    };
    const auto a=vertex(-1,-1,0,0),b=vertex(-1,1,0,1),c=vertex(1,1,1,1),d=vertex(1,-1,1,0);
    g.points.insert(g.points.end(),{a,b,c,a,c,d});
}
inline std::optional<double> shadowGround(const fractal::Site& site,const fractal::Deferred& deferred,Vec feet){
    if(const auto index=fractal_fauna::terrace(site,feet,deferred)){
        const Box support=fractal::global(site,site.parts[*index]);
        constexpr double margin=.0041;
        if(feet.x-margin>=support.lo.x&&feet.x+margin<=support.hi.x&&
            feet.z-margin>=support.lo.z&&feet.z+margin<=support.hi.z)return support.hi.y+.000035;
    }
    return {};
}
inline void contactShadow(Geometry& g,fractal_fauna::Species kind,double phase){
    using fractal_fauna::Species;
    if(kind==Species::Mote){shadowDisc(g,{0,0,-.25},2.5,1.85,.29f);return;}
    shadowDisc(g,{0,0,-.45},kind==Species::Springtail?1.75:1.80,2.35,.78f);
    for(double side:{-1.,1.})for(int i=0;i<(kind==Species::Springtail?3:4);++i){
        const auto [knee,tip]=kind==Species::Springtail?springLeg(side,i,phase):miteLeg(side,i,phase);
        const float opacity=float(.68*(1.-.72*std::clamp((tip.y-.045)/.32,0.,1.)));
        shadowDisc(g,{tip.x,0,tip.z},.35,.29,opacity);
    }
}
}

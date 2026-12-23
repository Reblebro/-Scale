#pragma once
// Human-scale visual landmarks for the macro forest. The trees are deliberately
// untouched: the missing middle layer was between blades of grass and 30m trees.
// Groundcover is decorative (like the existing leaf sprigs), not new solid voxels.
// Positions depend only on world seed and coordinates; adjacent chunks and the
// near/distant renderer cannot disagree about placement.
#include "natural-world.hpp"
#include "world.hpp"
#include "render.hpp"
#include <cmath>
#include <cstdint>

namespace grounddetail {
// The old projection used 90-degree VERTICAL FOV (~121 degrees horizontal at
// 16:9), making nearby things look miniature. A 68-degree vertical view has
// more natural first-person proportions while retaining ~100 degrees horizontal.
inline constexpr float SurfaceProjection=1.48f; // cot(vertical_fov/2)
inline constexpr int Grid=6;
inline constexpr double FernHeightMin=.38, FernHeightMax=.84;
inline constexpr double ShrubHeightMin=.85, ShrubHeightMax=1.40;

inline double fraction(std::uint32_t value){return double(value&65535u)/65535.0;}
inline double random(std::uint32_t key,unsigned salt){return fraction(mix(key+salt*0x9e3779b9u));}
inline Color leafShade(double intensity){
    return {float(.38+.17*intensity),float(.58+.21*intensity),float(.36+.13*intensity)};
}
// Narrow, split foliage triangles: non-spherical shapes avoid toy-ball plants.
inline void frond(Geometry& mesh,Vec root,double length,double width,double angle,
                  double bend,int material,Color tint){
    const Vec dir{std::cos(angle),0,std::sin(angle)};
    const Vec side{-dir.z,0,dir.x};
    const Vec start=root+dir*(length*.14);
    const Vec mid=root+dir*(length*.55)+Vec{0,length*(.87+bend*.10),0};
    const Vec tip=root+dir*(length*.96)+Vec{0,length*(.44+bend*.23),0};
    const Vec left=mid-side*(width*.5),right=mid+side*(width*.5);
    mesh.triangle(start,left,tip,material,tint);
    mesh.triangle(start,tip,right,material,tint);
    // A center vein that does not require a second draw call or material.
}
inline void fern(Geometry& mesh,Vec p,double height,double radius,std::uint32_t key){
    const int count=6+int((key>>3)%4);
    const double rotation=6.283185307179586*random(key,1);
    for(int i=0;i<count;++i){
        const double angle=rotation+6.283185307179586*(i+random(key,unsigned(i)+2)*.12)/count;
        const double variation=.78+.4*random(key,unsigned(i)+11);
        frond(mesh,p,height*variation,radius*(.64+.30*variation),angle,
              random(key,unsigned(i)+20)-.5,Leaves,leafShade(.22+.63*variation));
    }
}
inline void shrub(Geometry& mesh,Vec p,double height,double radius,std::uint32_t key){
    // Thin woody forks and elliptical leaf clusters at shoulder/waist scale.
    const int branches=5+int((key>>7)%4);
    const double base=6.283185307179586*random(key,29);
    const Color bark{.43f,.37f,.27f};
    for(int i=0;i<branches;++i){
        const double angle=base+6.283185307179586*i/branches;
        const double drift=.70+.28*random(key,unsigned(i)+33);
        const Vec end=p+Vec{radius*.63*std::cos(angle),height*drift,radius*.63*std::sin(angle)};
        mesh.tube(p+Vec{0,.07,0},end,.011,Timber,bark,4);
        const double fan=.21+.16*random(key,unsigned(i)+41);
        for(int j=0;j<3;++j){
            const double bearing=angle+(j-1)*.53;
            frond(mesh,end-Vec{0,.13,0},height*fan,radius*.45,bearing,
                  .15,Leaves,leafShade(.30+.65*random(key,unsigned(i*3+j)+55)));
        }
    }
}
// One arched rachis, separate swept pinnae with open gaps, and a narrow
// terminal leaf. Silhouette is geometric; no alpha sorting/extra draw.
inline constexpr unsigned FernFrondVertexLimit=54,ShrubForkVertexLimit=96;
inline Color foliageTone(Color tint,double gain){
    return {float(tint.r*gain),float(tint.g*gain),float(tint.b*gain)};
}
inline void pinnaFrond(Geometry& mesh,Vec root,double length,double width,double angle,
                       double arch,std::uint32_t key,Color tint){
    const Vec dir{std::cos(angle),0,std::sin(angle)},side{-dir.z,0,dir.x};
    const auto curve=[&](double t){
        return root+dir*(length*(.08*t+.94*t*t))+
            Vec{0,length*((2.16+arch*.25)*t-(1.59+arch*.36)*t*t),0}+
            side*(length*(random(key,92)-.5)*t*t*.20);
    };
    Vec last=root;
    for(int i=0;i<4;++i){
        const double t=.20+i*.19;
        const Vec joint=curve(t);
        const Vec rib=side*(width*(.030-.004*i));
        // Three visible narrow rachis links plus the basal link. Skin
        // is muted at the base and catches more light out toward the tip.
        mesh.quad(last-rib,last+rib,joint+rib,joint-rib,Leaves,foliageTone(tint,.67+i*.12));
        last=joint;
        const double span=width*(.47+.65*(1.-t));
        for(int sign:{-1,1}){
            const double skew=random(key,unsigned(101+i*2+(sign>0)));
            const Vec next=curve(t+.10+.036*skew);
            const Vec tip=curve(t+.073)+side*(sign*span*(.83+.24*skew))+
                dir*(length*(.060+.064*skew))+Vec{0,span*(.15*skew-.19),0};
            mesh.triangle(joint,tip,next,Leaves,foliageTone(tint,.73+.44*t+.09*skew));
        }
    }
    // Midrib continuation lies inside the terminal pinnule rather than
    // making a dark line around its silhouette.
    const Vec tip=curve(1.),mid=curve(.90),lip=side*(width*.15);
    mesh.triangle(last,mid-lip,tip,Leaves,foliageTone(tint,1.10));
    mesh.triangle(last,tip,mid+lip,Leaves,foliageTone(tint,1.24));
}
inline void fineFern(Geometry& mesh,Vec p,double height,double radius,std::uint32_t key){
    const int count=6+int((key>>3)%4);
    const double rotation=2.*Pi*random(key,1);
    for(int i=0;i<count;++i){
        const double angle=rotation+2.*Pi*(i+random(key,unsigned(i)+2)*.24)/count;
        const double ratio=.70+.48*random(key,unsigned(i)+11);
        pinnaFrond(mesh,p,height*ratio,radius*(.29+.17*ratio),angle,
                   random(key,unsigned(i)+20)-.5,mix(key+unsigned(i)),
                   {float(.58+.18*ratio),float(.79+.15*ratio),float(.44+.10*ratio)});
    }
}
inline void fineShrub(Geometry& mesh,Vec p,double height,double radius,std::uint32_t key){
    const int forks=5+int((key>>7)%4);
    const double rotation=2.*Pi*random(key,29);
    for(int i=0;i<forks;++i){
        const double angle=rotation+2.*Pi*(i+.20*random(key,unsigned(i)+31))/forks;
        const Vec dir{std::cos(angle),0,std::sin(angle)},side{-dir.z,0,dir.x};
        const Vec end=p+dir*(radius*(.55+.29*random(key,unsigned(i)+34)))+
            Vec{0,height*(.62+.35*random(key,unsigned(i)+42)),0};
        mesh.tube(p,end,.011,Timber,{.48f,.39f,.28f},4);
        for(int n=0;n<4;++n){
            const auto tag=unsigned(i*12+n*3+71);
            const Vec stem=p+(end-p)*(.57+n*.13);
            const double sign=n&1?1.:-1.;
            const double reach=radius*(.31+.21*random(key,tag));
            const Vec sweep=dir*.74+side*(sign*(.53+.26*random(key,tag+1)));
            const Vec edge{-sweep.z,0,sweep.x};
            const auto center=stem+sweep*(reach*.49)+Vec{0,reach*.34,0};
            const auto tip=stem+sweep*reach+Vec{0,reach*(.12+.37*random(key,tag+2)),0};
            const auto left=center-edge*(reach*.25)-Vec{0,reach*.13,0};
            const auto right=center+edge*(reach*.25)-Vec{0,reach*.12,0};
            const Color base{.62f,.83f,.53f};
            mesh.triangle(stem,left,center,Leaves,foliageTone(base,.74));
            mesh.triangle(stem,center,right,Leaves,foliageTone(base,.91));
            mesh.triangle(left,tip,center,Leaves,foliageTone(base,1.03));
            mesh.triangle(center,tip,right,Leaves,foliageTone(base,1.20));
        }
    }
}
// Return count for deterministic, non-graphics unit tests.
inline int emit(Geometry& mesh,const World& world,int tx,int tz,std::uint64_t seed,bool fine=false){
    const double spacing=32.0/Grid;
    int placed=0;
    for(int iz=0;iz<Grid;++iz)for(int ix=0;ix<Grid;++ix){
        const int slotX=tx*Grid+ix,slotZ=tz*Grid+iz;
        const std::uint32_t key=natural::hash(slotX,slotZ,seed,0x6d4c3u);
        const double wx=tx*32.+(ix+.20+.60*random(key,1))*spacing;
        const double wz=tz*32.+(iz+.20+.60*random(key,2))*spacing;
        if(std::hypot(wx-.5,wz+7.)<19.0)continue; // opening equipment and camp
        if(natural::trailReserved(wx,wz,seed))continue;
        const double forest=natural::forestStrength(wx,wz,seed);
        if(random(key,3)>.30+.57*forest)continue;
        const int gx=int(std::floor(wx)),gz=int(std::floor(wz));
        const auto* roof=world.roof({gx,0,gz});
        if(!roof || roof->low()<23.0 || roof->high()>60.0 || roof->high()-roof->low()>.82)continue;
        const double h=roof->height(wx-gx,wz-gz);
        const int groundY=int(std::floor(h));
        if(world.altered({gx,groundY,gz}) || world.altered({gx,groundY-1,gz}))continue;
        // A stem must not grow out of a solid tree root or a manually placed block.
        if(world.sample(0,{gx,groundY+1,gz}).solid())continue;
        Vec at{wx-tx*32.,h+.012,wz-tz*32.};
        if(fine){
            if(world.waterAt({wx,h+.04,wz}))continue;
            at=at-roof->normal(wx-gx,wz-gz)*.058;
        }
        const auto plantBegin=mesh.points.size();
        const bool bush=random(key,4)>.61;
        if(bush){
            const double height=ShrubHeightMin+(ShrubHeightMax-ShrubHeightMin)*random(key,5);
            if(fine)fineShrub(mesh,at,height,.29+.26*random(key,6),key);
            else shrub(mesh,at,height,.29+.26*random(key,6),key);
        }else{
            const double height=FernHeightMin+(FernHeightMax-FernHeightMin)*random(key,5);
            if(fine)fineFern(mesh,at,height,.30+.29*random(key,6),key);
            else fern(mesh,at,height,.30+.29*random(key,6),key);
        }
        // Use one root-relative weight field for each whole plant so narrow
        // leaf joints stay attached when the local breeze passes through.
        for(auto i=plantBegin;i<mesh.points.size();++i){
            auto& v=mesh.points[i];
            v.id+=float(.125*std::clamp((v.y-at.y)*1.25,0.,1.));
        }
        ++placed;
    }
    return placed;
}
// Enhanced mesh aliases no gameplay objects: graphics changes never alter
// placement authority, collision or saves. Draw distance selects Ultra's
// denser layer without adding a persisted setting or changing Low/Pace.
enum class Detail { Sparse, High, Ultra };
inline Detail detail(const GraphicsOptions& options){
    if(options.foliage<3)return Detail::Sparse;
    return options.distance>=3?Detail::Ultra:Detail::High;
}
inline constexpr int FloorGrid=32;
inline constexpr double radius(Detail tier){
    return tier==Detail::Ultra?42.:tier==Detail::High?33.:42.;
}
inline constexpr unsigned maxFloorVertices(Detail tier){
    // High has a fixed checkerboard; only Ultra can emit 90-vertex cones.
    return tier==Detail::Sparse?0u:(tier==Detail::Ultra?unsigned(FloorGrid*FloorGrid)*90u:
              unsigned(FloorGrid*FloorGrid/2)*51u);
}
inline Vec radial(double angle){return {std::cos(angle),0,std::sin(angle)};}

// Shared patch variation makes neighboring stems read as one stand, not
// a repeating row of identical six-point stars. The rendered support and
// trail test remain authoritative; this only chooses decorative blades.
inline constexpr double BladeWidthMin=.020,BladeWidthMax=.040,BladeRootSink=.036;
struct BladeSupport {Vec surface;Vec normal;};
template<class Support>
inline void tuft(Geometry& mesh,Vec p,std::uint32_t key,double dry,double cluster,Vec patchLean,Support support){
    const double height=(.14+.45*random(key,13))*(.82+.27*cluster);
    const double spin=2.*Pi*random(key,14);
    const int blades=3+int(random(key,52)>.42 || cluster>.70);
    const double shape=random(key,54);
    for(int n=0;n<blades;++n){
        const auto salt=unsigned(n)*11u+60u;
        const double angle=spin+(2.*Pi/blades)*(n+.56*(random(key,salt)-.5));
        const Vec d=radial(angle),side{-d.z,0,d.x};
        const double h=height*(.60+.55*random(key,salt+1));
        const double w=.5*std::lerp(BladeWidthMin,BladeWidthMax,random(key,salt+2));
        const double reach=std::min(.54,h*(.25+1.15*shape+.50*random(key,salt+3)));
        const double tilt=random(key,salt+4)-.5;
        // Sample the exact rendered roof triangle under this blade, not
        // the tuft center. Sink along its normal so roots can't hover
        // over downhill facets, even where the clump crosses a cell seam.
        const auto [at,normal]=support(p+d*(.025+.085*random(key,salt+5)));
        const Vec buried=at-normal*BladeRootSink;
        const Vec lower=at+Vec{0,h*.40,0}+d*(reach*.14)+patchLean*(h*.12);
        const Vec knee=at+Vec{0,h*(.74+tilt*.16),0}+d*(reach*.49)+patchLean*(h*.29);
        // Tips of broad, mature blades droop; spring shoots stay erect.
        // The offset also curls the strip sideways instead of making Vs.
        const Vec tip=at+Vec{0,h*(1.01-.42*shape+tilt*.20),0}
                          +d*(reach*.84)+side*(h*tilt*.22)+patchLean*(h*.29);
        const Vec lowerA=lower-side*w,lowerB=lower+side*w;
        const Vec upperA=knee-(side*.88+d*tilt*.45)*(w*.44);
        const Vec upperB=knee+(side*.88+d*tilt*.45)*(w*.44);
        const bool straw=dry+.49*(random(key,salt+6)-.5)>.70;
        const double olive=.22+.48*dry+.30*random(key,salt+7);
        const double light=.78+.27*random(key,salt+8);
        const int material=straw?Sand:Leaves;
        const Color stem=straw?Color{float(.52*light),float(.41*light),float(.29*light)}:
            Color{float((.47+.20*olive)*light),float((.60-.13*olive)*light),float((.40-.15*olive)*light)};
        const Color gold=straw?Color{.83f,.75f,.57f}:
            Color{float(std::lerp(.80,1.30,olive)),float(std::lerp(.99,.89,olive)),float(std::lerp(.70,.39,olive))};
        const auto bendBegin=mesh.points.size();
        mesh.triangle(buried,lowerB,lowerA,material,stem);
        mesh.triangle(lowerA,lowerB,upperA,material,stem);
        mesh.triangle(lowerB,upperB,upperA,material,gold);
        mesh.triangle(upperA,upperB,tip,material,gold);
        // Per-authored-blade bend weights pin each root and follow curled tips.
        constexpr float weights[]{0,.34f,.34f,.34f,.34f,.71f,.34f,.71f,.71f,.71f,.71f,1};
        for(std::size_t i=0;i<12;++i)mesh.points[bendBegin+i].id+=.125f*weights[i];
    }
}
inline void flower(Geometry& mesh,Vec p,std::uint32_t key){
    static constexpr Color Petal[]{
        {1.28f,.84f,1.22f},{1.42f,1.10f,.49f},{1.28f,1.22f,1.13f},{.76f,.82f,1.45f}
    };
    const double h=.24+.31*random(key,22);
    const double spin=2.*Pi*random(key,23);
    const Vec bend=radial(spin),top=p+bend*h*.19+Vec{0,h,0};
    const Color stem{.49f,.67f,.37f},center{1.34f,1.12f,.48f};
    for(double angle:{spin,spin+Pi*.5}){
        const Vec side=radial(angle)*.014;
        mesh.triangle(p-side,p+side,top,Leaves,stem);
    }
    const Vec mound=top+Vec{0,.022,0};
    const double r=.055+.045*random(key,24);
    for(int i=0;i<5;++i){
        const double a=spin+i*(2.*Pi/5.);
        const Vec neck=top+radial(a)*r*.23;
        mesh.triangle(neck,top+radial(a-.37)*r*.60+Vec{0,.03,0},
                      top+radial(a)*r+Vec{0,.009,0},Enamel,Petal[(key>>4)&3u]);
        mesh.triangle(neck,top+radial(a)*r+Vec{0,.009,0},
                      top+radial(a+.37)*r*.60+Vec{0,.03,0},Enamel,Petal[(key>>4)&3u]);
        mesh.triangle(mound,neck,top+radial(a+2.*Pi/5.)*r*.23,Enamel,center);
    }
}
inline void pebble(Geometry& mesh,Vec p,std::uint32_t key,bool litter){
    const double spin=2.*Pi*random(key,26);
    const double length=.095+.19*random(key,27),height=length*(litter?.31:.57);
    const Vec dir=radial(spin),side{-dir.z,0,dir.x};
    const Color tint=litter?Color{.65f,.49f,.33f}:Color{.83f,.82f,.77f};
    const int material=litter?Timber:Stone;
    const Vec peak=p+dir*length*.19+Vec{0,height,0};
    const Vec corners[]{p+dir*length,p+side*length*.53,p-dir*length*.78,p-side*length*.65};
    for(int i=0;i<4;++i)mesh.triangle(corners[i],corners[(i+1)%4],peak,material,tint);
}
enum class Litter { Gravel, Twigs, Pinecone, Moss };
template<class Support>
bool litterProp(Geometry& mesh,Vec p,std::uint32_t key,Litter type,Support support){
    const double spin=2.*Pi*random(key,301);
    const Vec along=radial(spin),across=radial(spin+Pi*.5);
    const auto anchor=[&](Vec sample,double offset)->std::optional<Vec>{
        const auto y=support(sample);
        if(!y)return {};
        sample.y=*y+offset;return sample;
    };
    if(type==Litter::Twigs){
        const double len=.11+.078*random(key,302);
        const auto a=anchor(p-along*len,.007),b=anchor(p,.018);
        const auto c=anchor(p+along*len,.012),d=anchor(p+along*len*.59+across*len*.54,.018);
        if(!a||!b||!c||!d)return false;
        // Junctions touch inside the thicker branch; only its exposed
        // tips need cap triangles. Keep the whole fork under one cone.
        const auto rod=[&](Vec from,Vec to,double r,Color ink,bool fromCap,bool toCap){
            const Vec tangent=unit(to-from);
            const Vec u=unit(cross(tangent,{0,1,0})),v=cross(tangent,u);
            const auto rim=[&](int i){const double theta=i*2.*Pi/3.;
                return (u*std::cos(theta)+v*std::sin(theta))*r;};
            for(int i=0;i<3;++i){
                const Vec first=rim(i),next=rim((i+1)%3);
                mesh.quad(from+first,from+next,to+next*.67,to+first*.67,Timber,ink);
                if(fromCap)mesh.triangle(from,from+next,from+first,Timber,ink);
                if(toCap)mesh.triangle(to,to+first*.67,to+next*.67,Timber,ink);
            }
        };
        rod(*a,*b,.014,{.67f,.49f,.29f},true,false);
        rod(*b,*c,.010,{.84f,.66f,.43f},false,true);
        rod(*b,*d,.007,{.86f,.68f,.40f},false,true);
        return true;
    }
    const bool moss=type==Litter::Moss,cone=type==Litter::Pinecone;
    const int sides=cone||moss?6:5;
    const double reach=(cone?.056:moss?.125:.068)+random(key,303)*(moss?.07:.054);
    const double aspect=cone?.62:moss?.76:.68+.25*random(key,304);
    const double h=reach*(cone?1.04:moss?.28:.43+.25*random(key,305));
    const int material=cone?Timber:moss?Grass:Stone;
    const Color shade=cone?Color{.81f,.65f,.43f}:moss?Color{.75f,.91f,.44f}:Color{.92f,.88f,.77f};
    std::array<Vec,6> rim{},lip{},upper{};
    const auto cap=anchor(p+along*(.15*reach),h);
    if(!cap)return false;
    for(int i=0;i<sides;++i){
        const auto salt=unsigned(i)*3u+310u;
        const double bearing=i*2.*Pi/sides+.19*(random(key,salt)-.5);
        const double jag=.82+.22*random(key,salt+1);
        const Vec ray=(along*std::cos(bearing)+across*(aspect*std::sin(bearing)))*(reach*jag);
        const auto first=anchor(p+ray,-.014);
        const auto middle=anchor(p+ray*(cone?.88:.77),h*(.42+.25*random(key,salt+2)));
        if(!first||!middle)return false;
        rim[i]=*first;lip[i]=*middle;
        if(cone){
            const auto tip=anchor(p+ray*.56+across*.013,h*(.71+.15*(i&1)));
            if(!tip)return false;
            upper[i]=*tip;
        }
    }
    for(int i=0;i<sides;++i){
        const int next=(i+1)%sides;
        const double shadeVar=.76+.30*random(key,unsigned(i)+332u);
        mesh.quad(rim[next],rim[i],lip[i],lip[next],material,foliageTone(shade,shadeVar));
        if(cone){
            // Overlapping-looking chestnut bands, not a pyramid painted brown.
            mesh.quad(lip[next],lip[i],upper[i],upper[next],material,foliageTone(shade,shadeVar*.76));
            mesh.triangle(upper[next],upper[i],*cap,material,foliageTone(shade,shadeVar*1.15));
        }else{
            mesh.triangle(lip[next],lip[i],*cap,material,foliageTone(shade,shadeVar*1.14));
        }
    }
    return true;
}

inline int emitFloor(Geometry& mesh,const World& world,int tx,int tz,std::uint64_t seed,Detail tier){
    if(tier==Detail::Sparse)return 0;
    int placed=0;
    const bool ultra=tier==Detail::Ultra;
    for(int iz=0;iz<FloorGrid;++iz)for(int ix=0;ix<FloorGrid;++ix){
        // Ultra adds cells, rather than reseeding plants already seen on High.
        if(!ultra&&((ix^iz)&1))continue;
        const auto key=natural::hash(tx*FloorGrid+ix,tz*FloorGrid+iz,seed,0xff981u);
        const double x=(ix+.20+.60*random(key,1))*(32./FloorGrid);
        const double z=(iz+.20+.60*random(key,2))*(32./FloorGrid);
        const double wx=tx*32.+x,wz=tz*32.+z;
        // Favor a visibly dense verge, but validate the emitted vertices
        // near the walking line so even curved trails remain unobstructed.
        // Legacy ferns and shrubs still honor the original 5.8 m clearing.
        const double edge=natural::trailEdge(wx,wz,seed);
        if(std::hypot(wx-.5,wz+7.)<19. || edge>-.42)continue;
        const bool verge=edge> -1.98;
        const double forest=natural::forestStrength(wx,wz,seed);
        const auto patch=natural::hash(int(std::floor(wx/3.)),int(std::floor(wz/3.)),seed,0xbc177u);
        const double cluster=random(patch,1);
        const double admit=.22+.57*forest+.28*cluster;
        // Most candidates are admitted before world lookups. Marginal sites
        // can still anchor to real roots or rocky support in the same patch.
        const double chance=random(key,3);
        if(!verge&&chance>admit+.11)continue;
        const int gx=int(std::floor(wx)),gz=int(std::floor(wz));
        const auto* roof=world.roof({gx,0,gz});
        if(!roof||roof->low()<24.12||roof->high()>60.||roof->high()-roof->low()>.82)continue;
        const double height=roof->height(wx-gx,wz-gz);
        const int support=int(std::ceil(height))-1,above=int(std::floor(height))+1;
        const Cell base{gx,support,gz},air{gx,above,gz};
        if(world.altered(base)||world.altered(air)||world.sample(0,air).solid()||
           world.naturalTree(base)||world.naturalTree(air))continue;
        if(world.waterAt({wx,height+.05,wz}))continue;
        const Vec at{x,height+.008,z};
        bool roots=false;
        for(const auto offset:{Cell{1,0,0},Cell{-1,0,0},Cell{0,0,1},Cell{0,0,-1}})
            if(world.naturalTree(base+offset)||world.naturalTree(air+offset)){roots=true;break;}
        const int material=world.sample(0,base).id;
        const bool stone=material==Stone || material==Quartz || material==Sand;
        if(!verge&&!roots&&!stone&&chance>admit)continue;
        const double dry=std::clamp(random(patch,2)*1.09+.10*double(stone)-.20*double(roots),0.,1.);
        const double kind=random(key,4);
        const auto first=mesh.points.size();
        if(kind<(verge?.83:roots?.78:stone?.75:.69)){
            const auto anchor=[&](Vec foot)->BladeSupport{
                const double fx=tx*32.+foot.x,fz=tz*32.+foot.z;
                const int ix=int(std::floor(fx)),iz=int(std::floor(fz));
                const auto* actual=ix==gx&&iz==gz?roof:world.roof({ix,0,iz});
                if(actual){
                    const double y=actual->height(fx-ix,fz-iz);
                    // A missing or altered neighbor is not authority for a
                    // separate floating stem. Keep that blade at the valid
                    // tuft anchor rather than extending across an edit.
                    if((ix==gx&&iz==gz)||(!world.altered({ix,int(std::ceil(y))-1,iz})&&std::abs(y-height)<.4)){
                        foot.y=y;
                        return {foot,actual->normal(fx-ix,fz-iz)};
                    }
                }
                return {{x,height,z},roof->normal(wx-gx,wz-gz)};
            };
            tuft(mesh,at,key,dry,cluster,radial(random(patch,3)*2.*Pi),anchor);
        }else if(kind<(verge?.91:.82) && !roots)flower(mesh,at,key);
        else if(ultra&&((ix^iz)&1)){
            const auto footprint=[&](Vec point)->std::optional<double>{
                const double fx=tx*32.+point.x,fz=tz*32.+point.z;
                if(natural::trailSurface(fx,fz,seed))return {};
                const int ix=int(std::floor(fx)),iz=int(std::floor(fz));
                const auto* floor=ix==gx&&iz==gz?roof:world.roof({ix,0,iz});
                if(!floor||floor->low()<24.12)return {};
                const double y=floor->height(fx-ix,fz-iz);
                if(std::abs(y-height)>.18)return {};
                if(ix!=gx||iz!=gz){
                    const Cell solid{ix,int(std::ceil(y))-1,iz},head{ix,int(std::floor(y))+1,iz};
                    if(world.altered(solid)||world.altered(head)||world.sample(0,head).solid()||
                       world.naturalTree(solid)||world.naturalTree(head)||world.waterAt({fx,y+.04,fz}))return {};
                }
                return y;
            };
            const double pick=random(key,304);
            const Litter type=roots?(pick<.24?Litter::Twigs:pick<.42?Litter::Pinecone:Litter::Moss):
                pick<.15?Litter::Twigs:pick<.27?Litter::Pinecone:pick<.52?Litter::Moss:Litter::Gravel;
            if(!litterProp(mesh,at,key,type,footprint))continue;
        }else pebble(mesh,at,key,roots);
        if(edge> -1.25&&std::any_of(mesh.points.begin()+first,mesh.points.end(),[&](const Vertex& v){
            return natural::trailSurface(tx*32.+v.x,tz*32.+v.z,seed);
        })){mesh.points.resize(first);continue;}
        ++placed;
    }
    return placed;
}

}

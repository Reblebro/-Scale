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
// Return count for deterministic, non-graphics unit tests.
inline int emit(Geometry& mesh,const World& world,int tx,int tz,std::uint64_t seed){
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
        const bool bush=random(key,4)>.61;
        if(bush){
            const double height=ShrubHeightMin+(ShrubHeightMax-ShrubHeightMin)*random(key,5);
            shrub(mesh,at,height,.29+.26*random(key,6),key);
        }else{
            const double height=FernHeightMin+(FernHeightMax-FernHeightMin)*random(key,5);
            fern(mesh,at,height,.30+.29*random(key,6),key);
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
    // No candidate emits more than 51 vertices. High has a fixed checkerboard.
    return tier==Detail::Sparse?0u:(tier==Detail::Ultra?unsigned(FloorGrid*FloorGrid):unsigned(FloorGrid*FloorGrid/2))*51u;
}
inline Vec radial(double angle){return {std::cos(angle),0,std::sin(angle)};}

inline void tuft(Geometry& mesh,Vec p,std::uint32_t key){
    const double height=.23+.31*random(key,13);
    const double spin=2.*Pi*random(key,14);
    const int blades=5+int(key%3);
    const Color base{.66f,.83f,.46f},tip{.86f,1.02f,.62f};
    for(int n=0;n<blades;++n){
        const Vec d=radial(spin+(2.*Pi/blades)*n),side{-d.z,0,d.x};
        const double h=height*(.70+.48*random(key,unsigned(n)+16));
        const Vec at=p+d*(.036*double(n))-Vec{0,.023,0};
        const Vec middle=at+d*h*.24+Vec{0,h*.56,0};
        const Vec peak=at+d*h*.70+Vec{0,h,0};
        const Vec a=middle+side*h*.075,b=middle-side*h*.075;
        mesh.triangle(at,b,a,Leaves,base);
        mesh.triangle(a,b,peak,Leaves,tip);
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
        if(!verge&&random(key,3)>.36+.61*forest)continue;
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
        const double kind=random(key,4);
        const auto first=mesh.points.size();
        if(kind<(verge?.82:.69))tuft(mesh,at,key);
        else if(kind<(verge?.91:.82) && !roots)flower(mesh,at,key);
        else pebble(mesh,at,key,roots);
        if(edge> -1.25&&std::any_of(mesh.points.begin()+first,mesh.points.end(),[&](const Vertex& v){
            return natural::trailSurface(tx*32.+v.x,tz*32.+v.z,seed);
        })){mesh.points.resize(first);continue;}
        ++placed;
    }
    return placed;
}

}

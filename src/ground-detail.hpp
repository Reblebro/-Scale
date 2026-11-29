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
        if(!roof || roof->low()<23.0 || roof->high()>60.0 || roof->high()-roof->low()>.52)continue;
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
}

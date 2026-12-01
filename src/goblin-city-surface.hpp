#pragma once
// Shared, deterministic, GPU-textured goblin-city surface detail.
// This is ONE immutable mesh per citadel/outpost type, never a per-frame
// construction pass or additional editable voxel layer.
#include "render.hpp"
#include "settlement.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace goblincityart {
static_assert(FortressMasonryTexture==69 && FortressWoodTexture==70 && FortressShingleTexture==71,
              "Keep the procedural city-material shader layer indices in sync");
inline std::uint32_t hash(int a,int b,int c){
    std::uint32_t x=std::uint32_t(a)*0x9e3779b9u ^
                    std::uint32_t(b)*0x85ebca6bu ^
                    std::uint32_t(c)*0xc2b2ae35u;
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;
    return x^(x>>16);
}
inline Color dressedStone(int x,int y,int z){
    // Blend neighboring stones instead of tinting every cell independently.
    // Keep subtle stone-to-stone variation; geology supplies fine texture.
    const auto sample=[](int a,int b,int c){
        return float(hash(a,b,c)%997)/997.f;
    };
    const float smooth=.40f*sample(x,y,z)+
         .15f*(sample(x-1,y,z)+sample(x+1,y,z)+
                sample(x,y,z-1)+sample(x,y,z+1));
    const float v=.81f+.09f*smooth;
    const float moss=y<=3 && (hash(z,y,x)%11==0)? .025f:0.f;
    return {v*(1.f-.28f*moss),v*(.99f+.09f*moss),
            v*(.95f-.16f*moss)};
}
// Only real solid fortress cells receive this facing. The open gates remain
// transparent, and the physical, mineable voxel grid is never changed.
template<class Material>
inline void wallSkin(Geometry& g,int width,int depth,int height,Material material){
    for(int y=1;y<height;++y){
        for(int z=0;z<depth;++z){
            for(int x:{0,width-1,1,width-2}){
                const int id=material(x,y,z);
                if(id!=Stone && id!=Clay)continue;
                const double face=(x==0?-.045:x==width-1?width+.045:
                                  x==1?2.045:width-2.045);
                const bool minus=x==0||x==width-2;
                const auto tint=dressedStone(x,y,z);
                const double yy=double(y),zz=double(z);
                if(minus)
                    g.quad({face,yy,zz},{face,yy,zz+1.},{face,yy+1.,zz+1.},{face,yy+1.,zz},
                           FortressMasonryTexture,tint,1.0f);
                else
                    g.quad({face,yy,zz},{face,yy+1.,zz},{face,yy+1.,zz+1.},{face,yy,zz+1.},
                           FortressMasonryTexture,tint,1.0f);
            }
        }
        for(int x=2;x<width-2;++x){
            for(int z:{0,depth-1,1,depth-2}){
                const int id=material(x,y,z);
                if(id!=Stone && id!=Clay)continue;
                const double face=z==0?-.045:z==depth-1?depth+.045:
                                  z==1?2.045:depth-2.045;
                const bool minus=z==0||z==depth-2;
                const auto tint=dressedStone(x,y,z);
                const double yy=double(y),xx=double(x);
                if(minus)
                    g.quad({xx,yy,face},{xx,yy+1.,face},{xx+1.,yy+1.,face},{xx+1.,yy,face},
                           FortressMasonryTexture,tint,1.0f);
                else
                    g.quad({xx,yy,face},{xx+1.,yy,face},{xx+1.,yy+1.,face},{xx,yy+1.,face},
                           FortressMasonryTexture,tint,1.0f);
            }
        }
    }
}
// Mutable stone facades are distinct from immutable timber and roof trim.
template<class Material>
inline void keepStoneFacades(Geometry& g,Material material){
    for(int y=1;y<=14;++y){
        for(int z=8;z<=26;++z){
            for(int x:{25,36}){
                const int id=material(x,y,z);
                if(id!=Stone && id!=Clay)continue;
                const double xx=x==25?24.935:37.065;
                const double yy=double(y),zz=double(z);
                const Color shade=dressedStone(x,y,z);
                if(x==25)
                    g.quad({xx,yy,zz},{xx,yy,zz+1.},
                           {xx,yy+1.,zz+1.},{xx,yy+1.,zz},
                           FortressMasonryTexture,shade);
                else
                    g.quad({xx,yy,zz},{xx,yy+1.,zz},
                           {xx,yy+1.,zz+1.},{xx,yy,zz+1.},
                           FortressMasonryTexture,shade);
            }
        }
        for(int x=26;x<=35;++x){
            for(int z:{8,26}){
                const int id=material(x,y,z);
                if(id!=Stone && id!=Clay)continue;
                const double zz=z==8?7.935:27.065;
                const double xx=double(x),yy=double(y);
                const Color shade=dressedStone(x,y,z);
                if(z==8)
                    g.quad({xx,yy,zz},{xx,yy+1.,zz},
                           {xx+1.,yy+1.,zz},{xx+1.,yy,zz},
                           FortressMasonryTexture,shade);
                else
                    g.quad({xx,yy,zz},{xx+1.,yy,zz},
                           {xx+1.,yy+1.,zz},{xx,yy+1.,zz},
                           FortressMasonryTexture,shade);
            }
        }
    }
}
inline void keepTrim(Geometry& g){
    const Color oak{.37f,.30f,.24f};
    for(int z:{8,26}){
        const double zz=z==8?7.82:27.18;
        for(int y:{5,10,14})
            g.box({26.15,double(y),zz-.11},{35.8,double(y)+.22,zz+.11},
                  FortressWoodTexture,oak);
        for(int x:{27,34})
            g.box({double(x)-.16,1.1,zz-.14},
                  {double(x)+.16,14.6,zz+.14},FortressWoodTexture,oak);
    }
    // Each shingle is in the same immutable mesh; no per-frame tile creation.
    for(int tier=0;tier<3;++tier){
        const int left=27+tier,right=34-tier;
        const int front=tier==2?13:10+tier;
        const int back=tier==2?21:24-tier;
        const double y=17.10+tier+.18;
        for(double x=left;x<=right+0.55;x+=.82)
            for(double z=front;z<=back+.55;z+=.70){
                const auto h=hash(int(x*9),int(z*11),tier+47);
                const float variation=.66f+float(h%28)*.01f;
                const Color slate{variation*.56f,variation*.62f,variation*.67f};
                const double xx=std::min(x+.90,double(right+1)),
                             zz=std::min(z+.76,double(back+1));
                if(xx<=x || zz<=z)continue;
                g.quad({x,y,z},{xx,y,z},{xx,y,zz},{x,y,zz},
                       FortressShingleTexture,slate,1.f);
            }
    }
}
// Texture exposed bastion cell faces without visually closing their doors.
template<class Material>
inline void bastionFacades(Geometry& g,Material material){
    using settlement::Fortress;
    for(int cx:{4,Fortress::width-5})for(int cz:{4,Fortress::depth-5})
        for(int y=1;y<=18;++y)
            for(int z=std::max(0,cz-5);z<=std::min(Fortress::depth-1,cz+5);++z)
                for(int x=std::max(0,cx-5);x<=std::min(Fortress::width-1,cx+5);++x){
                    if(!Fortress::turret(x,z))continue;
                    const int id=material(x,y,z);
                    if(id!=Stone && id!=Clay)continue;
                    const Color tint=dressedStone(x,y,z);
                    const double xx=double(x),yy=double(y),zz=double(z);
                    if(material(x-1,y,z)==Air)
                        g.quad({xx-.07,yy,zz},{xx-.07,yy,zz+1.},
                               {xx-.07,yy+1.,zz+1.},{xx-.07,yy+1.,zz},
                               FortressMasonryTexture,tint);
                    if(material(x+1,y,z)==Air)
                        g.quad({xx+1.07,yy,zz},{xx+1.07,yy+1.,zz},
                               {xx+1.07,yy+1.,zz+1.},{xx+1.07,yy,zz+1.},
                               FortressMasonryTexture,tint);
                    if(material(x,y,z-1)==Air)
                        g.quad({xx,yy,zz-.07},{xx,yy+1.,zz-.07},
                               {xx+1.,yy+1.,zz-.07},{xx+1.,yy,zz-.07},
                               FortressMasonryTexture,tint);
                    if(material(x,y,z+1)==Air)
                        g.quad({xx,yy,zz+1.07},{xx+1.,yy,zz+1.07},
                               {xx+1.,yy+1.,zz+1.07},{xx,yy+1.,zz+1.07},
                               FortressMasonryTexture,tint);
                }
}
inline void fortressWalls(Geometry& g){
    wallSkin(g,settlement::Fortress::width,settlement::Fortress::depth,16,
        [](int x,int y,int z){return settlement::Fortress::material(x,y,z);});
}
inline void outpostWalls(Geometry& g,int district){
    wallSkin(g,settlement::Territories::outpostWidth,
            settlement::Territories::outpostDepth,13,
        [district](int x,int y,int z){return settlement::Territories::villageMaterial(district,x,y,z);});
}
// On edited structures, stone facing follows the actual mineable voxels.
// Physical-world samples are never requested for untouched shared skins.
inline void physicalMasonry(Geometry& g,const World& world,Cell base,int district){
    const auto material=[&](int x,int y,int z){
        return world.sample(FineDepth,base+Cell{x,y,z}).id;
    };
    if(district==0){
        wallSkin(g,settlement::Fortress::width,settlement::Fortress::depth,
                 16,material);
        keepStoneFacades(g,material);
        bastionFacades(g,material);
    }else{
        wallSkin(g,settlement::Territories::outpostWidth,
                 settlement::Territories::outpostDepth,13,material);
    }
}
// Initial, untouched city geometry is built once and reused for all factions.
inline void originalMasonry(Geometry& g,int district){
    if(district==0){
        fortressWalls(g);
        keepStoneFacades(g,[](int x,int y,int z){
            return settlement::Fortress::material(x,y,z);
        });
        bastionFacades(g,[](int x,int y,int z){
            return settlement::Fortress::material(x,y,z);
        });
    }else outpostWalls(g,district);
}
inline void roofShingles(Geometry& g,double left,double peak,double right,
                         double z0,double z1,double low,double high,int salt){
    constexpr int across=8;
    for(int side=0;side<2;++side){
        const double begin=side==0?left:peak,end=side==0?peak:right;
        for(int step=0;step<across;++step){
            const double a=double(step)/across,b=double(step+1)/across;
            const double ax=std::lerp(begin,end,a),bx=std::lerp(begin,end,b);
            const double ay=std::lerp(side==0?low:high,side==0?high:low,a);
            const double by=std::lerp(side==0?low:high,side==0?high:low,b);
            constexpr double run=.64;
            const int count=int(std::ceil((z1-z0)/run));
            for(int row=0;row<count;++row){
                const double za=z0+row*run;
                const double zb=std::min(z1,za+run+.085);
                if(zb<=za)continue;
                const std::uint32_t h=hash(step,row,salt+side*13);
                const float shade=.79f+float(h%37)/100.f;
                const Color slate{.50f*shade,.55f*shade,.60f*shade};
                const double lift=.055+.012*double(h%5);
                g.quad({ax,ay+lift,za},{ax,ay+lift,zb},
                       {bx,by+lift,zb},{bx,by+lift,za},
                       FortressShingleTexture,slate,2.f);
                if((h&3)==0)
                    g.quad({ax,ay+.095,zb-.045},{bx,by+.095,zb-.045},
                           {bx,by+.113,zb+.01},{ax,ay+.113,zb+.01},
                           FortressWoodTexture,{.25f,.24f,.24f},1.f);
            }
        }
    }
}
inline void houseTimbers(Geometry& g,const settlement::Fortress::CityHouse& h){
    const double x=h.x,z=h.z,w=h.width,d=h.depth;
    const Color darkOak{.54f,.40f,.29f},iron{.32f,.32f,.31f};
    for(double xx:{x+.08,x+w-.08})for(double zz:{z+.08,z+d-.08}){
        g.tube({xx,1.,zz},{xx,8.87,zz},.13,
               FortressWoodTexture,darkOak,8);
        g.box({xx-.19,1.02,zz-.19},{xx+.19,1.27,zz+.19},
              FortressMasonryTexture,iron);
    }
    for(int level:{3,7}){
        for(double zz:{z-.08,z+d+.08})
            g.tube({x+.18,double(level),zz},{x+w-.18,double(level),zz},
                   .125,FortressWoodTexture,darkOak,8);
        for(double xx:{x-.08,x+w+.08})
            g.tube({xx,double(level),z+.2},{xx,double(level),z+d-.2},
                   .125,FortressWoodTexture,darkOak,8);
    }
    for(double zz:{z-.11,z+d+.11})
        for(int col=1;col<int(w)-1;col+=3){
            const double xx=x+col;
            g.tube({xx,4.35,zz},{xx+1.45,6.98,zz},
                   .09,FortressWoodTexture,darkOak,6);
        }
    for(int side=0;side<2;++side){
        const double xx=side?x+w+.08:x-.08;
        for(int zi:{2,int(d)-3}){
            const double zz=z+zi+.5;
            g.box({xx-.12,4.83,zz-.61},{xx+.12,7.13,zz+.61},
                  FortressMasonryTexture,{.28f,.35f,.36f});
            for(double dz:{-.47,.47})
                g.tube({xx+(side?.17:-.17),5.0,zz+dz},
                       {xx+(side?.17:-.17),6.98,zz+dz},
                       .095,FortressWoodTexture,darkOak,6);
            g.tube({xx+(side?.18:-.18),6.05,zz-.52},
                   {xx+(side?.18:-.18),6.05,zz+.52},
                   .055,BrassTexture,{.60f,.49f,.26f},6);
        }
    }
}
} // namespace goblincityart

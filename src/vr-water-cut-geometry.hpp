#pragma once
#include "vr-water-cells.hpp"
namespace scalevr {
// Static geometric intersection, in SI metres. The canonical bed is a
// piecewise-linear height field and construction is the existing blockBox.
// Face area is a water-side cross-section, NOT a fluid-to-fluid connection:
// a face on the free surface or wet footprint edge needs its own BC.
struct WetMeasure {
    bool valid{};
    double volume{};
    std::array<double,6> face{}; // -x,+x,-y,+y,-z,+z
    // Exact horizontal water/air interface owned by this cell. A surface
    // exactly on a grid plane belongs to the lower cell, avoiding duplicates.
    double freeSurfaceArea{};
    Vec freeSurfaceCentroid{};
};
namespace wetmeasure {
struct Polygon {
    std::array<Vec,12> p{};
    unsigned n{};
};
template<class Distance>
inline Polygon clip(Polygon in,Distance distance){
    Polygon out;
    if(!in.n)return out;
    Vec a=in.p[in.n-1];double da=distance(a);
    for(unsigned i=0;i<in.n;++i){
        const Vec b=in.p[i];const double db=distance(b);
        if((da<0&&db>0)||(da>0&&db<0)){
            const double t=da/(da-db);
            out.p[out.n++]=a+(b-a)*t;
        }
        if(db>=0)out.p[out.n++]=b;
        a=b;da=db;
    }
    return out;
}
inline Polygon rectangle(Polygon p,double lx,double hx,double lz,double hz){
    p=clip(p,[&](Vec a){return a.x-lx;});
    p=clip(p,[&](Vec a){return hx-a.x;});
    p=clip(p,[&](Vec a){return a.z-lz;});
    return clip(p,[&](Vec a){return hz-a.z;});
}
// Integrate positive affine water depth over a clipped triangle.
// At equality a bed-coincident horizontal face has zero free area.
inline std::pair<double,double> depth(Polygon p,double y){
    bool positive=false;for(unsigned i=0;i<p.n;++i)positive|=p.p[i].y<y;
    if(!positive)return {};
    p=clip(p,[&](Vec a){return y-a.y;});
    double area=0,volume=0;
    for(unsigned i=1;i+1<p.n;++i){
        const Vec a=p.p[0],b=p.p[i],c=p.p[i+1];
        const double A=.5*std::abs((b.x-a.x)*(c.z-a.z)-(b.z-a.z)*(c.x-a.x));
        area+=A;volume+=A*((y-a.y)+(y-b.y)+(y-c.y))/3.;
    }
    return {area,volume};
}
inline double roofVolume(const TerrainRoof& roof,double lx,double hx,double lz,double hz,double ly,double hy){
    const auto v=roof.vertices();double result=0;
    for(const auto& face:TerrainRoof::faces){
        Polygon p;p.n=3;for(int i=0;i<3;++i)p.p[i]=v[face[i]];
        p=rectangle(p,lx,hx,lz,hz);
        result+=depth(p,hy).second-depth(p,ly).second;
    }
    return result;
}
inline double roofArea(const TerrainRoof& roof,double lx,double hx,double lz,double hz,double y){
    const auto v=roof.vertices();double result=0;
    for(const auto& face:TerrainRoof::faces){
        Polygon p;p.n=3;for(int i=0;i<3;++i)p.p[i]=v[face[i]];
        result+=depth(rectangle(p,lx,hx,lz,hz),y).first;
    }
    return result;
}
struct SurfaceMoment {
    double area{},xMoment{},zMoment{};
};
inline SurfaceMoment surfaceMoment(Polygon p,double y){
    bool positive=false;
    for(unsigned i=0;i<p.n;++i)positive|=p.p[i].y<y;
    if(!positive)return {};
    p=clip(p,[&](Vec a){return y-a.y;});
    SurfaceMoment out;
    for(unsigned i=1;i+1<p.n;++i){
        const Vec a=p.p[0],b=p.p[i],c=p.p[i+1];
        const double area=.5*std::abs((b.x-a.x)*(c.z-a.z)-(b.z-a.z)*(c.x-a.x));
        out.area+=area;
        out.xMoment+=area*(a.x+b.x+c.x)/3.;
        out.zMoment+=area*(a.z+b.z+c.z)/3.;
    }
    return out;
}
inline SurfaceMoment roofSurface(const TerrainRoof& roof,double lx,double hx,double lz,double hz,double y){
    const auto v=roof.vertices();SurfaceMoment result;
    for(const auto& face:TerrainRoof::faces){
        Polygon p;p.n=3;for(int i=0;i<3;++i)p.p[i]=v[face[i]];
        const auto part=surfaceMoment(rectangle(p,lx,hx,lz,hz),y);
        result.area+=part.area;result.xMoment+=part.xMoment;result.zMoment+=part.zMoment;
    }
    return result;
}
inline double overlap(double lo,double hi,double a,double b){
    return std::max(0.,std::min(hi,b)-std::max(lo,a));
}
inline double positiveLinear(double a,double b,double width){
    if(a<=0&&b<=0)return 0;
    if(a>=0&&b>=0)return width*(a+b)*.5;
    const double high=std::max(a,b),low=std::min(a,b);
    return .5*width*high*(high/(high-low));
}
inline bool roofValid(const TerrainRoof& r){
    for(double y:r.elevation)if(!std::isfinite(y))return false;
    return true;
}
inline bool within(double v,double lo,double hi){return v>=lo&&v<=hi;}
// Waterline ownership is intentionally half-open at a construction block:
// touching its bottom means the block is wholly above the water; touching its
// top means it is submerged up to the interface and still occludes it.
// The scale-aware tolerance matches the geometry adapter's 32-epsilon tests.
inline bool waterlineOccludesBlock(double surface,double bottom,double top){
    if(!std::isfinite(surface)||!std::isfinite(bottom)||!std::isfinite(top)||top<=bottom)
        return false;
    const double tolerance=32.*std::numeric_limits<double>::epsilon()*
        std::max({1.,std::abs(surface),std::abs(bottom),std::abs(top)});
    return surface>bottom+tolerance&&surface<=top+tolerance;
}
// Each vertical face crosses at most two linear roof segments in a tile.
// Construction boxes start at roof.high(), are mutually disjoint, and
// therefore subtract exactly without double-counting underlying terrain.
inline std::optional<double> vertical(const LabWorld& world,int axis,double at,
        double lo,double hi,double ly,double hy){
    if(hi<=lo||hy<=ly)return 0.;
    const int fixed=int(std::floor(at))+TerrainRadius;
    const int begin=int(std::floor(lo))+TerrainRadius,end=int(std::ceil(hi))+TerrainRadius-1;
    double result=0;
    for(int i=begin;i<=end;++i){
        const int x=axis==0?fixed:i,z=axis==0?i:fixed;
        const auto roof=world.roof(x,z);
        if(!roofValid(roof))return {};
        const double start=std::max(lo,double(i-TerrainRadius)),stop=std::min(hi,double(i-TerrainRadius+1));
        const double diagonal=axis==0?roof.z0+at-roof.x0:roof.x0+at-roof.z0;
        const double mid=std::clamp(diagonal,start,stop);
        const auto elevation=[&](double q){return axis==0?roof.height(at,q):roof.height(q,at);};
        for(auto segment:std::array<std::pair<double,double>,2>{{{start,mid},{mid,stop}}}){
            const double width=segment.second-segment.first;
            if(width<=0)continue;
            const double a=elevation(segment.first),b=elevation(segment.second);
            result+=positiveLinear(hy-a,hy-b,width)-positiveLinear(ly-a,ly-b,width);
        }
        const int n=world.blocks[z*GridSide+x];if(n<0||n>MaxStack)return {};
        if(n){
            const auto box=world.blockBox(x,z);const int other=axis==0?2:0;
            if(within(at,box.lo[axis],box.hi[axis]))
                result-=overlap(start,stop,box.lo[other],box.hi[other])*overlap(ly,hy,box.lo.y,box.hi.y);
        }
    }
    return result;
}
}
inline WetMeasure measureWetBox(const LabWorld& world,const WetFootprint& wet,const Box& cell,bool includeFaces=true){
    using namespace wetmeasure;
    WetMeasure out;
    if(!finite(cell.lo)||!finite(cell.hi)||!LabWorld::interior(cell.lo)||!LabWorld::interior(cell.hi)||
       !std::isfinite(wet.minX)||!std::isfinite(wet.maxX)||!std::isfinite(wet.minZ)||!std::isfinite(wet.maxZ)||
       !std::isfinite(wet.surface)||wet.minX>=wet.maxX||wet.minZ>=wet.maxZ)return out;
    const Vec size=cell.hi-cell.lo;
    if(!finite(size)||size.x<=0||size.y<=0||size.z<=0)return out;
    const double capacity=size.x*size.y*size.z;
    if(!std::isfinite(capacity)||capacity<=0)return out;
    const double lx=std::max(cell.lo.x,wet.minX),hx=std::min(cell.hi.x,wet.maxX);
    const double lz=std::max(cell.lo.z,wet.minZ),hz=std::min(cell.hi.z,wet.maxZ);
    const double ly=cell.lo.y,hy=std::min(cell.hi.y,wet.surface);
    // Half-open vertical ownership: the cell immediately below a grid-aligned
    // surface owns it. A cell above the surface never duplicates the interface.
    const bool ownsFreeSurface=includeFaces&&wet.surface>ly&&wet.surface<=cell.hi.y;
    double freeSurfaceXMoment=0.,freeSurfaceZMoment=0.;
    // Even a zero-volume neighbor has the same geometric trace on a
    // shared footprint/surface boundary. BC ownership is separate.
    if(hx>lx&&hz>lz){
    const int x0=int(std::floor(lx))+TerrainRadius,x1=int(std::ceil(hx))+TerrainRadius-1;
    const int z0=int(std::floor(lz))+TerrainRadius,z1=int(std::ceil(hz))+TerrainRadius-1;
    for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x){
        const auto roof=world.roof(x,z);if(!roofValid(roof))return {};
        const double a=std::max(lx,roof.x0),b=std::min(hx,roof.x0+1);
        const double c=std::max(lz,roof.z0),d=std::min(hz,roof.z0+1);
        if(hy>ly)out.volume+=roofVolume(roof,a,b,c,d,ly,hy);
        if(ownsFreeSurface){
            const auto surface=roofSurface(roof,a,b,c,d,wet.surface);
            out.freeSurfaceArea+=surface.area;
            freeSurfaceXMoment+=surface.xMoment;
            freeSurfaceZMoment+=surface.zMoment;
        }
        if(includeFaces)for(int side=0;side<2;++side){
            const double y=side?cell.hi.y:cell.lo.y;
            if(y<=wet.surface)out.face[2+side]+=roofArea(roof,a,b,c,d,y);
        }
        const int n=world.blocks[z*GridSide+x];if(n<0||n>MaxStack)return {};
        if(n){
            const auto box=world.blockBox(x,z);
            const double area=overlap(a,b,box.lo.x,box.hi.x)*overlap(c,d,box.lo.z,box.hi.z);
            out.volume-=area*overlap(ly,hy,box.lo.y,box.hi.y);
            if(ownsFreeSurface&&area>0.&&waterlineOccludesBlock(wet.surface,box.lo.y,box.hi.y)){
                const auto blocked=roofSurface(roof,std::max(a,box.lo.x),std::min(b,box.hi.x),
                    std::max(c,box.lo.z),std::min(d,box.hi.z),wet.surface);
                out.freeSurfaceArea-=blocked.area;
                freeSurfaceXMoment-=blocked.xMoment;
                freeSurfaceZMoment-=blocked.zMoment;
            }
            if(includeFaces)for(int side=0;side<2;++side){
                const double y=side?cell.hi.y:cell.lo.y;
                if(y<=wet.surface&&within(y,box.lo.y,box.hi.y)&&area>0)
                    out.face[2+side]-=roofArea(roof,std::max(a,box.lo.x),std::min(b,box.hi.x),
                        std::max(c,box.lo.z),std::min(d,box.hi.z),y);
            }
        }
    }
    }
    if(includeFaces)for(int axis:{0,2})for(int side=0;side<2;++side){
        const double at=side?cell.hi[axis]:cell.lo[axis];
        if(!within(at,axis==0?wet.minX:wet.minZ,axis==0?wet.maxX:wet.maxZ))continue;
        const auto area=vertical(world,axis,at,axis==0?lz:lx,axis==0?hz:hx,ly,hy);
        if(!area)return {};
        out.face[axis*2+side]=*area;
    }
    const auto bounded=[](double& value,double max){
        if(!std::isfinite(value)||!std::isfinite(max)||value < -1e-10*max||value>max*(1+1e-10))return false;
        value=std::clamp(value,0.,max);return true;
    };
    if(!bounded(out.volume,capacity))return {};
    if(includeFaces){
        for(int a=0;a<3;++a)for(int side=0;side<2;++side)
            if(!bounded(out.face[a*2+side],size[(a+1)%3]*size[(a+2)%3]))return {};
        const double surfaceLimit=std::max(0.,hx-lx)*std::max(0.,hz-lz);
        if(!bounded(out.freeSurfaceArea,surfaceLimit)||
           !std::isfinite(freeSurfaceXMoment)||!std::isfinite(freeSurfaceZMoment))return {};
        const double surfaceTolerance=1e-10*surfaceLimit+
            64.*std::numeric_limits<double>::epsilon()*std::max(1.,surfaceLimit);
        if(out.freeSurfaceArea>surfaceTolerance){
            out.freeSurfaceCentroid={freeSurfaceXMoment/out.freeSurfaceArea,wet.surface,
                                     freeSurfaceZMoment/out.freeSurfaceArea};
            const double centroidTolerance=1e-9*std::max({1.,std::abs(lx),std::abs(hx),
                std::abs(lz),std::abs(hz)});
            if(!finite(out.freeSurfaceCentroid)||out.freeSurfaceCentroid.x<lx-centroidTolerance||
               out.freeSurfaceCentroid.x>hx+centroidTolerance||
               out.freeSurfaceCentroid.z<lz-centroidTolerance||
               out.freeSurfaceCentroid.z>hz+centroidTolerance)return {};
        }else{
            out.freeSurfaceArea=0.;
            out.freeSurfaceCentroid={};
        }
    }
    out.valid=true;return out;
}
inline WetMeasure measureWetBoxVolume(const LabWorld& world,const WetFootprint& wet,const Box& cell){
    return measureWetBox(world,wet,cell,false);
}
struct WetGridGeometry {
    bool valid{};
    std::array<WetMeasure,leviathan::LocalWater::Count> cells{};
};
inline WetGridGeometry measureWetGrid(const LabWorld& world,const WetFootprint& wet,
        const leviathan::LocalWater& water,Vec worldOffset){
    using W=leviathan::LocalWater;
    WetGridGeometry out;
    const double h=water.cellSize;const Vec origin=water.origin+worldOffset;
    if(!finite(origin)||!std::isfinite(h)||h<=0)return out;
    for(int z=0;z<W::Side;++z)for(int y=0;y<W::Side;++y)for(int x=0;x<W::Side;++x){
        const Box b{origin+Vec{x*h,y*h,z*h},origin+Vec{(x+1)*h,(y+1)*h,(z+1)*h}};
        auto& m=out.cells[W::index(x,y,z)];m=measureWetBox(world,wet,b);
        if(!m.valid)return {};
    }
    out.valid=true;return out;
}
}

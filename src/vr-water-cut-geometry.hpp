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
    Vec volumeMoment{}; // world-space integral of position over the wet volume
    std::array<double,6> face{}; // -x,+x,-y,+y,-z,+z
    std::array<Vec,6> faceMoment{}; // populated when includeFaceMoments=true; world-space first moments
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
// Integrate the exact first moments of the wet prism between a piecewise-
// linear roof and horizontal plane y. The clipped polygon is triangulated;
// barycentric polynomial integrals give exact volume and x/y/z moments.
struct DepthIntegral {
    double area{},volume{};
    Vec volumeMoment{};
};
inline DepthIntegral depth(Polygon p,double y,bool includeMoment=true){
    bool positive=false;
    for(unsigned i=0;i<p.n;++i)positive|=p.p[i].y<y;
    if(!positive)return {};
    p=clip(p,[&](Vec a){return y-a.y;});
    DepthIntegral out;
    for(unsigned i=1;i+1<p.n;++i){
        const Vec a=p.p[0],b=p.p[i],c=p.p[i+1];
        const double area=.5*std::abs((b.x-a.x)*(c.z-a.z)-(b.z-a.z)*(c.x-a.x));
        const double da=y-a.y,db=y-b.y,dc=y-c.y,sum=da+db+dc;
        const double volume=area*sum/3.;
        out.area+=area;
        out.volume+=volume;
        if(includeMoment){
            // Accumulate horizontal moments relative to each clipped triangle
            // instead of subtracting nearly equal world-coordinate terms.
            const double xReference=(a.x+b.x+c.x)/3.;
            const double zReference=(a.z+b.z+c.z)/3.;
            out.volumeMoment.x+=xReference*volume+
                area/12.*((a.x-xReference)*da+(b.x-xReference)*db+(c.x-xReference)*dc);
            out.volumeMoment.z+=zReference*volume+
                area/12.*((a.z-zReference)*da+(b.z-zReference)*db+(c.z-zReference)*dc);
            // Integral_y = y*depth - depth^2/2. This avoids subtracting
            // area*y^2 and the nearly equal bed-square term for thin water.
            const double depthSquare=da*da+db*db+dc*dc+da*db+db*dc+dc*da;
            out.volumeMoment.y+=y*volume-area/12.*depthSquare;
        }
    }
    return out;
}
inline DepthIntegral layer(Polygon p,double ly,double hy,bool includeMoment=true){
    if(!(hy>ly)||!p.n)return {};
    DepthIntegral out;
    bool hasBelowOrEqual=false,hasAbove=false;
    for(unsigned i=0;i<p.n;++i){
        hasBelowOrEqual=hasBelowOrEqual||p.p[i].y<=ly;
        hasAbove=hasAbove||p.p[i].y>ly;
    }
    // Where the bed is at/below the lower plane, the complete slab has
    // constant height. Integrate it directly instead of subtracting two
    // nearly equal depth volumes.
    if(hasBelowOrEqual){
        const Polygon below=clip(p,[&](Vec a){return ly-a.y;});
        const double slab=hy-ly;
        for(unsigned i=1;i+1<below.n;++i){
            const Vec a=below.p[0],b=below.p[i],c=below.p[i+1];
            const double area=.5*std::abs((b.x-a.x)*(c.z-a.z)-(b.z-a.z)*(c.x-a.x));
            const double volume=area*slab;
            out.volume+=volume;
            if(includeMoment){
                out.volumeMoment.x+=((a.x+b.x+c.x)/3.)*volume;
                out.volumeMoment.y+=((ly+hy)*.5)*volume;
                out.volumeMoment.z+=((a.z+b.z+c.z)/3.)*volume;
            }
        }
    }
    // The remaining region has ly < bed < hy. Its depth is already bounded
    // by the thin slab, so the barycentric depth integral is well-conditioned.
    // Skip it when all bed vertices equal ly, avoiding duplicate full slabs.
    if(hasAbove){
        Polygon partial=clip(p,[&](Vec a){return a.y-ly;});
        partial=clip(partial,[&](Vec a){return hy-a.y;});
        const auto part=depth(partial,hy,includeMoment);
        out.volume+=part.volume;
        if(includeMoment)out.volumeMoment+=part.volumeMoment;
    }
    return out;
}
struct VolumeMoment {
    double volume{};
    Vec firstMoment{};
};
inline VolumeMoment roofVolume(const TerrainRoof& roof,double lx,double hx,double lz,double hz,double ly,double hy,
                               bool includeMoment=true){
    const auto v=roof.vertices();VolumeMoment result;
    for(const auto& face:TerrainRoof::faces){
        Polygon p;p.n=3;for(int i=0;i<3;++i)p.p[i]=v[face[i]];
        p=rectangle(p,lx,hx,lz,hz);
        const auto measure=layer(p,ly,hy,includeMoment);
        result.volume+=measure.volume;
        if(includeMoment)result.firstMoment+=measure.volumeMoment;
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
inline double roofArea(const TerrainRoof& roof,double lx,double hx,double lz,double hz,double y){
    const auto v=roof.vertices();double result=0.;
    for(const auto& face:TerrainRoof::faces){
        Polygon p;p.n=3;for(int i=0;i<3;++i)p.p[i]=v[face[i]];
        result+=depth(rectangle(p,lx,hx,lz,hz),y,false).area;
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
    return surface>bottom&&surface<=top;
}
struct LinearBedMoment {
    double area{},qMoment{},yMoment{};
};
// Exact area and first moments of the positive strip between a linear bed
// b(q) and horizontal plane y over [q0,q1].
inline LinearBedMoment positiveBedStrip(double q0,double q1,double b0,double b1,double y){
    if(!(q1>q0))return {};
    const bool first=b0<y,last=b1<y;
    if(!first&&!last)return {};
    const double bedDelta=b1-b0,width0=q1-q0;
    double t0=0.,t1=1.;
    if(first!=last){
        if(bedDelta==0.)return {};
        const double crossing=std::clamp((y-b0)/bedDelta,0.,1.);
        if(first)t1=crossing;else t0=crossing;
    }
    const double a=q0+width0*t0,b=q0+width0*t1;
    const double ba=b0+bedDelta*t0,bb=b0+bedDelta*t1,width=b-a;
    if(!(width>0.))return {};
    const double da=y-ba,db=y-bb,delta=db-da;
    LinearBedMoment out;
    out.area=width*(da+db)*.5;
    out.qMoment=width*(a*da+(a*delta+width*da)*.5+width*delta/3.);
    out.yMoment=.5*width*(y*y-(ba*ba+ba*bb+bb*bb)/3.);
    return out;
}
inline LinearBedMoment positiveBedStripLayer(double q0,double q1,double b0,double b1,
        double ly,double hy,bool includeMoments=true){
    if(!(q1>q0)||!(hy>ly))return {};
    const double width=q1-q0,bedDelta=b1-b0;
    std::array<double,4> cuts{0.,1.,0.,0.};unsigned count=2;
    if(bedDelta!=0.){
        const double atLower=(ly-b0)/bedDelta,atUpper=(hy-b0)/bedDelta;
        if(atLower>0.&&atLower<1.)cuts[count++]=atLower;
        if(atUpper>0.&&atUpper<1.)cuts[count++]=atUpper;
    }
    std::sort(cuts.begin(),cuts.begin()+count);
    LinearBedMoment out;
    for(unsigned i=0;i+1<count;++i){
        const double t0=cuts[i],t1=cuts[i+1];
        if(!(t1>t0))continue;
        const double qa=q0+width*t0,qb=q0+width*t1,segmentWidth=qb-qa;
        const double ba=b0+bedDelta*t0,bb=b0+bedDelta*t1;
        const double middle=(ba+bb)*.5;
        if(middle<=ly){
            const double slab=hy-ly,area=segmentWidth*slab;
            out.area+=area;
            if(includeMoments){
                out.qMoment+=area*(qa+qb)*.5;
                out.yMoment+=area*(hy+ly)*.5;
            }
        }else if(middle<hy){
            const double d0=hy-ba,d1=hy-bb,dd=d1-d0,dq=qb-qa;
            const double area=segmentWidth*(d0+d1)*.5;
            out.area+=area;
            if(includeMoments){
                out.qMoment+=segmentWidth*(qa*d0+.5*(qa*dd+dq*d0)+dq*dd/3.);
                const double h0=hy+ba,h1=hy+bb,dh=h1-h0;
                out.yMoment+=.5*segmentWidth*(d0*h0+.5*(d0*dh+dd*h0)+dd*dh/3.);
            }
        }
    }
    return out;
}
struct FaceMeasure {
    double area{};
    Vec firstMoment{};
};
// Each vertical face crosses at most two linear roof segments in a tile.
// Integrate the clipped face exactly, including its world-space first moment.
inline std::optional<FaceMeasure> vertical(const LabWorld& world,int axis,double at,
        double lo,double hi,double ly,double hy,bool includeMoments=true){
    if(hi<=lo||hy<=ly)return FaceMeasure{};
    const int fixed=int(std::floor(at))+TerrainRadius;
    const int begin=int(std::floor(lo))+TerrainRadius,end=int(std::ceil(hi))+TerrainRadius-1;
    double area=0.,qMoment=0.,yMoment=0.;
    for(int i=begin;i<=end;++i){
        const int x=axis==0?fixed:i,z=axis==0?i:fixed;
        const auto roof=world.roof(x,z);
        if(!roofValid(roof))return {};
        const double start=std::max(lo,double(i-TerrainRadius)),stop=std::min(hi,double(i-TerrainRadius+1));
        const double diagonal=axis==0?roof.z0+at-roof.x0:roof.x0+at-roof.z0;
        const double mid=std::clamp(diagonal,start,stop);
        const auto elevation=[&](double q){return axis==0?roof.height(at,q):roof.height(q,at);};
        for(auto segment:std::array<std::pair<double,double>,2>{{{start,mid},{mid,stop}}}){
            if(segment.second<=segment.first)continue;
            const double a=elevation(segment.first),b=elevation(segment.second);
            const auto strip=positiveBedStripLayer(segment.first,segment.second,a,b,ly,hy,includeMoments);
            area+=strip.area;
            if(includeMoments){qMoment+=strip.qMoment;yMoment+=strip.yMoment;}
        }
        const int n=world.blocks[z*GridSide+x];if(n<0||n>MaxStack)return {};
        if(n){
            const auto box=world.blockBox(x,z);const int other=axis==0?2:0;
            if(within(at,box.lo[axis],box.hi[axis])){
                const double q0=std::max(start,box.lo[other]),q1=std::min(stop,box.hi[other]);
                const double y0=std::max(ly,box.lo.y),y1=std::min(hy,box.hi.y);
                const double removed=overlap(q0,q1,q0,q1)*overlap(y0,y1,y0,y1);
                if(removed>0.){
                    area-=removed;
                    if(includeMoments){
                        qMoment-=removed*(q0+q1)*.5;
                        yMoment-=removed*(y0+y1)*.5;
                    }
                }
            }
        }
    }
    FaceMeasure out;out.area=area;
    if(includeMoments)
        out.firstMoment=axis==0?Vec{at*area,yMoment,qMoment}:Vec{qMoment,yMoment,at*area};
    return out;
}
}
inline WetMeasure measureWetBox(const LabWorld& world,const WetFootprint& wet,const Box& cell,
                                bool includeFaces=true,bool includeVolumeMoment=true,
                                bool includeFreeSurface=true,bool includeFaceMoments=true){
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
    // Canonical water-lattice coordinates make an aligned surface exactly
    // equal to the owning grid plane. Preserve every representable positive
    // layer; no geometric epsilon is allowed to erase it.
    const bool ownsFreeSurface=includeFaces&&includeFreeSurface&&
        wet.surface>ly&&wet.surface<=cell.hi.y;
    double freeSurfaceXMoment=0.,freeSurfaceZMoment=0.;
    // Even a zero-volume neighbor has the same geometric trace on a
    // shared footprint/surface boundary. BC ownership is separate.
    if(hx>lx&&hz>lz){
    const int x0=int(std::floor(lx))+TerrainRadius,x1=int(std::ceil(hx))+TerrainRadius-1;
    const int z0=int(std::floor(lz))+TerrainRadius,z1=int(std::ceil(hz))+TerrainRadius-1;
    // A box fully contained in one construction block has exactly zero fluid
    // volume. Detect that geometric case before integrating, avoiding a
    // positive roundoff residue from subtracting identical full-box volumes.
    bool fullyOccluded=false;
    for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x){
        const int n=world.blocks[z*GridSide+x];if(n<0||n>MaxStack)return {};
        if(n){
            const auto block=world.blockBox(x,z);
            if(block.lo.x<=cell.lo.x&&block.hi.x>=cell.hi.x&&
               block.lo.y<=cell.lo.y&&block.hi.y>=cell.hi.y&&
               block.lo.z<=cell.lo.z&&block.hi.z>=cell.hi.z)fullyOccluded=true;
        }
    }
    if(fullyOccluded){out.valid=true;return out;}
    for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x){
        const int n=world.blocks[z*GridSide+x];if(n<0||n>MaxStack)return {};
        const Box block=n?world.blockBox(x,z):Box{};
        const auto roof=world.roof(x,z);if(!roofValid(roof))return {};
        const double a=std::max(lx,roof.x0),b=std::min(hx,roof.x0+1);
        const double c=std::max(lz,roof.z0),d=std::min(hz,roof.z0+1);
        if(hy>ly&&!fullyOccluded){
            const auto addVolume=[&](double xa,double xb,double za,double zb,double lower){
                if(xb<=xa||zb<=za||hy<=lower)return;
                const auto part=roofVolume(roof,xa,xb,za,zb,lower,hy,includeVolumeMoment);
                out.volume+=part.volume;
                if(includeVolumeMoment)out.volumeMoment+=part.firstMoment;
            };
            if(!n)addVolume(a,b,c,d,ly);
            else{
                const double bx0=std::max(a,block.lo.x),bx1=std::min(b,block.hi.x);
                const double bz0=std::max(c,block.lo.z),bz1=std::min(d,block.hi.z);
                if(bx1<=bx0||bz1<=bz0)addVolume(a,b,c,d,ly);
                else{
                    // Integrate the complement of the block footprint at the
                    // original lower plane, then integrate only above the
                    // block top inside the footprint. No large-volume
                    // subtraction is used, so thin positive remainders survive.
                    addVolume(a,bx0,c,d,ly);
                    addVolume(bx1,b,c,d,ly);
                    addVolume(bx0,bx1,c,bz0,ly);
                    addVolume(bx0,bx1,bz1,d,ly);
                    addVolume(bx0,bx1,bz0,bz1,std::max(ly,block.hi.y));
                }
            }
        }
        if(ownsFreeSurface){
            const auto surface=roofSurface(roof,a,b,c,d,wet.surface);
            out.freeSurfaceArea+=surface.area;
            freeSurfaceXMoment+=surface.xMoment;
            freeSurfaceZMoment+=surface.zMoment;
        }
        if(includeFaces)for(int side=0;side<2;++side){
            const double y=side?cell.hi.y:cell.lo.y;
            if(y<=wet.surface){
                if(includeFaceMoments){
                    const auto patch=roofSurface(roof,a,b,c,d,y);
                    out.face[2+side]+=patch.area;
                    out.faceMoment[2+side]+=Vec{patch.xMoment,y*patch.area,patch.zMoment};
                }else out.face[2+side]+=roofArea(roof,a,b,c,d,y);
            }
        }
        if(n){
            const double area=overlap(a,b,block.lo.x,block.hi.x)*overlap(c,d,block.lo.z,block.hi.z);
            if(ownsFreeSurface&&area>0.&&waterlineOccludesBlock(wet.surface,block.lo.y,block.hi.y)){
                const auto blocked=roofSurface(roof,std::max(a,block.lo.x),std::min(b,block.hi.x),
                    std::max(c,block.lo.z),std::min(d,block.hi.z),wet.surface);
                out.freeSurfaceArea-=blocked.area;
                freeSurfaceXMoment-=blocked.xMoment;
                freeSurfaceZMoment-=blocked.zMoment;
            }
            if(includeFaces)for(int side=0;side<2;++side){
                const double y=side?cell.hi.y:cell.lo.y;
                if(y<=wet.surface&&within(y,block.lo.y,block.hi.y)&&area>0){
                    if(includeFaceMoments){
                        const auto blocked=roofSurface(roof,std::max(a,block.lo.x),std::min(b,block.hi.x),
                            std::max(c,block.lo.z),std::min(d,block.hi.z),y);
                        out.face[2+side]-=blocked.area;
                        out.faceMoment[2+side]+=Vec{blocked.xMoment,y*blocked.area,blocked.zMoment}*(-1.);
                    }else out.face[2+side]-=roofArea(roof,std::max(a,block.lo.x),std::min(b,block.hi.x),
                        std::max(c,block.lo.z),std::min(d,block.hi.z),y);
                }
            }
        }
    }
    }
    if(includeFaces)for(int axis:{0,2})for(int side=0;side<2;++side){
        const double at=side?cell.hi[axis]:cell.lo[axis];
        if(!within(at,axis==0?wet.minX:wet.minZ,axis==0?wet.maxX:wet.maxZ))continue;
        const auto patch=vertical(world,axis,at,axis==0?lz:lx,axis==0?hz:hx,ly,hy,includeFaceMoments);
        if(!patch)return {};
        out.face[axis*2+side]=patch->area;
        out.faceMoment[axis*2+side]=patch->firstMoment;
    }
    const auto bounded=[](double& value,double max){
        if(!std::isfinite(value)||!std::isfinite(max)||value < -1e-10*max||value>max*(1+1e-10))return false;
        value=std::clamp(value,0.,max);return true;
    };
    if(!bounded(out.volume,capacity))return {};
    if(includeVolumeMoment){
        if(out.volume<=0.)out.volumeMoment={};
        else{
            if(!finite(out.volumeMoment))return {};
            if(out.volume>0.){
                const Vec centroid=out.volumeMoment*(1./out.volume);
                const double centroidTolerance=1e-9*std::max({1.,std::abs(cell.lo.x),std::abs(cell.hi.x),
                    std::abs(cell.lo.y),std::abs(cell.hi.y),std::abs(cell.lo.z),std::abs(cell.hi.z)});
                if(!finite(centroid)||centroid.x<cell.lo.x-centroidTolerance||centroid.x>cell.hi.x+centroidTolerance||
                   centroid.y<cell.lo.y-centroidTolerance||centroid.y>cell.hi.y+centroidTolerance||
                   centroid.z<cell.lo.z-centroidTolerance||centroid.z>cell.hi.z+centroidTolerance)return {};
            }
        }
    }
    if(includeFaces){
        for(int a=0;a<3;++a)for(int side=0;side<2;++side){
            const int k=a*2+side;
            const double maxArea=size[(a+1)%3]*size[(a+2)%3];
            if(!bounded(out.face[k],maxArea))return {};
            if(!includeFaceMoments)out.faceMoment[k]={};
            else if(out.face[k]<=0.)out.faceMoment[k]={};
            else{
                if(!finite(out.faceMoment[k]))return {};
                if(out.face[k]>64.*std::numeric_limits<double>::epsilon()*maxArea){
                    const Vec centroid=out.faceMoment[k]*(1./out.face[k]);
                    const double plane=side?cell.hi[a]:cell.lo[a];
                    const double centroidTolerance=1e-9*std::max({1.,std::abs(cell.lo.x),std::abs(cell.hi.x),
                        std::abs(cell.lo.y),std::abs(cell.hi.y),std::abs(cell.lo.z),std::abs(cell.hi.z)});
                    if(!finite(centroid)||std::abs(centroid[a]-plane)>centroidTolerance)return {};
                    for(int b=0;b<3;++b)if(b!=a&&
                        (centroid[b]<cell.lo[b]-centroidTolerance||centroid[b]>cell.hi[b]+centroidTolerance))return {};
                }
            }
        }
        if(includeFreeSurface){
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
    }
    out.valid=true;return out;
}
inline WetMeasure measureWetBoxVolume(const LabWorld& world,const WetFootprint& wet,const Box& cell){
    return measureWetBox(world,wet,cell,false,true,false,false);
}
struct WetGridGeometry {
    bool valid{};
    std::array<WetMeasure,leviathan::LocalWater::Count> cells{};
};
inline WetGridGeometry measureWetGrid(const LabWorld& world,const WetFootprint& wet,
        const leviathan::LocalWater& water,Vec worldOffset){
    using W=leviathan::LocalWater;
    WetGridGeometry out;
    const double h=water.cellSize;
    if(!finite(water.origin)||!finite(worldOffset)||!std::isfinite(h)||h<=0)return out;
    const Vec origin=waterLatticePoint(water.origin,worldOffset,0.,0.,0.,h);
    const Vec end=waterLatticePoint(water.origin,worldOffset,W::Side,W::Side,W::Side,h);
    if(!finite(origin)||!finite(end))return out;
    for(int a=0;a<3;++a)if(end[a]<=origin[a])return out;
    for(int z=0;z<W::Side;++z)for(int y=0;y<W::Side;++y)for(int x=0;x<W::Side;++x){
        const Box b{waterLatticePoint(water.origin,worldOffset,x,y,z,h),
                    waterLatticePoint(water.origin,worldOffset,x+1.,y+1.,z+1.,h)};
        auto& m=out.cells[W::index(x,y,z)];m=measureWetBox(world,wet,b,true,false,true,false);
        if(!m.valid)return {};
    }
    out.valid=true;return out;
}
}

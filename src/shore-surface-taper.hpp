#pragma once

#include "shore-waterline.hpp"
#include "terrain-profile.hpp"

namespace shore_surface {
inline constexpr double ClipY=shore_waterline::SeaY-.014;
inline constexpr int Hops=12;
inline constexpr std::array<Cell,4> Corners{{{0,0,0},{1,0,0},{1,0,1},{0,0,1}}};

// Exact clipped-roof depth is interpolated on the existing triangles.
// At the connected bank lip only, strengthen the visual shallow signal;
// at a deep shared corner both original averaged values are preserved.
inline float featherBank(double roofHeight){
    const double depth=std::clamp(shore_waterline::SeaY-roofHeight,0.,.32);
    const double t=depth/.32;
    return float(1.-t*t*(3.-2.*t));
}

struct Column {
    // A natural bank profile partly occupying the sea voxel layer, or an actual full,
    // exposed surface-water column. A blocked or edited column has neither.
    std::optional<TerrainRoof> bank;
    bool water=false;
};

inline bool taperBank(const TerrainRoof& roof){
    // Terrain marks the whole y=WaterCell voxel solid as soon as its
    // highest roof corner enters *any* of that voxel. The visible surface
    // at SeaY is a full unit above that threshold. A fully submerged roof
    // within that final occupied cell therefore still needs a visual top.
    return roof.high()>shore_waterline::WaterCell&&roof.low()<ClipY&&roof.low()>=shore_waterline::SeaY-2.;
}

// Decide whether the distant tile can retain its exact natural bed and a
// separate sea plane. Unknown roofs and authored terrain are strict vetoes.
template<class Roof,class Surface>
bool coastalProxyTile(bool authored,const Roof& roofAt,const Surface& surfaceAt){
    if(authored)return false;
    bool sea=false,bank=false;
    for(int z=0;z<32;++z)for(int x=0;x<32;++x){
        const auto* roof=roofAt(x,z);
        if(!roof)return false;
        sea|=surfaceAt(x,z).water;
        bank|=roof->high()>=shore_waterline::WaterCell;
    }
    return sea&&bank;
}

struct Node {
    Cell cell;
    unsigned side{};
    bool operator==(const Node&) const =default;
};
inline constexpr double edgeLow(const TerrainRoof& roof,int a,int b){
    return std::min(roof.elevation[a],roof.elevation[b]);
}

struct Polygon {
    std::array<Vec,4> points{};
    int count{};
};

// A fixed-size graph walk across the actual water-clipped roof triangles.
// Only shared wet edge segments (not point contacts or high corners) pass.
template<class Sample>
bool connected(Node start,const Sample& sample){
    // At most two triangles per cell of a Manhattan-radius diamond.
    // Track visited nodes in a tiny fixed grid, without allocating or
    // doing a linear duplicate search as the bounded frontier expands.
    constexpr int Width=2*Hops+1;
    struct Pending{Node node;int hops;};
    std::array<Pending,2*(1+2*Hops*(Hops+1))> queue{};
    std::array<bool,2*Width*Width> seen{};
    const auto key=[&](Node n){
        return std::size_t(((n.cell.z-start.cell.z+Hops)*Width+(n.cell.x-start.cell.x+Hops))*2+n.side);
    };
    std::size_t count=1;
    queue[0]={start,0};seen[key(start)]=true;
    for(std::size_t i=0;i<count;++i){
        const auto [current,hops]=queue[i];
        const auto col=sample(current.cell);
        if(!col.bank)continue;
        const auto& face=TerrainRoof::faces[current.side];
        for(int k=0;k<3;++k){
            const int a=face[k],b=face[(k+1)%3];
            if(edgeLow(*col.bank,a,b)>=ClipY)continue;
            const auto pa=Corners[a],pb=Corners[b];
            const Cell offset{pa.x==pb.x?(pa.x?1:-1):0,0,pa.z==pb.z?(pa.z?1:-1):0};
            const Cell neighbor=current.cell+offset;
            const auto next=sample(neighbor);
            if(next.water)return true;
            if(!next.bank||hops==Hops)continue;
            for(unsigned f=0;f<TerrainRoof::faces.size();++f){
                const auto& n=TerrainRoof::faces[f];
                const Node link{neighbor,f};
                if(link==current)continue;
                for(unsigned edge=0;edge<n.size();++edge){
                    int c=n[edge],d=n[(edge+1)%n.size()];
                    if(pa==Corners[d]+offset&&pb==Corners[c]+offset)std::swap(c,d);
                    if(pa!=Corners[c]+offset||pb!=Corners[d]+offset)continue;
                    // Heights on both banks must agree up to the worse
                    // height at each endpoint. No spill over discontinuities.
                    if(std::min(std::max(col.bank->elevation[a],next.bank->elevation[c]),
                        std::max(col.bank->elevation[b],next.bank->elevation[d]))>=ClipY)continue;
                    auto& visited=seen[key(link)];
                    if(!visited){visited=true;queue[count++]={link,hops+1};}
                }
            }
        }
    }
    return false;
}

// A full-water voxel against a sloping natural bank otherwise emits a
// vertical water-colored face wherever the rounded roof leaves a gap in
// the neighboring solid voxel. This is an internal media boundary, not
// an air pocket. Mark only connected, geometrically shared bed edges.
inline constexpr float InternalSideTag=-64.f;
template<class Sample,class Edited,class FullWater>
bool internalSide(Cell water,int side,const TerrainRoof& here,const TerrainRoof& there,
                  const Sample& surface,const Edited& edited,const FullWater& full){
    if(side<0||side>=6||side==2||side==3||
       water.y<shore_waterline::WaterCell-7||water.y>shore_waterline::WaterCell)return false;
    const Cell next=water+Sides[side];
    constexpr double seamTolerance=.003;
    double low=100.;
    for(int t:{0,1}){
        const int axis=side/2;
        Vec p{};p[axis]=side%2;p[2-axis]=t;
        const double a=here.height(p.x,p.z);
        p[axis]=1.-p[axis];
        const double b=there.height(p.x,p.z);
        if(!std::isfinite(a)||!std::isfinite(b)||std::abs(a-b)>seamTolerance)return false;
        low=std::min(low,std::max(a,b));
    }
    if(low>=double(water.y)+1.-.008)return false;
    for(int y=water.y;y<=shore_waterline::WaterCell;++y){
        const Cell a{water.x,y,water.z},b{next.x,y,next.z};
        if(edited(a)||edited(b)||!full(a))return false;
        // Air or a foreign body above an exposed roof isn't a supported
        // sideways extension of the water. The final optical cap is below.
        if(y<shore_waterline::WaterCell&&double(y)>=there.high()&&!full(b))return false;
    }
    Cell from=water,to=next;
    from.y=to.y=shore_waterline::WaterCell;
    if(!surface(from).water)return false;
    const auto neighbor=surface(to);
    if(neighbor.water)return true;
    if(!neighbor.bank||low>=ClipY)return false;
    const unsigned triangle=side==1||side==4?0u:1u;
    return connected({to,triangle},surface);
}

// Exact same shared diagonal as TerrainRoof/roofTop. Emit only the portion
// beneath the natural roof's sea contour; the resulting points themselves
// are on the actual plane of the adjacent water surface.
inline Polygon clip(const TerrainRoof& roof,unsigned side){
    Polygon result;
    const auto& face=TerrainRoof::faces[side];
    const auto vertices=roof.vertices();
    for(int k=0;k<3;++k){
        const int a=face[k],b=face[(k+1)%3];
        const auto p=vertices[a],q=vertices[b];
        if(p.y<ClipY)result.points[result.count++]={p.x,shore_waterline::SeaY,p.z};
        if((p.y<ClipY)!=(q.y<ClipY)){
            const Vec lo=p.y<q.y?p:q,hi=p.y<q.y?q:p;
            Vec edge=lo+(hi-lo)*((ClipY-lo.y)/(hi.y-lo.y));
            edge.y=shore_waterline::SeaY;
            result.points[result.count++]=edge;
        }
    }
    return result;
}

inline double weightedCorner(double x,double z,std::array<float,4> knots){
    const auto [a,b,c,d]=knots;
    return x>=z?a+(b-a)*x+(c-b)*z:a+(c-d)*x+(d-a)*z;
}
}

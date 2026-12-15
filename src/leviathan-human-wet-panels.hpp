#pragma once
#include "leviathan-quest-swim.hpp"

namespace leviathan {
// Geometric quadrature of the existing articulated proxy, not a sealed
// anatomical skin: overlapping part surfaces are counted independently.
// No drag coefficients, skin layer, fluid loads, or pose advancement here.
struct HumanWetPanel {
    Vec localOffset{},localNormal{};
    double area{}; // actual clipped facet area, for surface geometry
    double normalArea{}; // magnitude of summed oriented area, for normal quadrature
};
struct HumanWetPanels {
    std::array<HumanWetPanel,128> panels{};
    size_t count{};
    double wetArea{},meshArea{};
    // Integral of n*dA for all clipped facets, expressed in body axes.
    Vec wetAreaVector{};
    // One-sided projected facet area for +X,+Y,+Z flow, before binning.
    Vec projectedAxisArea{};
};
namespace human_panel_detail {
struct Polygon {std::array<Vec,10> vertices{};size_t count{};};
inline bool clip(Polygon& poly,Vec normal,double bound){
    Polygon next;
    if(!poly.count)return true;
    auto add=[&](Vec p){
        if(next.count==next.vertices.size()||!finite(p))return false;
        next.vertices[next.count++]=p;return true;
    };
    for(size_t i=0;i<poly.count;++i){
        const Vec a=poly.vertices[i],b=poly.vertices[(i+1)%poly.count];
        const double da=dot(normal,a)-bound,db=dot(normal,b)-bound;
        if(!std::isfinite(da)||!std::isfinite(db))return false;
        if(da<=0&&!add(a))return false;
        if((da<=0)!=(db<=0)){
            const double f=da/(da-db);
            if(!add(a+(b-a)*f))return false;
        }
    }
    poly=next;return true;
}
struct Bin {double area{};Vec first{},normal{};};
}
struct IgnoreHumanWetFacet {
    void operator()(size_t,Vec,Vec,double) const noexcept {}
};
// Optional read-only facet observer: bone/octant bin, body-local centroid, outward
// body-local unit normal, clipped facet area. No additional traversal.
template<class Observe=IgnoreHumanWetFacet>
inline std::optional<HumanWetPanels> humanWetPanels(const HumanMesh& mesh,
    const Swim3D& human,const WaterArea& area,Observe observe={}){
    using namespace human_panel_detail;
    if(!human.rigid.valid()||!std::isfinite(area.surface)||
       mesh.indices.size()%3!=0||mesh.indices.size()>100000)return {};
    std::array<scalevr::Pose,16> parts{};
    for(size_t i=0;i<parts.size();++i)parts[i]=proxyPart(human,human.rigid.body.position,int(i));
    std::array<Bin,128> bins{};
    HumanWetPanels out;
    for(size_t i=0;i<mesh.indices.size();i+=3){
        Polygon poly;poly.count=3;
        const auto first=mesh.indices[i];
        if(first>=mesh.vertices.size())return {};
        const auto bone=mesh.vertices[first].bone;
        if(bone>=parts.size())return {};
        for(size_t j=0;j<3;++j){
            const auto index=mesh.indices[i+j];
            if(index>=mesh.vertices.size()||mesh.vertices[index].bone!=bone)return {};
            const auto& vertex=mesh.vertices[index];
            poly.vertices[j]=parts[bone].position+scalevr::rotate(parts[bone].orientation,vertex.position);
            if(!finite(poly.vertices[j]))return {};
        }
        const Vec crossProduct=cross(poly.vertices[1]-poly.vertices[0],poly.vertices[2]-poly.vertices[0]);
        const double twice=length(crossProduct);
        if(!std::isfinite(twice))return {};
        if(twice<=1e-15)continue;
        out.meshArea+=twice*.5;
        const Vec n=inverseRotate(human.rigid.orientation,crossProduct/twice);
        if(!finite(n))return {};
        // All vertices already use water-local coordinates, Y=0 surface.
        if(!clip(poly,{0,1,0},0)||!clip(poly,{1,0,0},area.MaxX)||
           !clip(poly,{-1,0,0},-area.MinX)||!clip(poly,{0,0,1},area.MaxZ)||
           !clip(poly,{0,0,-1},-area.MinZ))return {};
        if(poly.count<3)continue;
        const size_t octant=(n.x>=0?1u:0u)|(n.y>=0?2u:0u)|(n.z>=0?4u:0u);
        auto& bin=bins[8*bone+octant];
        for(size_t j=1;j+1<poly.count;++j){
            const Vec a=poly.vertices[0],b=poly.vertices[j],c=poly.vertices[j+1];
            const double wet=length(cross(b-a,c-a))*.5;
            if(!std::isfinite(wet))return {};
            if(wet<=1e-15)continue;
            const Vec center=inverseRotate(human.rigid.orientation,(a+b+c)/3.-human.rigid.body.position);
            observe(8*bone+octant,center,n,wet);
            bin.area+=wet;bin.first+=center*wet;bin.normal+=n*wet;
            out.wetArea+=wet;out.wetAreaVector+=n*wet;
            out.projectedAxisArea+=Vec{std::max(0.,n.x),std::max(0.,n.y),std::max(0.,n.z)}*wet;
        }
    }
    if(!std::isfinite(out.meshArea)||!std::isfinite(out.wetArea)||!finite(out.wetAreaVector)||!finite(out.projectedAxisArea))return {};
    for(const auto& bin:bins)if(bin.area>0){
        const double magnitude=length(bin.normal);
        if(!std::isfinite(magnitude)||magnitude<=0||!finite(bin.first))return {};
        // Every facet in this bin shares the same component signs. Using
        // vector-area magnitude preserves the three axis projections;
        // it does NOT preserve the full nonlinear force integral.
        out.panels[out.count++]={bin.first/bin.area,bin.normal/magnitude,bin.area,magnitude};
    }
    return out;
}
}

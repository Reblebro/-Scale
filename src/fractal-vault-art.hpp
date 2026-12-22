#pragma once
#include "fractal-dimensions.hpp"
#include "render.hpp"
namespace fractal::vaultart {
inline constexpr int ArcSegments=24, DepthSegments=20;
struct Slit { int arc{},depth{}; double fraction{}; };
inline std::array<Slit,2> slits(const VaultPlan& v){
    // Narrow gaps along two roof seams. The nested entrance itself is a
    // separate real open skylight (the player can fall through the plinth).
    return {{{10,5,v.nested?.23:.17},{15,14,v.nested?.18:.13}}};
}
inline Vec roofPoint(const VaultPlan& v,int arc,double depth,unsigned seed){
    const double a=-1.5707963267948966+3.141592653589793*arc/ArcSegments;
    const double z=std::lerp(v.north,v.south,depth/DepthSegments);
    const double x=v.halfX*std::sin(a);
    // Low-amplitude organic unevenness at shared vertices, zero at eaves.
    const double edge=std::cos(a);
    const double wobble=std::sin(arc*1.43+depth*.67+double(seed%97))*
        std::sin(depth*.71+double(seed%37))*.055*v.rise*edge;
    return {x,v.spring+v.rise*edge+wobble,z};
}
inline Vec crack(const Site& s,Slit slit){
    const auto& v=*s.vault;
    return (roofPoint(v,slit.arc,slit.depth+.5,s.anchor.key)+
            roofPoint(v,slit.arc+1,slit.depth+.5,s.anchor.key))*.5;
}
// Emit the true inward-facing vault shape (also a darker outer skin).
// No shell crosses the walkable portals. Roof is non-interactive overhead
// art, while the standing side panels are ordinary colliding Parts.
template<class Face> void roofFaces(const Site& s,Face&& face){
    if(!s.vault)return;
    const auto& v=*s.vault;
    auto quad=[&](int a,double d0,double d1,bool rim){
        const auto p=roofPoint(v,a,d0,s.anchor.key),q=roofPoint(v,a+1,d0,s.anchor.key);
        const auto r=roofPoint(v,a+1,d1,s.anchor.key),t=roofPoint(v,a,d1,s.anchor.key);
        face(p,q,r,t,a,int(d0),rim);
    };
    for(int a=0;a<ArcSegments;++a)for(int d=0;d<DepthSegments;++d){
        // Open the exact central skylight over the nested entry. It remains
        // entirely inside the original host opening; no teleport is staged.
        if(v.nested&&a>=10&&a<=13&&d>=10&&d<=17)continue;
        bool split=false;
        for(auto slit:slits(v))if(a==slit.arc&&d==slit.depth){
            quad(a,d,d+.5-slit.fraction*.5,true);
            quad(a,d+.5+slit.fraction*.5,d+1,true);
            split=true;
        }
        if(!split)quad(a,d,d+1,false);
    }
    // End gables close the arch above the physical wall/portal line; the
    // doors below spring height remain clear for all four verified exits.
    for(int d:{0,DepthSegments})for(int a=0;a<ArcSegments;++a){
        auto p=roofPoint(v,a,d,s.anchor.key),q=roofPoint(v,a+1,d,s.anchor.key);
        Vec r=q,t=p;r.y=t.y=v.spring;
        if(d==0)face(p,t,r,q,a,d,false);else face(q,r,t,p,a,d,false);
    }
}
// Only authored rectangular faces receive normalized face coordinates.
// This separate tag stays inside immutable fractal-material space and
// outside wind/host IDs. The underlying geometry and collision stay exact.
inline constexpr float CourtBoxTag=.23828125f;
inline void markBoxFaces(Geometry& g,std::size_t first){
    for(std::size_t i=first;i+5<g.points.size();i+=6){
        float u0=g.points[i].u,u1=u0,v0=g.points[i].v,v1=v0;
        for(std::size_t j=i;j<i+6;++j){
            u0=std::min(u0,g.points[j].u);u1=std::max(u1,g.points[j].u);
            v0=std::min(v0,g.points[j].v);v1=std::max(v1,g.points[j].v);
        }
        for(std::size_t j=i;j<i+6;++j){
            auto& x=g.points[j];
            if(u1-u0>1e-8f&&v1-v0>1e-8f){
                x.u=(x.u-u0)/(u1-u0);x.v=(x.v-v0)/(v1-v0);x.id+=CourtBoxTag;
            }else x.id+=CourtStoneTag;
        }
    }
}
inline void build(Geometry& g,const Site& s){
    if(!s.vault)return;
    const auto& v=*s.vault;const bool root=s.anchor.kind==Kind::Root,coast=s.anchor.kind==Kind::Coast;
    const int mat=root?Timber:Stone;
    const Color base=root?Color{.40f,.26f,.15f}:coast?Color{.46f,.53f,.55f}:Color{.54f,.52f,.49f};
    const auto start=g.points.size();
    roofFaces(s,[&](Vec a,Vec b,Vec c,Vec d,int arc,int depth,bool rim){
        const auto h=mix(s.anchor.key^unsigned(arc*2377+depth*9377));
        const float f=.83f+float(h&31)*.008f+(rim?.17f:0.f);
        const Color color{base.r*f,base.g*f,base.b*f};
        g.quad(a,b,c,d,mat,color);
        // Real outer cap (not a coincident reverse-facing plane) provides a
        // readable silhouette from the entrance and closes depth gaps.
        const Vec off{0,v.thickness*.6,0};
        g.quad(d+off,c+off,b+off,a+off,mat,{color.r*.76f,color.g*.76f,color.b*.76f});
    });
    // Stone voussoirs and curving root ribs visibly bear the roof. Root
    // ribs taper like wood; waymark ribs are cut dressed masonry.
    const int ribs=root?6:4;
    for(int j=1;j<=ribs;++j){
        const double d=double(j)*DepthSegments/(ribs+1);
        for(int arc=0;arc<ArcSegments;++arc){
            // Keep the whole recursive skylight clear of ribs.
            if(v.nested&&arc>=10&&arc<=13&&d>=10&&d<=18)continue;
            auto a=roofPoint(v,arc,d,s.anchor.key),b=roofPoint(v,arc+1,d,s.anchor.key);
            a.y-=v.thickness*.27;b.y-=v.thickness*.27;
            const double r=v.thickness*(root?.54:.32);
            g.tube(a,b,r,mat,root?Color{.28f,.18f,.09f}:Color{.40f,.43f,.44f},root?7:6);
        }
    }
    for(std::size_t i=start;i<g.points.size();++i)g.points[i].id+=CourtStoneTag;
}
}

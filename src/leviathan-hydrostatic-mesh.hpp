#pragma once
#include "leviathan-water-properties.hpp"
#include <map>

namespace leviathan {
// Exact integration of hydrostatic gauge pressure over planar triangles in
// a constant-density fluid at rest, with a flat free surface. Geometry must
// be a simple, outward-oriented closed mesh (no self intersections/cavities).
// Edge checks and positive signed volume catch common invalid inputs, but
// are NOT a general mesh validity proof. No dynamic pressure or wave loads.
// This replaces, not supplements, an existing displacement buoyancy load.
using HydroTriangle=std::array<unsigned,3>;
struct HydroMeshReport {
    Vec force{},torque{}; // world axes; torque about supplied body COM
    double wettedArea{},displacedVolume{},totalVolume{};
};
struct HydroPolygon {
    std::array<Vec,6> vertices{};
    unsigned count{};
};
// COM-relative world axes; common flat-plane clipping for hydrostatic and
// hydrodynamic loads. Points exactly on the plane may have zero wet depth.
inline std::optional<HydroPolygon> clipHydroTriangle(const std::array<Vec,3>& tri,double level){
    if(!std::isfinite(level))return {};
    for(Vec p:tri)if(!finite(p))return {};
    HydroPolygon out;
    for(int i=0;i<3;++i){
        const Vec a=tri[i],b=tri[(i+1)%3];
        const bool wa=a.y<=level,wb=b.y<=level;
        if(wa)out.vertices[out.count++]=a;
        if(wa!=wb){
            const double denom=b.y-a.y;
            if(!std::isfinite(denom)||denom==0)return {};
            const double t=(level-a.y)/denom;
            if(!std::isfinite(t)||t<0||t>1)return {};
            Vec p=a+(b-a)*t;p.y=level;
            if(!finite(p))return {};
            out.vertices[out.count++]=p;
        }
    }
    return out;
}
inline std::optional<HydroMeshReport> hydrostaticMesh(
    std::span<const Vec> vertices,std::span<const HydroTriangle> faces,
    Vec center,Orientation orientation,double surfaceY,double density){
    if(vertices.size()<4||vertices.size()>512||faces.size()<4||faces.size()>1024||
       !finite(center)||!std::isfinite(surfaceY)||!std::isfinite(density)||density<=0)return {};
    const double qnorm=std::hypot(std::hypot(orientation.x,orientation.y),
                                  std::hypot(orientation.z,orientation.w));
    if(!std::isfinite(qnorm)||std::abs(qnorm-1.)>1e-8)return {};
    for(Vec v:vertices)if(!finite(v))return {};
    std::map<std::pair<unsigned,unsigned>,std::pair<unsigned,int>> edges;
    double signedVolume6=0.;
    for(const auto& f:faces){
        if(f[0]>=vertices.size()||f[1]>=vertices.size()||f[2]>=vertices.size()||
           f[0]==f[1]||f[1]==f[2]||f[0]==f[2])return {};
        const Vec a=vertices[f[0]],b=vertices[f[1]],c=vertices[f[2]];
        const double area2=length(cross(b-a,c-a));
        if(!std::isfinite(area2)||area2<=0)return {};
        signedVolume6+=dot(a,cross(b,c));
        for(int i=0;i<3;++i){
            unsigned u=f[i],v=f[(i+1)%3];
            auto& e=edges[{std::min(u,v),std::max(u,v)}];
            ++e.first;e.second+=u<v?1:-1;
        }
    }
    for(const auto& [key,e]:edges){(void)key;if(e.first!=2||e.second!=0)return {};}
    if(!std::isfinite(signedVolume6)||signedVolume6<=0)return {};
    const double level=surfaceY-center.y,rhog=density*Gravity;
    if(!std::isfinite(level)||!std::isfinite(rhog))return {};
    HydroMeshReport out;out.totalVolume=signedVolume6/6.;
    for(const auto& f:faces){
        std::array<Vec,3> tri{};
        for(int i=0;i<3;++i){tri[i]=scalevr::rotate(orientation,vertices[f[i]]);if(!finite(tri[i]))return {};}
        const Vec n=unit(cross(tri[1]-tri[0],tri[2]-tri[0]));
        if(!finite(n)||length(n)<.5)return {};
        const auto clipped=clipHydroTriangle(tri,level);
        if(!clipped)return {};
        const auto& poly=clipped->vertices;
        const unsigned count=clipped->count;
        for(unsigned i=1;i+1<count;++i){
            const Vec a=poly[0],b=poly[i],c=poly[i+1];
            const double area=.5*length(cross(b-a,c-a));
            if(!std::isfinite(area))return {};
            if(area==0)continue;
            const double pa=rhog*std::max(0.,level-a.y),pb=rhog*std::max(0.,level-b.y),
                         pc=rhog*std::max(0.,level-c.y),sum=pa+pb+pc;
            // Linear pressure: exact area integral and first spatial moment
            // of r*p using barycentric integrals (diagonal A/6, off A/12).
            const Vec moment=((a+b+c)*sum+a*pa+b*pb+c*pc)*(area/12.);
            out.force+=n*(-area*sum/3.);
            out.torque+=cross(moment,n*(-1.));
            out.wettedArea+=area;
        }
    }
    out.displacedVolume=out.force.y/rhog;
    if(!finite(out.force)||!finite(out.torque)||!std::isfinite(out.wettedArea)||
       !std::isfinite(out.displacedVolume))return {};
    return out;
}
}

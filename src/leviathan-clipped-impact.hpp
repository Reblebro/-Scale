#pragma once
#include "leviathan-finite-construction.hpp"

namespace leviathan {
// Fixed-orientation translational OBB/AABB narrowphase. Both support
// features lie in the entry separating plane (up to reported tolerance).
// Clip edges of each feature against the other complete convex box.
// No pose changes, force ownership, angular sweep or manifold iteration.
struct FeatureBox {
    Vec center{},half{};
    std::array<Vec,3> axes{};
    Vec vertex(unsigned i)const{
        Vec p=center;
        for(unsigned j=0;j<3;++j)p+=axes[j]*((i&(1u<<j))?half[j]:-half[j]);
        return p;
    }
    double radius(Vec n)const{
        double r=0.;for(int j=0;j<3;++j)r+=half[j]*std::abs(dot(axes[j],n));return r;
    }
    bool contains(Vec p,double tol)const{
        for(int j=0;j<3;++j)if(std::abs(dot(p-center,axes[j]))>half[j]+tol)return false;
        return true;
    }
    std::optional<std::array<Vec,2>> clip(Vec a,Vec b,double tol)const{
        const Vec delta=b-a;
        double enter=0.,leave=1.;
        for(int j=0;j<3;++j){
            const double x=dot(a-center,axes[j]),v=dot(delta,axes[j]);
            if(std::abs(v)<=tol){
                if(std::abs(x)>half[j]+tol)return {};
                continue;
            }
            double near=(-half[j]-x)/v,far=(half[j]-x)/v;
            if(near>far)std::swap(near,far);
            enter=std::max(enter,near);leave=std::min(leave,far);
            if(enter>leave){
                // Account for a roundoff-size edge/vertex intersection,
                // never extend the segment by an arbitrary world margin.
                if((enter-leave)*length(delta)>tol)return {};
            }
        }
        if(enter>1.||leave<0.){
            if(std::max(enter-1.,-leave)*length(delta)>tol)return {};
        }
        if(enter>leave)enter=leave=(enter+leave)*.5;
        return std::array<Vec,2>{a+delta*std::clamp(enter,0.,1.),a+delta*std::clamp(leave,0.,1.)};
    }
};
struct ClippedImpact {
    double time{},gap{},tolerance{};
    unsigned points{},movingFeatureVertices{},staticFeatureVertices{};
    ContactPoint contact{};
};
// Use relative coordinates at TOI to avoid world-origin cancellation in
// feature clipping. The average of distinct clipped vertices is a point in
// the convex common feature, NOT a pressure centroid or a solved manifold.
inline std::optional<ClippedImpact> clippedFiniteImpact(const RigidSwimBody& b,Vec half,Box obstacle,
    double dt=Step,double friction=0.,double restitution=0.){
    if(b.angularMomentum!=Vec{}||!std::isfinite(friction)||friction<0||
       !std::isfinite(restitution)||restitution<0||restitution>1)return {};
    const auto event=sweepFiniteBox(b,half,obstacle,dt);
    if(event.kind!=FiniteSweepKind::Touch||dot(b.body.velocity,event.axis)<=0.)return {};
    const Vec n=event.axis,origin=b.body.position+b.body.velocity*event.time;
    const Vec size=(obstacle.hi-obstacle.lo)*.5;
    const std::array<Vec,3> basis{{{1,0,0},{0,1,0},{0,0,1}}};
    FeatureBox a{{},half,{}},s{(obstacle.lo-origin)+size,size,basis};
    for(int j=0;j<3;++j)a.axes[j]=scalevr::rotate(b.orientation,basis[j]);
    const double tol=1e-10*std::max({half.x,half.y,half.z,size.x,size.y,size.z});
    const double top=a.radius(n),bottom=dot(s.center,n)-s.radius(n),gap=bottom-top;
    if(!finite(origin)||!finite(s.center)||!std::isfinite(tol)||tol<=0||
       !std::isfinite(gap)||std::abs(gap)>tol)return {};
    std::array<Vec,8> av,sv;
    std::array<bool,8> af{},sf{};
    ClippedImpact out;out.time=event.time;out.gap=gap;out.tolerance=tol;
    for(unsigned i=0;i<8;++i){
        av[i]=a.vertex(i);sv[i]=s.vertex(i);
        af[i]=std::abs(dot(av[i],n)-top)<=tol;
        sf[i]=std::abs(dot(sv[i],n)-bottom)<=tol;
        out.movingFeatureVertices+=af[i];out.staticFeatureVertices+=sf[i];
    }
    std::array<Vec,64> points{};
    auto add=[&](Vec p){
        if(!finite(p)||!a.contains(p,tol)||!s.contains(p,tol)||
           std::abs(dot(p,n)-top)>2*tol||std::abs(dot(p,n)-bottom)>2*tol)return;
        for(unsigned i=0;i<out.points;++i)if(length(points[i]-p)<=tol)return;
        if(out.points<points.size())points[out.points++]=p;
    };
    for(unsigned i=0;i<8;++i){
        if(af[i])add(av[i]);
        if(sf[i])add(sv[i]);
        for(unsigned j=0;j<3;++j){
            const unsigned k=i^(1u<<j);
            if(k<=i)continue;
            if(af[i]&&af[k]){
                auto edge=s.clip(av[i],av[k],tol);
                if(edge){add((*edge)[0]);add((*edge)[1]);}
            }
            if(sf[i]&&sf[k]){
                auto edge=a.clip(sv[i],sv[k],tol);
                if(edge){add((*edge)[0]);add((*edge)[1]);}
            }
        }
    }
    if(!out.points)return {};
    Vec mean{};
    for(unsigned i=0;i<out.points;++i)mean+=points[i]/double(out.points);
    if(!a.contains(mean,tol)||!s.contains(mean,tol)||!finite(mean+origin))return {};
    out.contact={mean+origin,n,0.,friction,restitution,.2};
    return out;
}
}

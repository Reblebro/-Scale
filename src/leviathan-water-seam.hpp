#pragma once
#include "leviathan-physics.hpp"

namespace leviathan {
// Two non-overlapping, face-adjacent cell-centred patches of identical
// resolution and density. Diffusion only: no advection, pressure, solid mask,
// surface or cross-resolution coupling. Call instead of per-patch diffuse(),
// not in addition to it. Both patches must belong to the same simulation tick.
struct AdjacentDiffusionReport {
    bool accepted{};
    unsigned seamPairs{};
    Vec momentumToUpper{};
    double kineticBefore{},kineticAfter{};
};
inline AdjacentDiffusionReport diffuseAdjacentWater(LocalWater& lower,LocalWater& upper,
                                                    int axis,double fraction){
    constexpr int S=LocalWater::Side;
    if(&lower==&upper||axis<0||axis>2||!std::isfinite(fraction)||
       fraction<0||fraction>1./6.)return {};
    const double h=lower.cellSize,m=lower.cellMass;
    if(!std::isfinite(h)||h<=0||!std::isfinite(m)||m<=0||
       !std::isfinite(lower.density)||lower.density<=0||
       h!=upper.cellSize||m!=upper.cellMass||lower.density!=upper.density||
       !finite(lower.origin)||!finite(upper.origin))return {};
    // Require exact face adjacency on the common lattice; reject precision
    // loss rather than couple two apparently coincident or separated cells.
    for(int a=0;a<3;++a){
        const double expected=lower.origin[a]+(a==axis?S*h:0.);
        if(!std::isfinite(expected)||upper.origin[a]!=expected)return {};
        for(const auto* p:{&lower,&upper}){
            for(int k=1;k<S;++k){
                const double x=p->origin[a]+(k+.5)*h;
                const double prev=p->origin[a]+(k-.5)*h;
                if(!std::isfinite(x)||!std::isfinite(prev)||
                   std::abs((x-prev)/h-1.)>1e-6)return {};
            }
        }
    }
    const double seamSpacing=(upper.origin[axis]+.5*h)-
                             (lower.origin[axis]+(S-.5)*h);
    if(!std::isfinite(seamSpacing)||std::abs(seamSpacing/h-1.)>1e-6)return {};
    for(const auto* p:{&lower,&upper})
        for(Vec v:p->velocity)if(!finite(v))return {};
    AdjacentDiffusionReport r;
    r.kineticBefore=lower.kineticEnergy()+upper.kineticEnergy();
    if(!std::isfinite(r.kineticBefore))return {};
    const auto& a=lower.velocity;
    const auto& b=upper.velocity;
    auto nextA=a,nextB=b;
    auto exchange=[&](int i,int j,const auto& old,auto& next){
        const Vec d=(old[j]-old[i])*fraction;
        next[i]+=d;next[j]+=d*(-1.);
    };
    for(int z=0;z<S;++z)for(int y=0;y<S;++y)for(int x=0;x<S;++x){
        const int i=LocalWater::index(x,y,z);
        if(x+1<S){int j=LocalWater::index(x+1,y,z);exchange(i,j,a,nextA);exchange(i,j,b,nextB);}
        if(y+1<S){int j=LocalWater::index(x,y+1,z);exchange(i,j,a,nextA);exchange(i,j,b,nextB);}
        if(z+1<S){int j=LocalWater::index(x,y,z+1);exchange(i,j,a,nextA);exchange(i,j,b,nextB);}
        int p[3]={x,y,z};
        if(p[axis]!=S-1)continue;
        p[axis]=0;
        const int j=LocalWater::index(p[0],p[1],p[2]);
        const Vec d=(a[i]-b[j])*fraction;
        nextA[i]+=d*(-1.);nextB[j]+=d;
        r.momentumToUpper+=d*m;
        ++r.seamPairs;
    }
    for(const auto* field:{&nextA,&nextB})for(Vec v:*field){
        if(!finite(v))return {};
        r.kineticAfter+=.5*m*dot(v,v);
    }
    if(!finite(r.momentumToUpper)||!std::isfinite(r.kineticAfter)||
       r.kineticAfter-r.kineticBefore>1e-12*std::max(1.,r.kineticBefore))return {};
    lower.velocity=nextA;upper.velocity=nextB;
    r.accepted=true;
    return r;
}
}

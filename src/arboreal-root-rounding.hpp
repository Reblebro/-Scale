#pragma once
#include "math.hpp"

namespace arbor {
struct NoRootRoof {
    std::optional<double> operator()(Vec) const{return {};}
};

// Tangent planes at the original surface-net points approximate the local
// curvature. Shared corners and an endpoint-only (symmetric) edge rule
// make a subdivided face agree with its neighbour regardless of its owner.
inline Vec rootEdgePoint(Vec a,Vec b,Vec na,Vec nb,double wa,double wb){
    const Vec mid=(a+b)*.5;
    const double weight=std::min(wa,wb);
    if(weight<=0.)return mid;
    const Vec correction=(na*dot(a-mid,na)+nb*dot(b-mid,nb))*(.5*weight);
    const double d=length(correction);
    const double bound=std::min(.16,length(a-b)*.20);
    return mid+correction*(d>bound?bound/d:1.);
}

// A long, smooth shoulder removes the hard handover from a relaxed
// buttress to coarse trunk bands. Use a C2 envelope on both ends.
inline double ultraRootSurfaceWeight(Vec p,double roof){
    if(!std::isfinite(roof))return 0.;
    const auto ease=[](double t){
        t=std::clamp(t,0.,1.);
        return t*t*t*(10.+t*(-15.+6.*t));
    };
    const double h=p.y-roof;
    return ease(h+2.75)*(1.-ease((h-.9)/5.4));
}

inline double rootSurfaceWeight(Vec p,double roof){
    if(!std::isfinite(roof))return 0.;
    const double t=std::clamp((p.y-roof-2.)/3.,0.,1.);
    const double fade=t*t*(3.-2.*t);
    return p.y<roof-2.?0.:1.-fade;
}
}

#pragma once
#include "math.hpp"

// Campaign presentation only. There is no added ocean geometry, hydrodynamic
// pressure, save data, or per-pixel bathymetry in this model.
namespace ocean_optics {
inline double smooth(double lo,double hi,double value){
    const double t=std::clamp((value-lo)/(hi-lo),0.,1.);
    return t*t*(3.-2.*t);
}
inline double seaDepth(double seaY,double eyeY){
    return std::isfinite(seaY)&&std::isfinite(eyeY)?std::max(0.,seaY-eyeY):0.;
}
struct Medium { Vec scatter,extinction; double deep; };
inline Medium medium(double depth,double daylight){
    const double d=std::isfinite(depth)?std::max(0.,depth):0.;
    const double light=std::isfinite(daylight)?std::clamp(daylight,0.,1.):0.;
    const double deep=smooth(.55,7.5,d);
    // Optical art direction in world units, not a claim that the terrain has
    // a physical trench or uniform turbidity. More red absorption than blue.
    const Vec scatter=Vec{.026,.194,.195}*(1.-deep)+Vec{.010,.020,.071}*deep;
    const Vec extinction=Vec{.198,.080,.055}*(1.-deep)+Vec{.285,.159,.104}*deep;
    return {scatter*(.30+.70*light)*(1.-.34*deep),extinction,deep};
}
inline Vec transmission(Vec extinction,double meters){
    const double path=std::isfinite(meters)?std::max(0.,meters):0.;
    return {std::exp2(-path*extinction.x),std::exp2(-path*extinction.y),std::exp2(-path*extinction.z)};
}
// Simpson integration over a straight path through a depth-varying medium.
// Endpoint depth is bounded by the actual optical sea plane, not fake bathymetry.
inline Vec averageExtinction(double fromDepth,double toDepth){
    const double a=std::isfinite(fromDepth)?std::max(0.,fromDepth):0.;
    const double b=std::isfinite(toDepth)?std::max(0.,toDepth):0.;
    return (medium(a,1.).extinction+medium((a+b)*.5,1.).extinction*4.+medium(b,1.).extinction)/6.;
}
inline double particleBody(double size){
    return std::isfinite(size)?std::clamp(size,1./65536.,1.):1.;
}
inline double snowSpacing(double size){return 1.18*particleBody(size);}
struct Snow { Vec position; double radius; };
inline Snow snow(Cell cell,double size,double phase,Vec current){
    const double scale=particleBody(size),step=snowSpacing(scale);
    const auto key=std::uint32_t(CellHash{}(cell));
    const auto h=[&](unsigned salt){return double(mix(key^salt)&65535u)/65535.;};
    const double time=std::isfinite(phase)?std::fmod(phase,32.):0.;
    const double cycle=time*(2.*Pi/32.)+2.*Pi*h(0x9e3779b9u);
    const double x=std::isfinite(current.x)?std::clamp(current.x,-.52,.52):0.;
    const double z=std::isfinite(current.z)?std::clamp(current.z,-.52,.52):0.;
    // Fixed absolute grid, deterministic within-cell variation, continuous
    // phase on wrap. No simulated bodies, RNG writes or stream requests.
    return {(cell.v()+Vec{.18+.64*h(1u),.18+.64*h(2u),.18+.64*h(3u)})*step+
            Vec{.34*x*std::sin(cycle),.078*std::sin(cycle*2.),.34*z*std::sin(cycle)}*scale,
            scale*(.003+.006*h(4u))};
}
}

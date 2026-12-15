#pragma once
#include "leviathan-surface-shear.hpp"

namespace leviathan {
// Sharqawy, Lienhard & Zubair (2010), doi:10.5004/dwt.2010.1079,
// equations 8,22,23. Author-corrected PDF:
// https://web.mit.edu/lienhard/www/papers/journal/Thermophysical_properties_of_seawater-DWT-16-354-2010.pdf
// Restricted to near-surface liquid water: 0..40 C, 0..50 g/kg
// reference-composition salinity, approximately 1 atm. No deep-ocean
// pressure correction, freezing, dissolved sediment or unusual brine.
struct WaterProperties {
    double density{},dynamicViscosity{},kinematicViscosity{};
};
inline std::optional<WaterProperties> nearSurfaceWater(double celsius,double saltGramsPerKg){
    if(!std::isfinite(celsius)||!std::isfinite(saltGramsPerKg)||
       celsius<0||celsius>40||saltGramsPerKg<0||saltGramsPerKg>50)return {};
    const double t=celsius,s=saltGramsPerKg*.001;
    const double rho=999.9+t*(.02034+t*(-.006162+t*(.00002261-t*.00000004657)))+
        s*(802.0+t*(-2.001+t*(.01677-t*.00003060)))-.00001613*s*s*t*t;
    const double a=1.541+t*(.01998-.0000952*t);
    const double b=7.974+t*(-.07561+.0004724*t);
    const double q=t+64.993;
    const double mu=(.000042844+1./(.157*q*q-91.296))*(1.+a*s+b*s*s);
    return WaterProperties{rho,mu,mu/rho};
}
// Construct a fixed-property patch. Do not change an existing populated
// patch's cell mass in place: a density transition requires a mass ledger.
inline std::optional<LocalWater> makeNearSurfaceWater(double cell,Vec origin,
                                                        double t,double saltGramsPerKg){
    auto p=nearSurfaceWater(t,saltGramsPerKg);
    if(!p||!std::isfinite(cell)||cell<=0||!finite(origin))return {};
    const double m=p->density*cell*cell*cell;
    if(!std::isfinite(m)||m<=0)return {};
    return LocalWater(cell,origin,p->density);
}
// Explicit boundary-layer length remains a closure parameter. Supply it
// from a validated surface model, not an arbitrary global gameplay setting.
// This production-facing path takes viscosity from the SAME water profile
// used to construct the patch, never from a per-species viscosity override.
inline ShearReport applyProfiledSurfaceShear(RigidSwimBody& body,LocalWater& water,
    double t,double saltGramsPerKg,std::span<const ShearSurface> geometry,double dt=Step){
    auto p=nearSurfaceWater(t,saltGramsPerKg);
    if(!p||geometry.size()>128||!std::isfinite(water.cellSize)||water.cellSize<=0||
       water.density!=p->density||
       water.cellMass!=p->density*water.cellSize*water.cellSize*water.cellSize)return {};
    std::array<ShearSurface,128> calibrated{};
    for(std::size_t i=0;i<geometry.size();++i){
        calibrated[i]=geometry[i];
        calibrated[i].dynamicViscosity=p->dynamicViscosity;
    }
    return applySurfaceShear(body,water,std::span<const ShearSurface>(calibrated.data(),geometry.size()),dt);
}
// Physical molecular viscosity for the explicit 6-neighbor diffusion
// stencil: f=nu*dt/h^2. Not turbulent or numerical diffusivity.
// Reject unstable requests rather than silently clamp them.
inline std::optional<double> molecularDiffusionFraction(double t,double saltGramsPerKg,double h,double dt){
    auto p=nearSurfaceWater(t,saltGramsPerKg);
    if(!p||!std::isfinite(h)||h<=0||!std::isfinite(dt)||dt<=0)return {};
    const double f=(p->kinematicViscosity/h)*(dt/h);
    if(!std::isfinite(f)||f<=0||f>1./6.)return {};
    return f;
}
}

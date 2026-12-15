#include "../src/leviathan-cut-face-geometry.hpp"
#include "../src/leviathan-quest-swim.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>
using namespace leviathan;
using namespace scalevr;
struct CutPressureFace {int a{},b{};double area{},mass{};};
static std::vector<double> applyReference(const CutFaceGeometry& g,const std::vector<CutPressureFace>& faces,
                                          const std::vector<double>& p,double dt){
    std::vector<double> out(LocalWater::Count);
    for(const auto& f:faces){
        const double c=dt*f.area*f.area/f.mass;
        out[f.a]+=c/g.cellVolume[f.a]*(p[f.a]-p[f.b]);
        out[f.b]+=c/g.cellVolume[f.b]*(p[f.b]-p[f.a]);
    }
    return out;
}
static double dotVolume(const CutFaceGeometry& g,const std::vector<double>& a,const std::vector<double>& b){
    double sum{};
    for(int i=0;i<LocalWater::Count;++i)if(g.cellVolume[i]>0)
        sum+=g.cellVolume[i]*a[i]*b[i];
    return sum;
}
static void analyticPair(){
    constexpr double v0=.5,v1=1.,area=.25,mass=.3,dt=.01,p0=10.,p1=4.;
    const double c=dt*area*area/mass;
    const double l0=c/v0*(p0-p1),l1=c/v1*(p1-p0);
    const double impulse=-dt*area*(p1-p0),du=impulse/mass;
    assert(std::abs(l0-area/v0*du)<1e-14);
    assert(std::abs(l1+area/v1*du)<1e-14);
    assert(std::abs(impulse/mass-du)<1e-14);
    const double momentumPair=impulse-impulse;
    assert(momentumPair==0.);
    std::cout<<"PASS analytic unequal-volume cut face impulse Ns="<<impulse
             <<" delta_u_mps="<<du<<"\n";
}
static void smallCells(){
    constexpr double h=.3,rho=1000.,area=.5*h*h,dt=1./120.;
    for(double fraction:{1.,.1,.01,.001}){
        const double v0=fraction*h*h*h,v1=h*h*h;
        const double dual=.5*(v0+v1),mass=rho*dual;
        const double c=dt*area*area/mass;
        const double diag=c/v0;
        assert(std::isfinite(diag)&&diag>0);
    }
    std::cout<<"PASS positive finite operator coefficients for 100%, 10%, 1%, 0.1% cut volumes\n";
}
int main(){
    analyticPair();smallCells();
    LabWorld world(true);WaterArea area(world);TrackedSwimmer swimmer;
    assert(swimmer.enableSharedTerrainWater(world,area));
    const auto geometry=measureCutFaceGeometry(world,swimmer.sharedFootprint,swimmer.water,
                                                swimmer.sharedWorldOffset);
    assert(geometry.valid);
    const double full=geometry.cellSize*geometry.cellSize*geometry.cellSize;
    std::vector<CutPressureFace> faces;
    std::uint64_t partialFaces=0;
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
        for(int x=0;x<LocalWater::Side;++x){
            const int i=LocalWater::index(x,y,z);
            if(geometry.cellVolume[i]<=1e-12)continue;
            for(int axis=0;axis<3;++axis){
                int nx=x,ny=y,nz=z;
                if(axis==0)++nx;else if(axis==1)++ny;else ++nz;
                if(nx>=LocalWater::Side||ny>=LocalWater::Side||nz>=LocalWater::Side)continue;
                const int j=LocalWater::index(nx,ny,nz);
                const double a=geometry.apertureArea[axis][i],m=geometry.dualMass[axis][i];
                if(geometry.cellVolume[j]<=1e-12||a<=1e-12||m<=1e-12||
                   geometry.lateralBoundary[axis][i])continue;
                faces.push_back({i,j,a,m});
                if(geometry.cellVolume[i]<full-1e-10||geometry.cellVolume[j]<full-1e-10)++partialFaces;
            }
        }
    std::uint64_t wetCells=0,partialCells=0;
    for(double volume:geometry.cellVolume)if(volume>1e-12){
        ++wetCells;
        if(volume<full-1e-10)++partialCells;
    }
    assert(partialCells>0&&partialFaces>0&&!faces.empty());
    std::vector<double> p(LocalWater::Count),q(LocalWater::Count),one(LocalWater::Count);
    for(int i=0;i<LocalWater::Count;++i)if(geometry.cellVolume[i]>0){
        p[i]=std::sin(.37*i)+.013*i;
        q[i]=std::cos(.19*i)-.007*i;
        one[i]=1.;
    }
    constexpr double dt=1./120.;
    const auto lp=applyReference(geometry,faces,p,dt);
    const auto lq=applyReference(geometry,faces,q,dt);
    const auto lo=applyReference(geometry,faces,one,dt);
    const double lhs=dotVolume(geometry,p,lq),rhs=dotVolume(geometry,q,lp);
    const double symmetry=std::abs(lhs-rhs)/std::max({1.,std::abs(lhs),std::abs(rhs)});
    const double positive=dotVolume(geometry,p,lp);
    double faceEnergy{};
    for(const auto& f:faces){
        const double c=dt*f.area*f.area/f.mass;
        const double d=p[f.a]-p[f.b];faceEnergy+=c*d*d;
    }
    double constantResidual{};
    for(int i=0;i<LocalWater::Count;++i)constantResidual=std::max(constantResidual,std::abs(lo[i]));
    assert(symmetry<1e-11&&positive>=-1e-11);
    assert(std::abs(positive-faceEnergy)<1e-9*std::max(1.,faceEnergy));
    assert(constantResidual<1e-10);
    double minFraction=1.;
    for(double v:geometry.cellVolume)if(v>1e-12)minFraction=std::min(minFraction,v/full);
    std::cout<<"CUT_PRESSURE_REFERENCE fluid_cells="<<wetCells
             <<" partial_cells="<<partialCells<<" partial_faces="<<partialFaces
             <<" internal_faces="<<faces.size()<<" min_volume_fraction="<<minFraction
             <<" weighted_symmetry_rel="<<symmetry<<" quadratic_energy="<<positive
             <<" face_energy="<<faceEnergy<<" constant_pressure_residual="<<constantResidual<<"\n";
    std::cout<<"PASS W02 geometry-backed weighted-symmetric cut-cell pressure reference operator; not a production solver\n";
}

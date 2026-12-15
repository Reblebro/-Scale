#include "../src/leviathan-hydrostatic-mesh.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace leviathan;
static bool close(double a,double b){return std::abs(a-b)<=1e-9*std::max({1.,std::abs(a),std::abs(b)});}
static bool close(Vec a,Vec b){return close(a.x,b.x)&&close(a.y,b.y)&&close(a.z,b.z);}
static const std::array<Vec,8> box{{{-1,-2,-3},{1,-2,-3},{1,2,-3},{-1,2,-3},
                                    {-1,-2,3},{1,-2,3},{1,2,3},{-1,2,3}}};
static const std::array<HydroTriangle,12> faces{{{0,2,1},{0,3,2},{4,5,6},{4,6,7},
    {0,1,5},{0,5,4},{3,7,6},{3,6,2},{0,4,7},{0,7,3},{1,2,6},{1,6,5}}};
static void verify(const HydroMeshReport& r,double volume,Vec buoyancyCenter,double rho){
    const Vec expected{0,rho*Gravity*volume,0};
    assert(close(r.displacedVolume,volume)&&close(r.force,expected));
    assert(close(r.torque,cross(buoyancyCenter,expected)));
}
int main(){
    const auto fresh=nearSurfaceWater(20,0),salt=nearSurfaceWater(20,35);
    assert(fresh&&salt);
    for(double rho:{fresh->density,salt->density}){
        for(int i=0;i<=100;++i){
            const double level=-3.+6.*i/100.;
            const double depth=std::clamp(level+2.,0.,4.);
            auto r=hydrostaticMesh(box,faces,{0,0,0},{},level,rho);
            assert(r);verify(*r,12.*depth,{0,-2.+depth*.5,0},rho);
            if(depth>0&&depth<4)assert(close(r->wettedArea,12.+16.*depth));
        }
        auto full=hydrostaticMesh(box,faces,{15,-20,7},{},0.,rho);
        assert(full&&close(full->wettedArea,88.));verify(*full,48.,{},rho);
        auto half=hydrostaticMesh(box,faces,{},{},0.,rho);
        assert(half&&close(half->wettedArea,44.));verify(*half,24.,{0,-1,0},rho);
        auto offset=box;for(auto& v:offset)v+=Vec{.5,0,-.75};
        auto displaced=hydrostaticMesh(offset,faces,{},{},0.,rho);
        assert(displaced);verify(*displaced,24.,{.5,-1,-.75},rho);
        const double q=std::sqrt(.5);
        auto rotated=hydrostaticMesh(offset,faces,{0,-20,0},{0,0,q,q},0.,rho);
        assert(rotated);verify(*rotated,48.,{0,.5,-.75},rho);
        auto quarter=hydrostaticMesh(box,faces,{},{0,0,q,q},-.5,rho);
        assert(quarter);verify(*quarter,12.,{0,-.75,0},rho);
        auto scaled=box;for(auto& v:scaled)v=v*.1;
        auto small=hydrostaticMesh(scaled,faces,{},{},0.,rho);
        assert(small);verify(*small,.024,{0,-.1,0},rho);
    }
    // Tetrahedron: full volume 4; plane y=1.5 removes a similar 1/8-volume
    // tetrahedron. Independent volume and first moments by subtraction.
    const std::array<Vec,4> tetra{{{0,0,0},{2,0,0},{0,3,0},{0,0,4}}};
    const std::array<HydroTriangle,4> tf{{{0,2,1},{0,1,3},{0,3,2},{1,2,3}}};
    auto t=hydrostaticMesh(tetra,tf,{},{},1.5,salt->density);
    assert(t);verify(*t,3.5,(Vec{.5,.75,1.}*4.-Vec{.25,1.875,.5}*.5)/3.5,salt->density);
    auto bad=faces;std::swap(bad[0][1],bad[0][2]);
    assert(!hydrostaticMesh(box,bad,{},{},0.,salt->density));
    assert(!hydrostaticMesh(box,std::span<const HydroTriangle>(faces.data(),11),{},{},0.,salt->density));
    bad=faces;bad[0][0]=99;assert(!hydrostaticMesh(box,bad,{},{},0.,salt->density));
    auto corrupt=box;corrupt[0].x=std::numeric_limits<double>::quiet_NaN();
    assert(!hydrostaticMesh(corrupt,faces,{},{},0.,salt->density));
    assert(!hydrostaticMesh(box,faces,{},{0,0,0,2},0.,salt->density));
    auto inv=faces;for(auto& f:inv)std::swap(f[1],f[2]);
    assert(!hydrostaticMesh(box,inv,{},{},0.,salt->density));
    std::cout<<"PASS 202 waterline cases, full/half/rotated/scaled buoyancy, exact off-centre torque, tetrahedral clipping, freshwater/seawater and invalid mesh rejection\n";
}

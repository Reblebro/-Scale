#include "../src/leviathan-wet-cube-area.hpp"
#include "../src/leviathan-hydrostatic-mesh.hpp"
#include <iostream>
#include <iomanip>
#include <random>
using namespace leviathan;
using namespace leviathan::structure;
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static constexpr std::array<HydroTriangle,12> faces{{
    {0,6,2},{0,4,6},{1,7,5},{1,3,7},
    {0,5,4},{0,1,5},{2,7,3},{2,6,7},
    {0,3,1},{0,2,3},{4,7,6},{4,5,7}
}};
static std::array<Vec,8> cube(double side){
    std::array<Vec,8> v{};
    for(unsigned i=0;i<8;++i)v[i]=Vec{i&1?.5:-.5,i&2?.5:-.5,i&4?.5:-.5}*side;
    return v;
}
int main(){
    // Force, torque, and area normalized by rho*g*s^3, rho*g*s^4,
    // and s^2 respectively. Depth <=100 side lengths. Predeclared bound.
    constexpr double tol=1e-9;
    double maxF=0,maxL=0,maxA=0,maxV=0;
    unsigned cases=0;
    std::mt19937_64 rng(3079981);
    std::uniform_real_distribution<double> u(-1,1);
    for(double side:{1./65536,1./256,1.,40.,100000.}){
        const auto verts=cube(side);
        for(int i=0;i<128;++i){
            const auto q=scalevr::normalized(Orientation{u(rng),u(rng),u(rng),u(rng)});
            const auto profile=nearSurfaceWater(i%2?20.:5.,i%2?35.:0.);
            require(profile.has_value(),"water profile");
            const double rho=profile->density,fs=rho*Gravity*side*side*side,ts=fs*side;
            // Scale translation with geometry: avoid losing submicron
            // relative offsets to a huge coordinate origin in this reference.
            const Vec center=Vec{3,-2,5}*side;
            for(double h:{-1.,-.75,-.5,-.25,0.,.25,.5,.75,1.,10.,100.}){
                const double surface=center.y+h*side;
                const auto ref=rotatedCubeDisplacement(center,side,q,surface);
                const auto area=wetCubeArea(center,side,q,surface,{1,0,0});
                const auto mesh=hydrostaticMesh(verts,faces,center,q,surface,rho);
                require(ref&&area&&mesh,"supported cube mesh and geometry");
                const Vec force{0,rho*Gravity*ref->volumeM3,0};
                const Vec torque=cross(ref->centroid-center,force);
                maxF=std::max(maxF,length(mesh->force-force)/fs);
                maxL=std::max(maxL,length(mesh->torque-torque)/ts);
                maxA=std::max(maxA,std::abs(mesh->wettedArea-area->wettedSolidM2)/(side*side));
                maxV=std::max(maxV,std::abs(mesh->displacedVolume-ref->volumeM3)/(side*side*side));
                require(length(mesh->force-force)/fs<=tol,"pressure vs displacement force");
                require(length(mesh->torque-torque)/ts<=tol,"pressure vs displacement moment");
                require(std::abs(mesh->wettedArea-area->wettedSolidM2)/(side*side)<=tol,"wet solid area");
                ++cases;
            }
        }
    }
    // Two explicit operating-envelope diagnostics, not loosened gates.
    const auto tangent=hydrostaticMesh(cube(1.),faces,{}, {},-.5,SeaDensity);
    const auto tangentArea=wetCubeArea({},1.,{},-.5,{1,0,0});
    require(tangent&&tangentArea&&length(tangent->force)==0&&tangent->displacedVolume==0,
            "waterline tangent produces no pressure force");
    const auto micro=hydrostaticMesh(cube(1./subdivisions(FineDepth)),faces,{}, {},1.,SeaDensity);
    const auto microRef=rotatedCubeDisplacement({},1./subdivisions(FineDepth),{},1.);
    require(microRef&&microRef->volumeM3>0,"positive finest-tier cube volume");
    const Orientation q=scalevr::normalized(Orientation{.2,.3,.4,.8});
    const auto deep=hydrostaticMesh(cube(1.),faces,{},q,1e8,SeaDensity);
    require(deep.has_value(),"deep conditioning diagnostic finite");
    const double deepForce=length(deep->force-Vec{0,SeaDensity*Gravity,0})/(SeaDensity*Gravity);
    const double deepTorque=length(deep->torque)/(SeaDensity*Gravity);
    std::cout<<std::setprecision(12)<<"PASS cross-method cube hydrostatics within stated envelope\n"
        <<"cases="<<cases<<" max_normalized_force_error="<<maxF<<" max_normalized_torque_error="<<maxL
        <<" max_normalized_area_error="<<maxA<<" max_normalized_volume_error="<<maxV<<"\n"
        <<"tangent_mesh_area_m2="<<tangent->wettedArea<<" tangent_cube_area_m2="<<tangentArea->wettedSolidM2
        <<" finest_tier_mesh_accepted="<<bool(micro)<<" finest_tier_cube_volume_m3="<<microRef->volumeM3
        <<" deep_normalized_force_error="<<deepForce<<" deep_normalized_torque_error="<<deepTorque<<"\n";
}

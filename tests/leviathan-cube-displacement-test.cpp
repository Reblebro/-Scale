#include "../src/leviathan-cube-displacement.hpp"
#include <iostream>
#include <iomanip>
#include <limits>
using namespace leviathan;
using namespace leviathan::structure;
static void require(bool ok,const char* why){
    if(!ok)throw std::runtime_error(why);
}
static void near(double value,double expected,double tolerance,const char* why){
    require(std::isfinite(value)&&std::abs(value-expected)<=tolerance,why);
}
int main(){
    double maxFractionError=0,maxCentroidErrorInSides=0;
    // Eight terrain subdivisions, plus metre-scale and 40m cubic reference.
    // Independent oracle uses the known bottom and top of a cube at the origin.
    for(int tier=-1;tier<=FineDepth;++tier){
        const double side=tier==-1?40.:1./subdivisions(tier);
        for(int i=-2;i<=18;++i){
            const double fraction=std::clamp(i/16.,0.,1.);
            const double surface=(i/16.-.5)*side;
            const auto wet=uprightCubeDisplacement({0,0,0},side,surface);
            require(wet.has_value(),"valid cube geometry");
            const double normalized=wet->volumeM3/(side*side*side);
            near(normalized,fraction,2e-14,"analytic wet fraction");
            maxFractionError=std::max(maxFractionError,std::abs(normalized-fraction));
            if(fraction>0){
                const double centroid=(fraction-1.)*.5;
                near(wet->centroid.y/side,centroid,2e-14,"analytic submerged centroid");
                maxCentroidErrorInSides=std::max(maxCentroidErrorInSides,std::abs(wet->centroid.y/side-centroid));
            }
        }
    }
    const auto nan=std::numeric_limits<double>::quiet_NaN();
    const auto inf=std::numeric_limits<double>::infinity();
    require(!uprightCubeDisplacement({nan,0,0},1,0) &&
            !uprightCubeDisplacement({},0,0) &&
            !uprightCubeDisplacement({},-1,0) &&
            !uprightCubeDisplacement({},inf,0) &&
            !uprightCubeDisplacement({},1,nan) &&
            !uprightCubeDisplacement({},1e200,0),"invalid geometry rejected");
    World world([](Cell){return Air;});
    require(world.apply({0,{0,10,0},Timber,{},true})==FullVolume,"actual authored material");
    std::vector<Fragment> fragments;
    require(detachOne(world,{{-1,9,-1},{2,12,2}},{},[](Cell){return true;},fragments),"actual ownership transfer");
    require(fragments.size()==1 && world.sample(0,{0,10,0}).amount==0,"single dynamic owner");
    auto& f=fragments.front();const auto center=f.rigid.body.position;
    const auto half=fragmentDisplacement(f,center.y);
    require(half.has_value(),"unit cube displacement");
    near(half->volumeM3,.5,1e-14,"half immersed cube");
    near(half->centroid.y,center.y-.25,1e-14,"half immersed cube centroid");
    // Analytic hydrostatic reference only: do not apply a second buoyant force.
    const double fraction=f.rigid.body.mass/SeaDensity;
    const auto equilibrium=fragmentDisplacement(f,center.y+fraction-.5);
    require(equilibrium.has_value(),"wood equilibrium geometry");
    const double residual=std::abs(SeaDensity*equilibrium->volumeM3*Gravity-f.rigid.body.mass*Gravity);
    near(residual,0,1e-8,"Archimedes balance reference");
    require(materialLaw(Stone)->density>SeaDensity,"stone cannot float in this density assumption");
    f.rigid.orientation={0,std::sin(Pi/8),0,std::cos(Pi/8)};
    require(!fragmentDisplacement(f,center.y),"rotated geometry must not use upright proxy");
    f.rigid.orientation={0,0,0,-1};
    require(fragmentDisplacement(f,center.y).has_value(),"equivalent negative quaternion");
    f.matter=0;
    require(!fragmentDisplacement(f,center.y),"consumed fragment cannot displace water");
    std::cout<<std::setprecision(12)
        <<"PASS upright cube geometry across 10 sizes, real detached material, invalid inputs and rotation deferral\n"
        <<"max_volume_fraction_error="<<maxFractionError<<" max_centroid_error_in_sides="<<maxCentroidErrorInSides
        <<" wood_equilibrium_fraction="<<fraction<<" reference_buoyant_force_residual_N="<<residual<<"\n";
}

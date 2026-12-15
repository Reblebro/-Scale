#include "../src/leviathan-rotated-displacement.hpp"
#include <iostream>
#include <iomanip>
#include <random>
#include <limits>
using namespace leviathan;
using namespace leviathan::structure;
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static void near(double x,double y,double tolerance,const char* why){
    require(std::isfinite(x)&&std::abs(x-y)<=tolerance,why);
}
int main(){
    constexpr double tol=2e-12; // absolute normalized volume and first moment
    double maxAnalyticVolume=0,maxAnalyticCentroid=0,maxComplement=0,maxMoment=0;
    const double a=std::sqrt(.5);
    const Orientation tilt{0,0,std::sin(Pi/8),std::cos(Pi/8)};
    // At 45 degrees around Z, the XY cross-section is a unit-area
    // diamond of half-height sqrt(1/2), extruded one metre in Z.
    // At depth d below the lower half, area=d^2, centroid=-a+2d/3.
    // This oracle does not use polygon clipping or tetrahedra.
    unsigned analytic=0,random=0;
    for(double side:{1./65536,1./256,1.,40.,100000.}){
        const double full=side*side*side;
        for(int i=0;i<=32;++i){
            const double d=a*i/32.;
            const double h=-a+d;
            auto wet=rotatedCubeDisplacement({},side,tilt,h*side);
            require(wet.has_value(),"tilted analytic cut");
            const double f=wet->volumeM3/full;
            near(f,d*d,tol,"diamond volume");
            maxAnalyticVolume=std::max(maxAnalyticVolume,std::abs(f-d*d));
            if(i){
                const double y=wet->centroid.y/side;
                near(y,-a+2*d/3,tol,"diamond centroid height");
                near(wet->centroid.x/side,0,tol,"diamond centroid symmetry X");
                near(wet->centroid.z/side,0,tol,"diamond centroid symmetry Z");
                maxAnalyticCentroid=std::max(maxAnalyticCentroid,std::abs(y-(-a+2*d/3)));
            }
            ++analytic;
        }
    }
    std::mt19937_64 rng(6713403);
    std::uniform_real_distribution<double> uniform(-1,1);
    for(int sample=0;sample<512;++sample){
        const Orientation q=scalevr::normalized({uniform(rng),uniform(rng),uniform(rng),uniform(rng)});
        const Orientation neg{-q.x,-q.y,-q.z,-q.w};
        double previous=-1;
        for(int j=-8;j<=8;++j){
            const double h=j*.125;
            const auto wet=rotatedCubeDisplacement({},1,q,h);
            const auto complement=rotatedCubeDisplacement({},1,q,-h);
            const auto equivalent=rotatedCubeDisplacement({},1,neg,h);
            require(wet&&complement&&equivalent,"finite rotated geometry");
            const double f=wet->volumeM3,g=complement->volumeM3;
            require(f>=0&&f<=1&&f+tol>=previous,"monotonic bounded wet volume");
            previous=f;
            near(f+g,1,tol,"complement volume");
            const double m=length(wet->centroid*f-complement->centroid*g);
            near(m,0,tol,"central symmetry first moment");
            near(equivalent->volumeM3,f,tol,"quaternion sign invariance");
            near(length(equivalent->centroid-wet->centroid),0,tol,"quaternion sign centroid");
            if(f>0){
                require(wet->centroid.y<=h+tol&&length(wet->centroid)<=std::sqrt(.75)+tol,
                        "centroid inside wet cube bounds");
            }
            const Vec center{17,-22,6};const double side=4.;
            const auto shifted=rotatedCubeDisplacement(center,side,q,center.y+h*side);
            require(shifted.has_value(),"translated scaled geometry");
            near(shifted->volumeM3/64.,f,tol,"scale volume");
            near(length((shifted->centroid-center)/side-wet->centroid),0,tol,"centroid transform");
            maxComplement=std::max(maxComplement,std::abs(f+g-1));
            maxMoment=std::max(maxMoment,m);++random;
        }
    }
    for(int i=-8;i<=8;++i){
        const double h=i*.125;
        const auto a0=uprightCubeDisplacement({},1,h),b0=rotatedCubeDisplacement({},1,{},h);
        require(a0&&b0,"upright compatibility");
        near(a0->volumeM3,b0->volumeM3,tol,"upright volume");
        near(length(a0->centroid-b0->centroid),0,tol,"upright centroid");
    }
    World w([](Cell){return Air;});
    require(w.apply({0,{0,10,0},Timber,{},true})==FullVolume,"actual construction");
    std::vector<Fragment> f;
    require(detachOne(w,{{-1,9,-1},{2,12,2}},{},[](Cell){return true;},f),"actual ownership transfer");
    f[0].rigid.orientation=tilt;
    const auto wet=rotatedFragmentDisplacement(f[0],f[0].rigid.body.position.y);
    require(wet.has_value(),"actual rotated fragment geometry");
    near(wet->volumeM3,.5,tol,"central half-immersion");
    near(wet->centroid.y-f[0].rigid.body.position.y,-a/3,tol,"actual fragment wet centroid");
    require(f[0].rigid.body.mass==550&&f[0].matter==FullVolume&&w.sample(0,{0,10,0}).amount==0,
            "geometry does not mutate ownership");
    f[0].matter=0;require(!rotatedFragmentDisplacement(f[0],10.5),"consumed fragment rejected");
    const auto nan=std::numeric_limits<double>::quiet_NaN();
    require(!rotatedCubeDisplacement({},1,{0,0,0,2},0)&&
            !rotatedCubeDisplacement({},1,{nan,0,0,1},0)&&
            !rotatedCubeDisplacement({},0,{},0)&&
            !rotatedCubeDisplacement({},1,{},nan),"invalid geometry rejected");
    std::cout<<std::setprecision(12)
        <<"PASS rotated cubic displacement and detached ownership reference\n"
        <<"analytic_cases="<<analytic<<" seeded_cut_cases="<<random
        <<" max_analytic_fraction_error="<<maxAnalyticVolume
        <<" max_analytic_centroid_error_sides="<<maxAnalyticCentroid
        <<" max_complement_error="<<maxComplement
        <<" max_normalized_first_moment_error="<<maxMoment<<"\n";
}

#include "../src/leviathan-wet-cube-area.hpp"
#include <iostream>
#include <iomanip>
#include <random>
using namespace leviathan;
using namespace leviathan::structure;
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static double worst=0;
static void near(double x,double y,double tol,const char* why){
    worst=std::max(worst,std::abs(x-y));
    require(std::isfinite(x)&&std::abs(x-y)<=tol,why);
}
int main(){
    constexpr double tol=2e-12;
    unsigned analytic=0,seeded=0;
    // Rectangular wet prism: width=depth=1, wet height=f.
    // Exact area = bottom + four submerged side rectangles, cap excluded.
    for(double side:{1./65536,1./256,1.,40.,1e5}){
        for(int i=1;i<32;++i){
            const double f=i/32.;
            for(Vec dir:std::array<Vec,4>{{{1,0,0},{0,1,0},{0,0,1},{1,2,3}}}){
                const auto a=wetCubeArea({},side,{},(f-.5)*side,dir);
                require(a.has_value(),"upright partial geometry");
                const auto n=unit(dir);
                const double s2=side*side;
                near(a->projectedM2/s2,f*(std::abs(n.x)+std::abs(n.z))+std::abs(n.y),tol,"rectangular prism silhouette");
                near(a->wettedSolidM2/s2,1+4*f,tol,"rectangular wet solid area");
                near(a->waterplaneM2/s2,1,tol,"rectangular waterplane");
                ++analytic;
            }
        }
    }
    // Diamond XY cross section extruded in Z: lower triangular prism
    // of height d, width 2d, slope length sqrt(2)d per side.
    const Orientation tilt{0,0,std::sin(Pi/8),std::cos(Pi/8)};
    const double bottom=-std::sqrt(.5);
    for(int i=1;i<=32;++i){
        const double d=-bottom*i/32.;
        const auto x=wetCubeArea({},1,tilt,bottom+d,{1,0,0});
        const auto y=wetCubeArea({},1,tilt,bottom+d,{0,1,0});
        const auto z=wetCubeArea({},1,tilt,bottom+d,{0,0,1});
        require(x&&y&&z,"triangle prism geometry");
        near(x->projectedM2,d,tol,"triangle height silhouette");
        near(y->projectedM2,2*d,tol,"triangle width silhouette");
        near(z->projectedM2,d*d,tol,"triangle cross-section");
        near(x->wettedSolidM2,2*std::sqrt(2.)*d+2*d*d,tol,"true triangle wet solid area");
        near(x->waterplaneM2,2*d,tol,"triangle cap width");
        ++analytic;
    }
    std::mt19937_64 rng(307291);
    std::uniform_real_distribution<double> u(-1,1);
    for(int i=0;i<512;++i){
        const Orientation q=scalevr::normalized({u(rng),u(rng),u(rng),u(rng)});
        const Vec n=unit({u(rng),u(rng),u(rng)});
        double previous=0;
        for(int j=-8;j<=8;++j){
            const double h=j*.125;
            const auto a=wetCubeArea({},1,q,h,n),b=wetCubeArea({},1,q,-h,n);
            const auto rev=wetCubeArea({},1,q,h,n*(-1));
            const auto scaled=wetCubeArea({2,-4,6},4,q,-4+h*4,n);
            const auto full=cubeProjectedArea(q,n);
            require(a&&b&&rev&&scaled&&full,"random geometry");
            require(a->projectedM2>=0&&a->projectedM2<=*full+tol&&a->projectedM2+tol>=previous,"nested projection monotonic");
            previous=a->projectedM2;
            near(a->wettedSolidM2+b->wettedSolidM2,6,tol,"complement true solid area");
            near(a->waterplaneM2,b->waterplaneM2,tol,"central symmetry waterplane");
            near(a->projectedM2,rev->projectedM2,tol,"direction reversal");
            near(a->projectedM2,scaled->projectedM2/16,tol,"projected scale");
            near(a->wettedSolidM2,scaled->wettedSolidM2/16,tol,"surface scale");
            near(a->waterplaneM2,scaled->waterplaneM2/16,tol,"cap scale");
            // Horizontal directions have zero contribution from the cap:
            // complementary wet/dry solid projections sum to the full one.
            const Vec horizontal=unit({n.x,0,n.z});
            if(length(horizontal)>.5){
                const auto ah=wetCubeArea({},1,q,h,horizontal);
                const auto bh=wetCubeArea({},1,q,-h,horizontal);
                const auto fh=cubeProjectedArea(q,horizontal);
                require(ah&&bh&&fh,"horizontal complement");
                near(ah->projectedM2+bh->projectedM2,*fh,tol,"horizontal complementary silhouette");
            }
            ++seeded;
        }
    }
    const auto dry=wetCubeArea({},1,{},-1,{1,0,0});
    const auto full=wetCubeArea({},1,{},1,{1,0,0});
    require(dry&&full&&dry->projectedM2==0&&dry->wettedSolidM2==0&&full->wettedSolidM2==6&&full->waterplaneM2==0,"wet boundaries");
    const double nan=std::numeric_limits<double>::quiet_NaN();
    require(!wetCubeArea({},1,{},0,{})&&!wetCubeArea({},0,{},0,{1,0,0})&&
        !wetCubeArea({},1,{0,0,0,2},0,{1,0,0})&&!wetCubeArea({},1,{},nan,{1,0,0}),"invalid geometry rejected");
    std::cout<<std::setprecision(12)<<"PASS partial-wet silhouette and solid surface geometry\n"
        <<"analytic_cases="<<analytic<<" seeded_cuts="<<seeded<<" max_normalized_error="<<worst<<"\n";
}

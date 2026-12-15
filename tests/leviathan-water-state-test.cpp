#include "../src/leviathan-flow.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
int main(){
    const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
    int invalid=0;
    auto reject=[&](LocalWater w){
        const auto before=w.velocity;WaterFlow flow;flow.pressureImpulse[0]=.125;const auto pressure=flow.pressureImpulse;
        assert(!w.validMetadata()&&!w.sample({0,-12,0})&&!WaterFlow::valid(w));
        assert(!flow.project(w).accepted&&!flow.advance(w).accepted);
        assert(!flow.step(w)&&!flow.transport(w,Step));
        assert(w.velocity==before&&flow.pressureImpulse==pressure);++invalid;
    };
    for(double x:{nan,inf,-inf})for(int a=0;a<3;++a){LocalWater w;w.origin[a]=x;reject(w);}
    for(double x:{0.,-1.,nan,inf,1e-320,1e200}){LocalWater w;w.cellSize=x;reject(w);}
    for(double x:{0.,-1.,nan,inf,1000.}){LocalWater w;w.density=x;reject(w);}
    for(double x:{0.,-1.,nan,inf,1e-320,8201.}){LocalWater w;w.cellMass=x;reject(w);}
    LocalWater w;w.velocity[LocalWater::index(5,5,5)].x=nan;
    assert(!w.sample({0,-12,0})&&!WaterFlow::valid(w));
    LocalWater extreme(2.,{-1e308,-24,-12});assert(extreme.validMetadata());assert(!extreme.sample({1e308,-12,0}));
    int valid=0;
    for(double h:{.01,2.,10.})for(double rho:{998.2,1025.,1030.}){
        LocalWater a(h,{-6*h,-12*h,-6*h},rho);assert(a.validMetadata()&&WaterFlow::valid(a));
        for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x){
            a.velocity[LocalWater::index(x,y,z)]={.01*x,.02*y,.03*z};
        }
        for(int i=0;i<100;++i){
            Vec q{.1+(i%10),.2+(i%9),.3+(i%8)};const auto s=a.sample(a.origin+(q+Vec{.5,.5,.5})*h);
            assert(s&&length(s->velocity-Vec{q.x*.01,q.y*.02,q.z*.03})<1e-14);
            double sum=0.,im=0.;for(double k:s->weight){sum+=k;im+=k*k/a.cellMass;}
            assert(std::abs(sum-1.)<1e-14&&im==s->inverseMass);++valid;
        }
    }
    std::cout<<"PASS invalid metadata="<<invalid<<" transactional rejection cases; valid affine samples="<<valid<<"; nonfinite stencil and coordinate overflow rejected\n";
}

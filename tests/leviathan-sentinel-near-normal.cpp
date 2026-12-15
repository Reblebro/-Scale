// Numerical regression for near-normal shear projection, not a new drag model.
#include "../src/leviathan-surface-shear.hpp"
#include <iostream>
#include <iomanip>
#include <random>
#include <string_view>
using namespace leviathan;
namespace {
void need(bool b,const char* why){if(!b)throw std::runtime_error(why);}
Vec referenceTangent(Vec velocity,Vec normal){
    long double nn=0,d=0;
    for(int a=0;a<3;++a){nn+=(long double)normal[a]*normal[a];d+=(long double)velocity[a]*normal[a];}
    Vec t;
    for(int a=0;a<3;++a)t[a]=double((long double)velocity[a]-d/nn*normal[a]);
    return t;
}
}
int main(int argc,char** argv){try{
    bool strict=argc==2&&std::string_view(argv[1])=="--strict";
    std::mt19937 rng(0x53454e54);auto u=[&](){return 2.*double(rng())/rng.max()-1.;};
    unsigned cases=0,rejected=0,active=0,spurious=0;double maxError=0,maxNormal=0,maxP=0;
    for(int i=0;i<200;++i){
        const Vec raw{u(),u(),u()};if(length(raw)<.1)continue;
        const Vec n=unit(raw),t=unit(cross(n,std::abs(n.x)<.8?Vec{1,0,0}:Vec{0,1,0}));
        for(double speed:{2.,80.})for(double fraction:{0.,1e-16,1e-14,1e-12,1e-10,1e-8,1e-4}){
            RigidSwimBody b;LocalWater w;
            b.body.velocity=n*speed+t*(speed*fraction);
            const auto before=b;auto old=w;
            const ShearSurface s{{},raw,.8,1.,.001,.001};
            auto sample=w.sample(b.body.position);need(bool(sample),"fixture sample");
            const auto tangent=referenceTangent(b.body.velocity,raw);
            const double slip=length(tangent);
            const double inv=1./b.body.mass+sample->inverseMass;
            const double expectedMag=slip/inv*(-std::expm1(-.8*inv*Step));
            const Vec expected=slip>0?tangent*(-expectedMag/slip):Vec{};
            const auto P=b.body.momentum()+w.momentum();
            auto r=applySurfaceShear(b,w,std::span<const ShearSurface>(&s,1));
            ++cases;
            if(!r.accepted){
                ++rejected;
                need(b.body.velocity==before.body.velocity&&b.angularMomentum==before.angularMomentum&&w.velocity==old.velocity,"rejection mutated state");
                continue;
            }
            if(r.applied)++active;
            if(fraction==0&&r.applied)++spurious;
            maxError=std::max(maxError,length(r.bodyImpulse-expected));
            maxNormal=std::max(maxNormal,std::abs(dot(r.bodyImpulse,n)));
            maxP=std::max(maxP,length(b.body.momentum()+w.momentum()-P));
            need(r.dissipated>=0&&finite(r.bodyImpulse),"invalid passive result");
        }
    }
    std::cout<<std::setprecision(12)<<"NEAR_NORMAL cases="<<cases<<" rejected="<<rejected<<" active="<<active
        <<" pure_normal_applied="<<spurious<<" max_impulse_error_Ns="<<maxError
        <<" max_normal_impulse_Ns="<<maxNormal<<" max_P_residual_Ns="<<maxP<<"\n";
    if(strict)need(rejected==0&&spurious==0&&maxError<1e-11&&maxNormal<1e-12&&maxP<1e-9,"near-normal acceptance/analytic gate");
    std::cout<<"PASS numerical near-normal diagnostic"<<(strict?" strict":" historical")<<"\n";
}catch(const std::exception& ex){std::cerr<<"FAIL: "<<ex.what()<<"\n";return 1;}}

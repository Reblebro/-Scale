#include "../src/leviathan-solid-water.hpp"
#include <cassert>
#include <iostream>
#include <iomanip>
using namespace leviathan;
static auto account(const SolidWater& s,const LocalWater& w,const Body& b){
    Vec p=b.momentum();double e=b.energy();const auto& m=s.solidMask();
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(!m[i]&&!m[WaterFlow::neighbor(i,a,1)]){
            p[a]+=w.cellMass*w.velocity[i][a];e+=.5*w.cellMass*w.velocity[i][a]*w.velocity[i][a];
        }
    return std::pair{p,e};
}
static void boundary(const SolidWater& s,const LocalWater& w,const Body& b){
    const auto& m=s.solidMask();
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a){
        const int j=WaterFlow::neighbor(i,a,1);
        if(m[i]!=m[j])assert(w.velocity[i][a]==b.velocity[a]);
        if(m[i]&&m[j])assert(w.velocity[i][a]==0.);
    }
}
int main(){
    double maxP=0.,maxE=0.,maxDiv=0.,maxRemapP=0.,maxRemapE=0.;
    int steps=0;
    for(int axis=0;axis<3;++axis)for(double mass:{100.,20000.,1e6}){
        SolidWater s;assert(s.setBox({4,4,4},{8,8,8},{}));
        LocalWater w;Body b;b.mass=mass;b.velocity={.2,-.1,.3};
        for(int i=0;i<LocalWater::Count;++i){double x=double(i%13);w.velocity[i]={.03*x,-.02*x,.01*x};}
        assert(s.projectCoupled(w,b).accepted);
        const auto initialMask=s.solidMask();const auto orig=w.velocity;const auto bb=b;
        assert(!s.translateAndProject(w,b,axis,1,1).accepted);
        assert(s.solidMask()==initialMask&&w.velocity==orig&&b.velocity==bb.velocity&&b.position==bb.position);
        const auto [p0,e0]=account(s,w,b);
        for(int n=0;n<20;++n){
            const auto [p,e]=account(s,w,b);
            const auto r=s.translateAndProject(w,b,axis,n%2?-1:1);
            assert(r.accepted&&r.covered==16&&r.uncovered==16&&r.volume==128.);
            for(int a=0;a<3;++a)assert(r.transferred[a]==(axis==a?16:20));
            const auto [pn,en]=account(s,w,b);
            assert(length(pn-p)<1e-5&&en<=e+1e-6&&r.pressure.after<3e-8);
            assert(b.position==bb.position);
            boundary(s,w,b);++steps;
            maxP=std::max(maxP,length(pn-p0));maxE=std::max(maxE,en-e0);
            maxDiv=std::max(maxDiv,r.pressure.after);
            maxRemapP=std::max(maxRemapP,r.remapMomentumResidual);
            maxRemapE=std::max(maxRemapE,r.remapEnergyResidual);
        }
        assert(s.solidMask()==initialMask);
    }
    SolidWater wall;assert(wall.setBox({1,4,4},{5,8,8},{}));LocalWater w;Body b;
    auto mask=wall.solidMask();auto field=w.velocity;
    assert(!wall.translateAndProject(w,b,0,-1).accepted);
    assert(!wall.translateAndProject(w,b,3,1).accepted);
    assert(!wall.translateAndProject(w,b,0,2).accepted);
    assert(wall.solidMask()==mask&&w.velocity==field&&b.velocity==Vec{});
    // Matching uniform current: translation cannot invent relative motion.
    b.velocity={.4,.2,-.3};w.velocity.fill(b.velocity);
    assert(wall.projectCoupled(w,b).accepted);const Vec common=b.velocity;
    for(int i=0;i<20;++i){const auto r=wall.translateAndProject(w,b,0,i%2?-1:1);assert(r.accepted&&r.pressure.bodyImpulse==Vec{}&&b.velocity==common);boundary(wall,w,b);}
    std::cout<<std::setprecision(12)<<"PASS steps="<<steps<<" uniform=20 rollback=12 max cumulative P="<<maxP<<" N*s; max energy increase="<<maxE<<" J; max divergence="<<maxDiv<<" s^-1; remap P="<<maxRemapP<<" N*s; remap E="<<maxRemapE<<" J\n";
}

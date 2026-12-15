#include "../src/leviathan-sub-profiled-shear.hpp"
#include <cassert>
#include <iostream>
#include <iomanip>
using namespace leviathan;
static Vec momentum(const PilotedSub& h,const LocalWater& w){return h.rigid.body.momentum()+w.momentum();}
static Vec angular(const PilotedSub& h,const LocalWater& w){return h.rigid.angularMomentum+cross(h.rigid.body.position,h.rigid.body.momentum())+angularMomentumWater(w);}
static double energy(const PilotedSub& h,const LocalWater& w){return h.rigid.energy()+w.kineticEnergy();}
struct Result {ProfiledHullShear report; double p{},l{},e{};};
static Result run(double temperature,double salinity,Vec common={}){
    PilotedSub h;auto w=makeNearSurfaceWater(2.,{-12,-24,-12},temperature,salinity);assert(w);
    h.rigid.body.velocity=Vec{0,0,2}+common;w->velocity.fill(common);
    auto p=momentum(h,*w),l=angular(h,*w);double e=energy(h,*w);
    auto r=applyProfiledHullShear(h,*w,temperature,salinity);
    assert(r.accepted&&r.shear.accepted&&r.shear.applied==128);
    assert(r.shear.bodyImpulse.z<0&&r.shear.dissipated>0);
    assert(length(r.shear.bodyImpulse)<=r.flatPlateForceReference*Step);
    Result out{r,length(momentum(h,*w)-p),length(angular(h,*w)-l),std::abs(energy(h,*w)+r.shear.dissipated-e)};
    assert(out.p<1e-6&&out.l<1e-5&&out.e<1e-6);
    return out;
}
int main(){
    assert(std::abs(*hullSkinCoefficient(1e6)-.0046875)<1e-15);
    assert(std::abs(*hullSkinCoefficient(1e7)-.003)<1e-15);
    assert(std::abs(*hullSkinCoefficient(1e8)-.0020833333333333333)<1e-15);
    assert(!hullSkinCoefficient(1e5)&&!hullSkinCoefficient(1e10));
    PilotedSub sphere;sphere.halfExtent={1,1,1};
    auto g=hullShearGeometry(sphere);assert(g);
    assert(std::abs(g->area/(4*Pi)-1)<.007);
    Vec summed{};
    for(auto p:g->surfaces){
        assert(std::abs(length(p.offset)-1)<1e-12&&length(p.normal-p.offset)<1e-12);
        summed+=p.normal*p.area;
    }
    assert(length(summed)<1e-12);
    // Align the body's slip with a real curved-hull panel normal, with
    // tangential motion at floating-point scale. The same corrected
    // projection must be used in geometry and the primitive.
    PilotedSub normalHull;
    auto normalField=makeNearSurfaceWater(2.,{-12,-24,-12},20,35);assert(normalField);
    auto panels=hullShearGeometry(normalHull);assert(panels);
    const Vec n=panels->surfaces[43].normal;
    const Vec tangent=unit(cross(n,{0,1,0}));
    normalHull.rigid.body.velocity=n*2.+tangent*1e-14;
    const auto normalBefore=energy(normalHull,*normalField);
    const auto normalP=momentum(normalHull,*normalField);
    const auto normalReport=applyProfiledHullShear(normalHull,*normalField,20,35);
    assert(normalReport.accepted&&normalReport.shear.dissipated>0.);
    assert(normalReport.shear.applied<128);
    assert(length(momentum(normalHull,*normalField)-normalP)<1e-6);
    assert(std::abs(energy(normalHull,*normalField)+normalReport.shear.dissipated-normalBefore)<1e-6);
    std::cout<<"PASS near-normal curved hull panel and consistent shear projection\n";
    const auto cold=run(5,35),warm=run(30,35),fresh=run(20,0),sea=run(20,35),moving=run(20,35,{.4,.2,-.3});
    assert(cold.report.coefficient>warm.report.coefficient);
    assert(length(cold.report.shear.bodyImpulse)>length(warm.report.shear.bodyImpulse));
    assert(length(sea.report.shear.bodyImpulse-moving.report.shear.bodyImpulse)<1e-10);
    PilotedSub h;auto w=makeNearSurfaceWater(2.,{-12,-24,-12},20,35);assert(w);
    h.rigid.body.velocity={0,0,2};
    auto saved=w->velocity;auto before=h.rigid.body.velocity;
    assert(!applyProfiledHullShear(h,*w,20,0).accepted);
    assert(h.rigid.body.velocity==before&&w->velocity==saved);
    h.rigid.body.velocity={0,0,.001};
    assert(!applyProfiledHullShear(h,*w,20,35).accepted);
    h.rigid.body.position={0,-.1,0};h.rigid.body.velocity=before;
    assert(!applyProfiledHullShear(h,*w,20,35).accepted&&w->velocity==saved);
    h.rigid.body.position={100,-12,0};
    assert(!applyProfiledHullShear(h,*w,20,35).accepted&&w->velocity==saved);
    std::cout<<std::setprecision(12);
    for(auto [name,result]:std::array<std::pair<const char*,Result>,4>{{{"cold sea",cold},{"warm sea",warm},{"fresh",fresh},{"sea",sea}}}){
        auto r=result.report;
        std::cout<<name<<": Re "<<r.reynolds<<" Cf "<<r.coefficient<<" area "<<r.wettedArea
          <<" flat-plate reference N "<<r.flatPlateForceReference<<" shear impulse N*s "<<length(r.shear.bodyImpulse)
          <<" loss J "<<r.shear.dissipated<<" residual P "<<result.p<<" L "<<result.l<<" E "<<result.e<<"\n";
    }
    std::cout<<"PASS ITTC reference values, sphere geometry, actual profiled shear, temperature/salinity, common translation and fail-closed envelope\n";
}

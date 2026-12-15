#include "../src/leviathan-sub-resistance.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static Vec momentum(const PilotedSub& h,const LocalWater& w){return h.rigid.body.momentum()+w.momentum();}
static Vec angular(const PilotedSub& h,const LocalWater& w){return h.rigid.angularMomentum+cross(h.rigid.body.position,h.rigid.body.momentum())+angularMomentumWater(w);}
struct Result {double impulse{},dissipation{},pError{},lError{};};
static Result run(Vec direction,Orientation q={},Vec common={}){
    PilotedSub hull;LocalWater field;
    hull.rigid.orientation=q;
    hull.rigid.body.velocity=direction+common;
    for(auto& v:field.velocity)v=common;
    auto p=momentum(hull,field),l=angular(hull,field);
    auto report=applyHullFormResistance(hull,field);
    assert(report.accepted&&report.stations==6&&report.dissipation>0.);
    assert(dot(report.impulse,direction)<0.);
    Result result{length(report.impulse),report.dissipation,length(momentum(hull,field)-p),length(angular(hull,field)-l)};
    assert(result.pError<1e-6&&result.lError<1e-5);
    return result;
}
int main(){
    PilotedSub s;
    assert(std::abs(*hullFormArea(s,{0,0,1})-3.2)<1e-12);
    assert(std::abs(*hullFormArea(s,{1,0,0})-3.2*1.8/1.25)<1e-12);
    assert(std::abs(*hullFormArea(s,{0,1,0})-3.2*1.8/.65)<1e-12);
    const Vec direction=unit({1,1,1});
    const double expected=3.2*std::sqrt((1.8/1.25)*(1.8/1.25)/3+(1.8/.65)*(1.8/.65)/3+1./3);
    assert(std::abs(*hullFormArea(s,direction)-expected)<1e-12);
    s.rigid.orientation={0,std::sin(Pi/4),0,std::cos(Pi/4)};
    assert(std::abs(*hullFormArea(s,{1,0,0})-3.2)<1e-12);
    const auto f=run({0,0,1}),x=run({1,0,0}),y=run({0,1,0});
    assert(f.impulse<x.impulse&&x.impulse<y.impulse);
    assert(std::abs(x.impulse/f.impulse-1.8/1.25)<.02);
    assert(std::abs(y.impulse/f.impulse-1.8/.65)<.06);
    const auto translated=run({0,0,1},{},{.4,.2,-.3});
    assert(std::abs(translated.impulse-f.impulse)<1e-10);
    const auto rotated=run({1,0,0},{0,std::sin(Pi/4),0,std::cos(Pi/4)});
    assert(std::abs(rotated.impulse-f.impulse)<1e-10);
    PilotedSub idle;LocalWater field;const auto saved=field.velocity;
    assert(applyHullFormResistance(idle,field).accepted&&field.velocity==saved);
    idle.rigid.body.position.y=-.1;
    assert(!applyHullFormResistance(idle,field).accepted&&field.velocity==saved);
    idle.rigid.body.position={100,-12,0};
    assert(!applyHullFormResistance(idle,field).accepted&&field.velocity==saved);
    std::cout<<"PASS projected hull area, heading-aware form resistance, passive energy, paired momentum, common translation, wet/domain guards\n";
    std::cout<<"1 m/s impulse N*s forward="<<f.impulse<<" broadside="<<x.impulse<<" vertical="<<y.impulse
        <<" dissipation J="<<f.dissipation<<","<<x.dissipation<<","<<y.dissipation<<"\n";
    std::cout<<"max P residual N*s="<<std::max({f.pError,x.pError,y.pError,translated.pError,rotated.pError})
        <<" max L residual N*m*s="<<std::max({f.lError,x.lError,y.lError,translated.lError,rotated.lError})<<"\n";
}

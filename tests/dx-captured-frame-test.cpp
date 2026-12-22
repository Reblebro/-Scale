#include "dx-frame.hpp"
#include "dx-captured-wind.hpp"
#include <cassert>
#include <iostream>
namespace {
bool close(double a,double b,double tolerance=1e-6){return std::abs(a-b)<tolerance;}
}
int main(){
    using namespace dxframe;
    View v;v.camera={1e8+.000031,23.4,-1e8+.000042};v.near=.000002;v.far=200.;
    auto basis=aimFrame(.41,.83);v.forward=basis.forward;v.right=basis.right;v.up=basis.up;
    v.fov=.92;
    const Vec origin{1e8,23.4,-1e8};
    const auto a=capturedPosition(v,origin,{.000044,.0001,-.001},1.,0.,0.);
    const auto b=capturedPosition(v,origin,{.000088,.0001,-.001},1.,0.,0.);
    assert(close(b.x-a.x,.000044,1e-12));
    const auto right=v.right*.0004+v.forward*.002, left=v.right*(-.0004)+v.forward*.002;
    const auto pr=projectCaptured(v,1280,720,right),pl=projectCaptured(v,1280,720,left);
    assert(pr[0]>0&&pl[0]<0&&close(pr[3],.002,2e-9)&&close(pr[0],-pl[0],2e-9));
    const auto up=projectCaptured(v,1280,720,v.up*.0004+v.forward*.002);
    assert(up[1]>0&&close(up[3],.002,2e-9));
    assert(logarithmicDepth(v)&&close(capturedDepth(v,v.near),0)&&close(capturedDepth(v,v.far),1));
    assert(capturedDepth(v,.001)<capturedDepth(v,.01));
    v.near=.025;v.far=100.;assert(!logarithmicDepth(v));
    Vec rel=v.forward*2.;
    const auto clip=projectCaptured(v,1280,720,rel);
    assert(close(clip[2]/clip[3],capturedDepth(v,2.)));
    const auto cb=fromCapturedView(v,1280,720,3.0f);
    assert(cb.cameraAndTime[0]==0&&cb.cameraAndTime[1]==0&&cb.cameraAndTime[2]==0&&cb.cameraAndTime[3]==3);
    auto p=orientCaptured({1,0,0},Pi*.5,0.);assert(close(p.x,0)&&close(p.z,-1));
    auto q=orientCaptured({0,1,0},0.,Pi*.5);assert(close(q.y,0)&&close(q.z,-1));
    View invalid=v;invalid.right=v.forward;bool rejected=false;
    try{capturedBasis(invalid);}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
    View grass;grass.rustleCenter={0,0,0};grass.rustleRadius=2.;grass.rustleStrength=.25f;
    const Vec near{.5,0,0},far{50,0,0};
    const auto field=dxwind::capture(grass,0);
    const auto leaf=dxwind::bend(near,9.125f,field);
    assert(leaf.x>near.x&&leaf.y<near.y&&leaf.z==0.);
    assert(dxwind::bend(near,9.f,field)==near);
    assert(dxwind::bend(near,3.234375f,field)==near); // micro-vault tag is not wind
    assert(dxwind::bend(far,9.125f,field)==far);
    grass.rustleStrength=0;grass.weather=fieldweather::at(42,65);grass.effectTime=65;
    const auto windy=dxwind::capture(grass,3),low=dxwind::capture(grass,2);
    assert(windy.amplitude>0&&low.amplitude==0);
    const auto sway=dxwind::bend(near,9.125f,windy);
    assert(length(sway-near)>0&&length(sway-near)<.1);
    grass.submerged=true;assert(dxwind::capture(grass,3).amplitude==0);
    std::cout<<"PASS exact captured camera basis, eye-relative 44um separation, pose and native clip/log depth policy\n";
}

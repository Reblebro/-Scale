#include "../src/vr-scale-comfort.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace scalevr;
    for(int hz:{30,60,72,90,120}){
        TrackingRig rig;FractalResidence room;ComfortScale comfort;
        auto site=fractal::conform({fractal::Kind::Waystone,{0,0,0},81},[](double,double){return 0.;});
        assert(site);room.admit(*site);
        const Vec head{0,1.5,0};rig.origin={0,.004,.12};
        double floor=.004;auto origin=ComfortScale::stance(rig,head,floor);
        assert(comfort.request(rig,room,head,floor,-1));
        bool vignette=false;
        for(int i=0;i<2*hz&&comfort.active;++i){
            const auto old=rig.scale;comfort.advance(rig,room,head,floor,1./hz,true);
            assert(rig.scale<=old+1e-12&&length(ComfortScale::stance(rig,head,floor)-origin)<1e-9);
            vignette|=comfort.vignette>0;
            assert(comfort.vignette>=0&&comfort.vignette<=.64f);
        }
        assert(vignette&&!comfort.active&&!comfort.blocked&&rig.scale==fractal::RevealSize&&room.parentActive);
        // Growth must refuse the real wall when inside it, rather than hiding it.
        const auto child=room.child;assert(child);
        const double targetZ=child->center.z+.008;
        for(int i=0;i<20000&&std::abs(ComfortScale::stance(rig,head,floor).z-targetZ)>.0003;++i){
            const Vec foot=ComfortScale::stance(rig,head,floor);
            const double delta=std::clamp(targetZ-foot.z,-.00018,.00018);
            const Vec move=stepHorizontal(room,foot,rig.scale,2,delta,0.);
            rig.origin+=move;floor+=move.y;
            room.refresh(ComfortScale::stance(rig,head,floor),rig.scale);
        }
        const auto near=ComfortScale::stance(rig,head,floor);
        const double floor2=floor;
        assert(child->near(near,fractal::NestedEnter));
        assert(comfort.request(rig,room,head,floor2,-1));
        for(int i=0;i<2*hz&&comfort.active;++i)comfort.advance(rig,room,head,floor2,1./hz,true);
        assert(rig.scale==fractal::NestedSize&&room.childActive&&!comfort.blocked);
        const Vec inside=child->chamber.anchor.base+Vec{.014,.0009,.008};
        rig.origin.x+=inside.x-near.x;rig.origin.z+=inside.z-near.z;
        const double insideFloor=inside.y;
        room.refresh(ComfortScale::stance(rig,head,insideFloor),rig.scale);
        if(comfort.request(rig,room,head,insideFloor,1)){
            for(int i=0;i<2*hz&&comfort.active;++i)comfort.advance(rig,room,head,insideFloor,1./hz,true);
            assert(comfort.blocked&&rig.scale<fractal::RevealSize);
        }
        // Any tracking loss cancels rather than finishing an unobserved gesture.
        comfort.advance(rig,room,head,floor2,1./hz,false);
        assert(!comfort.active&&comfort.vignette==0);
        auto gauge=wristScaleGauge({{},{}},rig.scale,0.);
        assert(gauge.size()==27);
        for(auto v:gauge)assert(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z));
    }
    ScaleGesture gesture;std::array<std::optional<PinchHand>,2> hands;
    auto h=[](double x,double gap){return PinchHand{{x,0,0},{x,gap,0},{{x,0,0},{}}};};
    hands={h(-.15,.01),h(.15,.01)};assert(!gesture.hands(hands));
    hands={h(-.15,.06),h(.15,.06)};assert(!gesture.hands(hands));
    hands={h(-.15,.01),h(.15,.01)};assert(!gesture.hands(hands));
    hands={h(-.22,.01),h(.22,.01)};assert(gesture.hands(hands)==1&&!gesture.hands(hands));
    hands={h(-.22,.06),h(.22,.06)};assert(!gesture.hands(hands));
    hands={h(-.22,.01),h(.22,.01)};assert(!gesture.hands(hands));
    hands={h(-.13,.01),h(.13,.01)};assert(gesture.hands(hands)==-1);
    gesture.clear();assert(!gesture.thumbstick(0,.9,true));
    assert(!gesture.thumbstick(0,0,true));assert(gesture.thumbstick(0,.9,true)==1);
    assert(!gesture.thumbstick(0,.9,true)&&!gesture.thumbstick(0,0,false));
    assert(vignetteAlpha(0,.64)==0&&vignetteAlpha(1,.64)==.64);
    std::cout<<"PASS comfort scale at five cadences, pivot/collision, release/reacquire pinch and thumbstick, finite wrist gauge\n";
}

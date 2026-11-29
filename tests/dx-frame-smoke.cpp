#include "../src/dx-frame.hpp"
#include "../src/dx-geometry-bridge.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

bool approx(float a,float b,float eps=0.0007f){return std::abs(a-b)<eps;}
template<class Fn>bool throws(Fn fn){try{fn();}catch(const std::invalid_argument&){return true;}return false;}

int main(){
    using namespace dxframe;
    static_assert(sizeof(FrameConstants)==256);
    View v{};
    v.camera={0,0,0};v.forward={0,0,1};v.up={0,1,0};
    v.near=1;v.far=100;v.fov=1;v.fog=10;v.sky={.1f,.2f,.3f};
    const Matrix view=cameraMatrix(v.camera,v.forward,v.up);
    const auto proj=projection(1,2,1,100);
    auto vp=product(view,proj);
    auto center=transform({0,0,2,1},vp);
    assert(approx(center[0],0)&&approx(center[1],0)&&approx(center[3],2));
    assert(approx(center[2]/center[3],50.0f/99.0f));
    auto near=transform({0,0,1,1},vp);
    auto far=transform({0,0,100,1},vp);
    assert(approx(near[2]/near[3],0));
    assert(approx(far[2]/far[3],1));
    auto right=transform({2,0,2,1},vp);
    assert(approx(right[0]/right[3],0.5f));
    auto behind=transform({0,0,-1,1},vp);
    assert(behind[3]<0);
    v.camera={3,4,-2};v.forward=unit(Vec{-1,-.2,1.7});
    v.up={0,1,0};
    auto translated=cameraMatrix(v.camera,v.forward,v.up);
    auto relative=transform({3,4,-2,1},translated);
    assert(approx(relative[0],0)&&approx(relative[1],0)&&approx(relative[2],0)&&approx(relative[3],1));
    const auto cb=fromView(v,1920,1080,3.5f);
    assert(approx(cb.cameraAndTime[0],3));
    assert(approx(cb.cameraAndTime[3],3.5f));
    assert(approx(cb.fogAndExposure[1],10));
    assert(approx(cb.sunAndAmbient[3],v.ambient));
    assert(throws([&](){projection(1,0,.1,100);}));
    assert(throws([&](){projection(1,2,10,1);}));
    assert(throws([&](){fromView(v,1,0,0);}));
    assert(throws([&](){cameraMatrix({}, {}, {0,1,0});}));
    assert(throws([&](){cameraMatrix({std::numeric_limits<double>::infinity(),0,0}, {0,0,1}, {0,1,0});}));
    v.sky.r=std::numeric_limits<float>::quiet_NaN();
    assert(throws([&](){fromView(v,1280,720,0);}));
    v.sky.r=0.1f;
    v.forward={0,1,0}; // looking straight up must remain valid
    const auto upView=cameraMatrix(v.camera,v.forward,{0,1,0});
    for(float e:upView.m)assert(std::isfinite(e));
    for(float t: {0.f,1.f,360.f}){
        const View preview=previewView(t);
        auto frame=fromView(preview,1024,768,t);
        for(auto value:frame.viewProjection)assert(std::isfinite(value));
    }
    Geometry g;
    g.points={
      ::Vertex{-1,-.5f,.5f,0,1,0,0,0,3,.2f,.4f,.6f},
      ::Vertex{ 1,-.5f,.5f,0,1,0,1,0,3,.2f,.4f,.6f},
      ::Vertex{ 0, .5f,.5f,0,1,0,0,1,3,.2f,.4f,.6f}
    };
    auto packed=dxbridge::pack(g);
    assert(packed.triangles.size()==3 && !packed.discarded);
    std::cout<<"PASS DX11/DX12 shared camera, depth, alignment, fog and view matrices\n";
}

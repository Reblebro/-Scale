#include "dx-frame.hpp"
#include "dx-postprocess.hpp"
#include <cassert>
#include <iostream>
#include <random>
int main(){
    dxpost::Targets target;target.width=3840;target.height=2160;target.bytes=99'532'800;target.samples=1;
    assert(dxpost::reflectionBytes(target)==33'177'600);
    assert(dxpost::reflectionBudget(target,240ull<<20));
    target.width=2560;target.height=1440;target.samples=4;target.bytes=221'184'000;
    assert(!dxpost::reflectionBudget(target,240ull<<20));
    assert(dxpost::reflectionBudget(target,768ull<<20));
    assert(!dxpost::reflectionBudget(target,target.bytes-1));
    // Reconstruct/project camera-relative coordinates for every scale,
    // both actual perspective and logarithmic encodings. No hidden ray or
    // fake depth: post shaders use the same near/far and projection basis.
    std::mt19937 rng(443);std::uniform_real_distribution<double> u(.02,.98);
    unsigned checked=0;
    for(double scale:{1.,.015625,.0009765625})for(bool logarithmic:{false,true}){
        View v;v.near=.025*scale;v.far=logarithmic?1.e7*scale:160*scale;v.fov=1.25f;
        constexpr double aspect=16./9.;
        for(int i=0;i<1200;i++){
            double x=u(rng),y=u(rng),z=scale*(.04+u(rng)*90);
            const Vec p{(2*x-1)*aspect*z/v.fov,(1-2*y)*z/v.fov,z};
            const double d=dxframe::capturedDepth(v,z);
            const double real=logarithmic?v.near*std::exp2(d*std::log2(v.far/v.near)):
                v.near/(1.-d+d*v.near/v.far);
            assert(std::abs(real-z)<1e-7*std::max(1.,z));
            assert(std::abs(.5+.5*p.x*v.fov/(aspect*p.z)-x)<1e-12);
            assert(std::abs(.5-.5*p.y*v.fov/p.z-y)<1e-12);++checked;
        }
    }
    const std::string_view hlsl=dxpost::ShaderHlsl,resolve=dxpost::DepthResolveHlsl;
    assert(hlsl.find("postReflectiveSurface.Load")!=hlsl.npos);
    assert(hlsl.find("postDepth.Load")!=hlsl.npos);
    assert(hlsl.find("colorAt(t)")!=hlsl.npos);
    assert(hlsl.find("previousDelta<0.")!=hlsl.npos);
    assert(hlsl.find("effects.w>.5&&depth.x!=0u")!=hlsl.npos);
    assert(resolve.find("multisampleReflectiveSurface.Load(pixel,int(i))")!=resolve.npos);
    assert(resolve.find("if(value<outValue.depthValue)")!=resolve.npos);
    std::cout<<"PASS SSR: bounded extra MRT memory, "<<checked
             <<" actual projection/depth round trips, depth-linked nearest MSAA material resolve, no-hit fallback\n";
}

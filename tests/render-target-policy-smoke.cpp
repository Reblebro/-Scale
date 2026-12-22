#include "../src/render-target-policy.hpp"
#include <cassert>
#include <iostream>
using graphicsbackend::planTargets;
int main(){
    using graphicsbackend::canopyAtlasSize;
    assert(canopyAtlasSize(5,16384)==4096 && canopyAtlasSize(5,2048)==2048);
    assert(canopyAtlasSize(5,1024)==768 && canopyAtlasSize(5,767)==384);
    assert(canopyAtlasSize(5,383)==0 && canopyAtlasSize(0,16384)==0);
    assert(canopyAtlasSize(1,16384)==384);
    using graphicsbackend::PresetRenderPercents;
    auto low=planTargets(1920,1080,PresetRenderPercents[0],8192,8192,4,0);
    auto high=planTargets(1920,1080,PresetRenderPercents[2],8192,8192,4,1);
    auto ultra=planTargets(1920,1080,PresetRenderPercents[3],8192,8192,4,3);
    assert(low.width==1344 && low.height==756 && low.effectivePercent==70);
    assert(high.width==1920 && high.height==1080 && high.effectivePercent==100);
    assert(ultra.width==3840 && ultra.height==2160 && ultra.effectivePercent==200 && ultra.samples==4);
    ultra=planTargets(1920,1080,200,8192,2048,4,3);
    assert(ultra.width==3840 && ultra.height==2160 && ultra.samples==1);
    ultra=planTargets(1920,1080,200,2048,2048,4,3);
    assert(ultra.width==2048 && ultra.height==1152 && ultra.driverLimited);
    ultra=planTargets(7680,4320,200,32768,32768,8,4);
    assert(ultra.width==7680 && ultra.height==4320 && ultra.driverLimited && ultra.samples==1);
    auto enormous=planTargets(50000,30000,200,32768,32768,8,4);
    assert(std::int64_t(enormous.width)*enormous.height<=graphicsbackend::MaxScenePixels);
    assert(enormous.width<=32768 && enormous.height<=32768 && enormous.driverLimited);
    // Exact texture dimensions and aspect ratio are retained when supported.
    auto p=planTargets(2560,1440,200,16384,16384,8,4);
    assert(p.width==5120 && p.height==2880 && p.samples==2);
    assert(p.effectivePercent==200 && !p.driverLimited);
    // Drivers with a smaller max texture size never receive an invalid FBO.
    p=planTargets(2560,1440,200,4096,4096,8,4);
    assert(p.width==4096 && p.height==2304);
    assert(p.effectivePercent==160 && p.driverLimited);
    // Supersampling and MSAA are bounded independently. An unavailable MSAA
    // renderbuffer falls back to the ordinary scene target, not bad allocations.
    p=planTargets(1920,1080,100,8192,1024,8,4);
    assert(p.width==1920 && p.height==1080 && p.samples==1);
    p=planTargets(1920,1080,100,8192,8192,8,4);
    assert(p.samples==8);
    p=planTargets(3840,2160,200,16384,16384,8,4);
    assert(p.samples==1); // 33M pixels * 2 > 40M sample-pixel budget
    p=planTargets(1,1,25,1,1,1,5);
    assert(p.width>=1 && p.height>=1 && p.samples==1);
    p=planTargets(1,4096,200,1024,1024,8,4);
    assert(p.width==1 && p.height==1024 && p.effectivePercent==25 && p.driverLimited);
    // Failed compositions are remembered only for their failing settings;
    // the request itself is immutable and another setting can be retried.
    graphicsbackend::TargetFailureLatch failures;
    const graphicsbackend::TargetKey a{2560,1440,200,4,2,1,1};
    auto b=a;b.hdr=0;
    assert(!failures.blocked(a));failures.fail(a);
    assert(failures.blocked(a) && !failures.blocked(b));
    failures.reset();assert(!failures.blocked(a));
    std::cout<<"PASS: GPU target size clamps, MSAA budget, immutable settings and failure latch\n";
}

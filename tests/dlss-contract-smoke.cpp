#include "../src/dlss-integration.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){
    dlss::Context context{};
    dlss::Frame frame{};
    assert(dlss::validate(context,frame)==dlss::Status::UnsupportedBackend);
    context.backend=dlss::Backend::Vulkan;
    assert(dlss::validate(context,frame)==dlss::Status::VulkanUnavailable);
    context.vulkan11=true;context.nvidiaGPU=true;
    assert(dlss::validate(context,frame)==dlss::Status::MissingRuntime);
    context.streamlineInitialized=true;context.ngxFeatureReady=true;
    assert(dlss::validate(context,frame)==dlss::Status::MissingMotionVectors);
    context.motionVectorPipeline=true;
    assert(dlss::validate(context,frame)==dlss::Status::MissingResources);
    frame.sceneColor=1;frame.depth=2;frame.motionVectors=3;frame.outputColor=4;
    frame.input={1280,720};frame.output={1920,1080};frame.deltaSeconds=1./60;
    assert(dlss::validate(context,frame)==dlss::Status::Ready);
    for(unsigned n=0;n<64;n++){
        auto j=dlss::jitter(n);
        assert(std::abs(j[0])<.5 && std::abs(j[1])<.5);
        assert(j==dlss::jitter(n));
    }
    assert(dlss::jitter(0)==dlss::jitter(32));
    frame.deltaSeconds=0;
    assert(dlss::validate(context,frame)==dlss::Status::InvalidJitter);
    std::cout<<"DLSS input contract and 32-phase jitter: passed\n";
}

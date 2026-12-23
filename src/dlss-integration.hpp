#pragma once
// v0.8.1-alpha.1: Engine-side DLSS Super Resolution input contract.
// An OpenGL texture is NOT a Vulkan/Streamline buffer. Until the Vulkan
// renderer and Streamline feature are present, this contract forbids enabling
// DLSS. It can be used by a future native renderer without lying to the UI.
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ostream>
#include <string_view>

namespace dlss {
enum class Quality { Native, Quality, Balanced, Performance, UltraPerformance, DLAA };
enum class Backend { OpenGL33, Vulkan, D3D12 };
struct Extent {int width{},height{};};
struct Frame {
    Extent input{},output{};
    // Resource IDs belong to an active native backend, not OpenGL names.
    std::uint64_t sceneColor{},depth{},motionVectors{},outputColor{};
    std::uint64_t frameId{};
    double jitterX{},jitterY{},deltaSeconds{};
    bool resetHistory{},motionInRenderPixels=true;
};
struct Context {
    Backend backend=Backend::OpenGL33;
    bool streamlineInitialized=false;
    bool ngxFeatureReady=false;
    bool nvidiaGPU=false;
    bool vulkan11=false;
    bool motionVectorPipeline=false;
    bool d3d12=false;
};
enum class Status { Ready, UnsupportedBackend, VulkanUnavailable, MissingRuntime,
                    MissingMotionVectors, MissingResources, InvalidExtent, D3D12Unavailable,
                    InvalidJitter, MissingNvidiaGPU };
inline std::string_view describe(Status status) {
    switch(status){
        case Status::Ready: return "ready for DLSS SR evaluation";
        case Status::UnsupportedBackend: return "requires Vulkan/D3D renderer; active renderer is OpenGL 3.3";
        case Status::VulkanUnavailable: return "Vulkan 1.1+ device and swapchain required";
        case Status::D3D12Unavailable:return "Native D3D12 device and swapchain required";
        case Status::MissingRuntime: return "NVIDIA Streamline / NGX feature not initialized";
        case Status::MissingMotionVectors: return "scene and moving-object motion vectors unavailable";
        case Status::MissingResources: return "color, depth, motion, or output image unavailable";
        case Status::InvalidExtent: return "invalid input/output resolution";
        case Status::InvalidJitter: return "jitter or delta-time invalid";
        case Status::MissingNvidiaGPU: return "NVIDIA RTX GPU required for DLSS";
    }
    return "unknown";
}
inline Status validate(const Context& ctx, const Frame& f) {
    // This order is intentional: do not advertise readiness on an OpenGL
    // device even if an extension probe finds an NVIDIA RTX GPU.
    if(ctx.backend!=Backend::Vulkan&&ctx.backend!=Backend::D3D12)return Status::UnsupportedBackend;
    if(ctx.backend==Backend::Vulkan&&!ctx.vulkan11)return Status::VulkanUnavailable;
    if(ctx.backend==Backend::D3D12&&!ctx.d3d12)return Status::D3D12Unavailable;
    if(!ctx.nvidiaGPU)return Status::MissingNvidiaGPU;
    if(!ctx.streamlineInitialized || !ctx.ngxFeatureReady)return Status::MissingRuntime;
    if(!ctx.motionVectorPipeline)return Status::MissingMotionVectors;
    if(!f.sceneColor || !f.depth || !f.motionVectors || !f.outputColor)return Status::MissingResources;
    if(f.input.width<=0 || f.input.height<=0 || f.output.width<=0 || f.output.height<=0 ||
       f.input.width>f.output.width || f.input.height>f.output.height)return Status::InvalidExtent;
    if(!std::isfinite(f.jitterX) || !std::isfinite(f.jitterY) ||
       !std::isfinite(f.deltaSeconds) || f.deltaSeconds<=0 || f.deltaSeconds>.5 ||
       std::abs(f.jitterX)>1.0 || std::abs(f.jitterY)>1.0)return Status::InvalidJitter;
    return Status::Ready;
}
inline double halton(unsigned index,unsigned base) {
    double fraction=1.0,result=0.0;
    for(unsigned n=index;n;n/=base){fraction/=base;result+=fraction*(n%base);}
    return result;
}
// Pixel-space subpixel jitter for a temporal resolve: zero-centered with
// phase 1..32 (never use phase 0 = [0,0]). No jitter is applied to the HUD.
inline std::array<double,2> jitter(unsigned frameId) {
    const unsigned phase=1+frameId%32;
    return {halton(phase,2)-.5,halton(phase,3)-.5};
}
inline void reportReadiness(std::ostream& out) {
    const Context active{}; const Frame unspecified{};
    out<<"!Scale DLSS Super Resolution status: NOT ACTIVE\n";
    out<<"Current renderer: OpenGL 3.3 (spatial resolution scaling only)\n";
    out<<"Blocking dependency: "<<describe(validate(active,unspecified))<<"\n";
    out<<"Future Vulkan/Streamline inputs: HUD-less scene color, depth, ";
    out<<"dynamic-object and camera motion vectors, jitter, exposure, reset history, output image\n";
    out<<"Supported GPU availability alone does not enable DLSS.\n";
}
} // namespace dlss

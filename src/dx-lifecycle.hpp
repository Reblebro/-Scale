#pragma once
// Backend-neutral DirectX surface guards. These are deliberately independent
// of Windows headers so failure paths can be tested in Linux CI as well.
#include <algorithm>
#include <cstdint>

namespace dxlifecycle {
enum class Api { D3D11, D3D12 };
// Windows Server can enumerate the Microsoft Basic Render Driver without the
// DXGI software flag. Never silently use this CPU rasterizer for desktop play.
inline constexpr bool softwareAdapter(bool flagged,std::uint32_t vendor,std::uint32_t device){
    return flagged||(vendor==0x1414u&&device==0x008cu);
}
enum class Failure { None, InvalidWindow, RuntimeUnavailable, UnsupportedAdapter,
    SwapchainFailure, ShaderFailure, DeviceRemoved, DeviceReset, FenceTimeout, PresentFailure };
struct Extent {unsigned width=0, height=0;};
inline bool renderable(Extent e){return e.width>0 && e.height>0;}
inline Extent bounded(Extent e,unsigned limit=16384){
    return {std::min(e.width,limit),std::min(e.height,limit)};
}
struct SurfaceState {
    Api api;
    Extent size{};
    bool initialized=false, minimized=false, failed=false;
    unsigned generation=0;
    Failure failure=Failure::None;
    explicit SurfaceState(Api choice):api(choice){}
    void created(Extent e){size=bounded(e); initialized=renderable(size);minimized=!initialized;failed=false;failure=Failure::None;++generation;}
    // On minimized windows we do not call ResizeBuffers(0,0) or use stale RTVs.
    bool requiresResize(Extent e)const{return renderable(e) && (!initialized || size.width!=e.width || size.height!=e.height);}
    bool resized(Extent e){if(!renderable(e)){minimized=true;return false;}
        minimized=false;size=bounded(e);initialized=true;++generation;return true;}
    void fault(Failure code){failed=true;initialized=false;failure=code;}
    bool canRender()const{return initialized && !minimized && !failed;}
};
struct FrameFence {
    std::uint64_t signaled=0, completed=0;
    bool canReuse()const{return completed>=signaled;}
    void submit(std::uint64_t next){signaled=next;}
    void complete(std::uint64_t value){completed=std::max(completed,value);}
};
inline const char* describe(Failure e){switch(e){
 case Failure::None:return "none";case Failure::InvalidWindow:return "invalid native window";
 case Failure::RuntimeUnavailable:return "DirectX runtime unavailable";
 case Failure::UnsupportedAdapter:return "no compatible GPU adapter";
 case Failure::SwapchainFailure:return "swapchain creation/resize failed";
 case Failure::ShaderFailure:return "shader/pipeline creation failed";
 case Failure::DeviceRemoved:return "GPU device removed";case Failure::DeviceReset:return "GPU device reset";
 case Failure::FenceTimeout:return "GPU fence wait timed out";
 case Failure::PresentFailure:return "frame presentation failed";}
 return "unknown";}
}

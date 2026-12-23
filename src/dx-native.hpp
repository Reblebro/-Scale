#pragma once
// Windows-only native Direct3D validation renderer. This is a real swapchain
// and GPU draw path, separate from the still-OpenGL !Scale world renderer.
// No claims of full scene parity, RTX, or DLSS are made by this API.
#include "dx-lifecycle.hpp"
#include <iosfwd>
#include <filesystem>
#include <memory>
#include <string>
namespace renderpacket { struct Frame; }
namespace dxnative {
struct Options {
    dxlifecycle::Api api=dxlifecycle::Api::D3D11;
    bool warp=false;
    bool hidden=false;
    unsigned frames=180;
    unsigned width=960,height=540;
    std::filesystem::path replay,capture;
};
// Returns 0 after actual frames have been submitted/presented.
// --warp explicitly opts into the Windows CPU software adapter.
int runPreview(const Options& options,std::ostream& log);
// Builds and culls the shared DirectX preview scene without needing Windows or a GPU.
int reportScene(std::ostream& log);
// Strict native SM5 compile of the exact runtime sources, no GPU or save.
int checkShaders(std::ostream& log);
// Experimental in-memory DX12 presenter. The caller owns HWND and must
// submit, resize and destroy this object on that window's owning thread.
// It does not create a GL context, change app backend selection, or retry
// with another adapter; inspect status before treating a frame as shown.
enum class LiveStatus {
    Presented, Occluded, Suspended, Rejected, RecreateRequired, Unavailable, Faulted
};
struct LiveResult {
    LiveStatus status=LiveStatus::Unavailable;
    std::string detail;
    bool sky{},post{},hud{};
    unsigned omittedShadows{};
    bool cachedCanopyOmitted{};
    unsigned samples=1;
    unsigned sceneWidth{},sceneHeight{};
    int effectiveAA{};
    bool linearHdr{};
    bool temporalActive{},dlssActive{};
    unsigned temporalMatched{},temporalRejected{};
    unsigned upscalerState{}; // 0 off, 1 spatial fallback, 2 TSU, 3 DLSS
};
class LiveSurface {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    explicit LiveSurface(void* nativeWindow,bool warp=false);
    ~LiveSurface();
    LiveSurface(const LiveSurface&)=delete;
    LiveSurface& operator=(const LiveSurface&)=delete;
    bool available() const noexcept; // API/handle availability, not a device or Present proof
    // Queue an expected drawable size; actual DXGI resize is synchronized
    // with the next matching packet. Zero temporarily suspends submissions.
    bool resize(unsigned width,unsigned height);
    LiveResult submit(const renderpacket::Frame& frame,std::ostream& log,const std::filesystem::path& capture={});
};
}

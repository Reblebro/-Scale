#pragma once
// Windows-only native Direct3D validation renderer. This is a real swapchain
// and GPU draw path, separate from the still-OpenGL !Scale world renderer.
// No claims of full scene parity, RTX, or DLSS are made by this API.
#include "dx-lifecycle.hpp"
#include <iosfwd>
namespace dxnative {
struct Options {
    dxlifecycle::Api api=dxlifecycle::Api::D3D11;
    bool warp=false;
    bool hidden=false;
    unsigned frames=180;
    unsigned width=960,height=540;
};
// Returns 0 after actual frames have been submitted/presented.
// --warp explicitly opts into the Windows CPU software adapter.
int runPreview(const Options& options,std::ostream& log);
// Builds and culls the shared DirectX preview scene without needing Windows or a GPU.
int reportScene(std::ostream& log);
}

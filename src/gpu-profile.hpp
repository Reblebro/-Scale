#pragma once
// Optional, explicit GeForce RTX 5060 *OpenGL* tuning profile.
// This is NOT hardware ray tracing or NVIDIA DLSS; the engine is still GL 3.3.
// Profiles prioritize predictable VRAM use (the 5060 has 8 GB) and native
// clarity at 1080p/1440p. 4K uses the existing spatial upscale fallback.
#include "render.hpp"
#include <algorithm>
#include <string>

namespace graphicsbackend {
inline GraphicsOptions rtx5060OpenGLProfile(int displayWidth,int displayHeight){
    GraphicsOptions result;
    const int maxEdge=std::max(displayWidth,displayHeight);
    // Use explicit assignments so this header is standalone-testable, and
    // intentionally never applies a full Ultra/4K GPU memory preset.
    result.resolution=maxEdge>=3200?75:100;
    result.aa=maxEdge>=3200?1:(maxEdge>=2300?2:3); // FXAA / 2x MSAA / 4x MSAA
    result.shadows=maxEdge>=3200?3:4; // 1536 / 2048 shadow map
    result.rays=2;                 // existing rasterized contact lighting, NOT RTX
    result.shadowFilter=2;
    result.occlusion=maxEdge>=3200?1:2;
    result.distance=maxEdge>=3200?2:3;
    result.detail=3;
    result.foliage=3;
    result.anisotropy=4;          // 16x if supported; renderer clamps
    result.bloom=1;
    result.hdr=1;
    result.vsync=1;
    result.fps=3;                 // 60 FPS limit, adjustable in graphics settings
    return result;
}
inline const char* rtx5060ProfileDescription(int width,int height){
    const int edge=std::max(width,height);
    return edge>=3200?"4K balanced (spatial, NOT DLSS)":
           edge>=2300?"1440p high native":"1080p high native";
}
}

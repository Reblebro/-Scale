#pragma once
// Renderer-independent sizing and failure policy for the OpenGL composition
// targets.  A driver failure changes the *effective* path for a frame, never
// the player's persisted GraphicsOptions.  This can also be used when native
// Vulkan / Direct3D render targets are implemented later.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>

namespace graphicsbackend {
// One source of truth for picture preset render scales. The player's
// manually adjusted or loaded percentage is not recomputed per frame.
inline constexpr std::array<int,5> PresetRenderPercents{70,100,100,200,75};
// An 8K-sized scene is the upper allocation budget, even if a driver
// advertises a much larger maximum texture dimension.
inline constexpr std::int64_t MaxScenePixels=7680LL*4320;
// Depth atlas quality ladder, separate from the game's configured quality.
// Use whole tiers when a driver cannot represent the requested size.
inline constexpr std::array<int,6> CanopyAtlasSizes{0,384,768,1536,2048,4096};
constexpr int canopyAtlasSize(int quality,int maxTextureSize){
    const int requested=CanopyAtlasSizes[std::clamp(quality,0,5)];
    for(auto it=CanopyAtlasSizes.rbegin();it!=CanopyAtlasSizes.rend();++it)
        if(*it<=requested&&*it<=maxTextureSize)return *it;
    return 0;
}

struct TargetPlan {
    int width=1, height=1;
    int samples=1;
    int requestedPercent=100;
    int effectivePercent=100;
    bool driverLimited=false;
};

inline TargetPlan planTargets(int outputWidth,int outputHeight,int requestedPercent,
                              int maxTextureSize,int maxRenderbufferSize,
                              int maxSamples,int aa) {
    const auto dw=std::max(1,outputWidth),dh=std::max(1,outputHeight);
    const auto pct=std::clamp(requestedPercent,25,200);
    const auto wantedW=std::max<std::int64_t>(1,std::int64_t(dw)*pct/100);
    const auto wantedH=std::max<std::int64_t>(1,std::int64_t(dh)*pct/100);
    // Restrict to actual driver dimensions and bounded scene storage. Fit both axes
    // by the same ratio; clipping only the larger axis distorts the image.
    const auto limit=std::max(1,maxTextureSize);
    const double factor=std::min({1.0,double(limit)/wantedW,double(limit)/wantedH,
        std::sqrt(double(MaxScenePixels)/(double(wantedW)*double(wantedH)))});
    TargetPlan result;
    result.width=std::max(1,int(double(wantedW)*factor));
    result.height=std::max(1,int(double(wantedH)*factor));
    result.requestedPercent=pct;
    result.driverLimited=factor<1.0;
    result.effectivePercent=result.driverLimited?std::max(1,int(std::min(
        double(result.width)*100.0/dw,double(result.height)*100.0/dh))):pct;
    const int wanted=aa==2?2:(aa==3 || aa==5)?4:aa==4?8:1;
    const int rbLimit=std::max(1,maxRenderbufferSize);
    // A driver may support a large texture but smaller MSAA renderbuffers.
    if(result.width<=rbLimit && result.height<=rbLimit){
        for(int count:{2,4,8})
            if(count<=wanted && count<=maxSamples)result.samples=count;
        // Keep bounded supersampling + MSAA allocations; fall back to FXAA
        // rather than generating huge multisampled buffers.
        while(result.samples>1 && std::int64_t(result.width)*result.height*result.samples>40'000'000)
            result.samples/=2;
    }
    return result;
}

struct TargetKey {
    int outputWidth=0,outputHeight=0,requestedPercent=100;
    int aa=0,bloom=0,occlusion=0,hdr=0;
    bool operator==(const TargetKey&) const=default;
};

class TargetFailureLatch {
    TargetKey failed_{};
    bool valid_=false;
public:
    bool blocked(const TargetKey& key) const {return valid_ && failed_==key;}
    void fail(const TargetKey& key){failed_=key;valid_=true;}
    void reset(){valid_=false;}
};
} // namespace graphicsbackend

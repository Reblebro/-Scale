#pragma once
// One shared, screen-fitting three-column layout for painting, mouse hit
// testing, keyboard navigation and standalone geometry regression tests.
#include <array>
#include <algorithm>
#include <cmath>
#include "render-target-policy.hpp"

namespace graphicsui {
constexpr int Columns=3, Rows=12, Count=Columns*Rows;
constexpr int Presets=int(graphicsbackend::PresetRenderPercents.size());
inline constexpr std::array<const char*,Presets> PresetNames{"1   LOW","2   STANDARD","3   HIGH","4   ULTRA","5   PACE 120"};
constexpr float Width=1200.f, Height=665.f;
inline constexpr std::array<int,Count> VisualOrder{{
    // Display and rendering
    0,1,8,9,18,32,19,20,21,22,23,34,
    // Shadows and lighting
    3,11,13,4,10,30,31,2,16,17,28,29,
    // Scene detail and cinematic effects
    5,6,7,12,14,15,24,25,26,27,33,35
}};
inline constexpr std::array<const char*,Count> Names{{
    "3D resolution","Anti-aliasing","Bloom","Canopy shadows",
    "Volumetric sun rays","Render distance","Micro surface detail","Foliage density",
    "Vertical sync","Frame-rate limit","Ambient occlusion","Shadow distance",
    "Texture filtering","Shadow softness","Filmic tone mapping","Exposure",
    "Bloom threshold","Bloom quality","Render API (restart)",
    "Image sharpening","Color saturation","Image contrast","Gamma",
    "White balance","Film grain","Vignette","Temporal upscaler",
    "Depth of field","Bloom intensity","Bloom spread",
    "Occlusion strength","Occlusion radius","FOV relative scale",
    "Color debanding","Tone curve","Weapon particle density"
}};
// Context-sensitive guidance keeps the full grid self-explanatory without
// forcing a scrolling help pane or misleading GPU-performance promises.
inline constexpr std::array<const char*,Count> Hints{{
    "Resolution: Low 70%, High 100%, Ultra 200% (4K at 1080p). Adjust anytime.",
    "Anti-aliasing: Standard/High edge AA; MSAA uses hardware samples.",
    "Bloom: optional HDR glow around bright lights and muzzle flashes.",
    "Canopy shadows: atlas capability limits are shown; settings stay saved.",
    "Sun rays: atmospheric canopy shafts, NOT hardware ray tracing.",
    "Render distance: changes fog and visible world detail.",
    "Micro detail: Standard has close-up grain; High adds extra geological octaves.",
    "Foliage: controls leaf and undergrowth mesh density.",
    "VSync: prevents tearing; may increase input latency.",
    "FPS cap: picture presets keep your cap; PACE 120 sets a 120 cap.",
    "Ambient occlusion: more samples cost GPU time; optional.",
    "Shadow distance: longer ranges increase shadow workload.",
    "Texture filtering: sharper angled surfaces, little modern GPU cost.",
    "Shadow softness: more filter taps increase GPU cost.",
    "Filmic SDR: compresses highlights instead of clipping them.",
    "Exposure: adjusts scene brightness when filmic mapping is enabled.",
    "Bloom threshold: sets which bright pixels receive a glow.",
    "Bloom quality: higher samples reduce artifacts at extra cost.",
    "Render backend: only the active backend renders; preview APIs may fall back.",
    "Sharpen: edge-aware spatial sharpening, not DLSS.",
    "Saturation: neutral at 100%; grading without additional geometry.",
    "Contrast: neutral at 100%; retains all scene geometry.",
    "Gamma: neutral at 100%; affects midtone presentation.",
    "White balance: choose warmer or cooler scene coloration.",
    "Film grain: optional screen-space noise; disabled by default.",
    "Vignette: optional subtle corner darkening; disabled by default.",
    "DX12 temporal upscaler: DLSS if verified, otherwise TSU. No motion blur.",
    "Depth of field: optional focus-plane blur with bounded depth samples.",
    "Bloom intensity: brightness of the existing glow pass.",
    "Bloom spread: wider highlight halo; only active if bloom is enabled.",
    "Occlusion strength: depth-based contact shadow intensity.",
    "Occlusion radius: increases distance sampled by ambient occlusion.",
    "FOV scale: relative to the calibrated in-game lens; no gameplay zoom.",
    "Debanding: tiny stable dither to smooth displayed gradients.",
    "Tone curve: choose the highlight rolloff in filmic mode.",
    "Weapon FX: capped tracer/debris density independent of world detail."
}};
inline constexpr std::array<const char*,Columns> Headings{{
    "01  DISPLAY & IMAGE","02  LIGHT & SHADOW","03  DETAIL & CINEMA"
}};
struct Rect {
    float x{},y{},w{},h{};
    bool contains(float px,float py) const {
        return px>=x && py>=y && px<x+w && py<y+h;
    }
};
struct Layout { float s{},x{},y{},w{},h{}; };
inline Layout frame(float width,float height){
    // Avoid the old fixed 570px scrolling sheet; all 36 values must be
    // visible even at the test renderer's 960x540 output.
    if(!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return {};
    const float s=std::min({width/1280.f,height/720.f,2.4f});
    return {s,(width-Width*s)*.5f,(height-Height*s)*.5f,Width*s,Height*s};
}
inline int position(int option){
    for(int i=0;i<Count;++i)if(VisualOrder[i]==option)return i;
    return -1;
}
inline Rect row(Layout l,int visualIndex){
    const int column=visualIndex/Rows,index=visualIndex%Rows;
    return {l.x+(18+390*column)*l.s,l.y+(94+37*index)*l.s,374*l.s,35*l.s};
}
inline int hit(Layout l,float x,float y){
    for(int i=0;i<Count;++i)if(row(l,i).contains(x,y))return VisualOrder[i];
    return -1;
}
inline int step(int option,int delta){
    const int at=position(option);
    if(at<0)return VisualOrder[0];
    // Up/Down and wheel are vertical navigation. View/Tab explicitly
    // changes columns, so a held direction never crosses into another group.
    const int rowIndex=at%Rows;
    return VisualOrder[at+std::clamp(delta,-rowIndex,Rows-1-rowIndex)];
}
inline int column(int option){
    const int at=position(option);
    return at<0?VisualOrder[0]:VisualOrder[((at/Rows+1)%Columns)*Rows+at%Rows];
}
inline Rect preset(Layout l,int index){
    return {l.x+(22+126*index)*l.s,l.y+563*l.s,119*l.s,30*l.s};
}
inline Rect reset(Layout l){return {l.x+654*l.s,l.y+563*l.s,140*l.s,30*l.s};}
inline Rect back(Layout l){return {l.x+(Width-158)*l.s,l.y+6*l.s,143*l.s,30*l.s};}
} // namespace graphicsui

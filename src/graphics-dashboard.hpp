#pragma once
// One shared, screen-fitting three-column layout for painting, mouse hit
// testing, keyboard navigation and standalone geometry regression tests.
#include <array>
#include <algorithm>
#include <cmath>

namespace graphicsui {
constexpr int Columns=3, Rows=12, Count=Columns*Rows;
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
    "White balance","Film grain","Vignette","Camera motion blur",
    "Depth of field","Bloom intensity","Bloom spread",
    "Occlusion strength","Occlusion radius","FOV relative scale",
    "Color debanding","Tone curve","Weapon particle density"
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
    const float s=std::clamp(std::min(width/1280.f,height/720.f),.25f,2.4f);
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
    return VisualOrder[std::clamp(at+delta,0,Count-1)];
}
inline int column(int option){
    const int at=position(option);
    return at<0?VisualOrder[0]:VisualOrder[((at/Rows+1)%Columns)*Rows+at%Rows];
}
inline Rect preset(Layout l,int index){
    return {l.x+(22+126*index)*l.s,l.y+563*l.s,119*l.s,30*l.s};
}
inline Rect reset(Layout l){return {l.x+534*l.s,l.y+563*l.s,152*l.s,30*l.s};}
inline Rect back(Layout l){return {l.x+(Width-158)*l.s,l.y+6*l.s,143*l.s,30*l.s};}
} // namespace graphicsui

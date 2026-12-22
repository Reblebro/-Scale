#pragma once
#include "render.hpp"

namespace heighthud {
// Size-to-text badges for the field readout and map prompt, drawn at native output scale
// alongside the HUD. Dark teal keeps its cream ink readable even over
// white clouds. No fog sample, post-processing, or saved setting.
inline void draw(Renderer& renderer,float x,float y,float s,std::string_view label,bool mirror=false){
    const float textScale=.88f*s;
    const float width=renderer.textWidth(label,textScale)+18*s;
    renderer.rect(x-9*s,y-4*s,width,30*s,{.024f,.045f,.051f,.91f});
    const float border=x-9*s+(mirror?width-1.25f*s:0.f);
    renderer.line(border,y-3*s,1.25f*s,28*s,{.48f,.72f,.67f,.84f});
    renderer.text(x,y,label,{.99f,.91f,.78f},textScale);
}
inline void drawRight(Renderer& renderer,float right,float y,float s,std::string_view label){
    draw(renderer,right-renderer.textWidth(label,.88f*s),y,s,label,true);
}
}

#pragma once
#include "render.hpp"

namespace heighthud {
// Size-to-text badge for the field readout, drawn at native output scale
// alongside the HUD. Dark teal keeps its cream ink readable even over
// white clouds. No fog sample, post-processing, or saved setting.
inline void draw(Renderer& renderer,float x,float y,float s,std::string_view label){
    const float textScale=.88f*s;
    const float width=renderer.textWidth(label,textScale)+18*s;
    renderer.rect(x-9*s,y-4*s,width,30*s,{.024f,.045f,.051f,.91f});
    renderer.line(x-9*s,y-3*s,1.25f*s,28*s,{.48f,.72f,.67f,.84f});
    renderer.text(x,y,label,{.99f,.91f,.78f},textScale);
}
}

#pragma once

#include "render.hpp"
#include <algorithm>
#include <cmath>

// Gentle but still ominous day/night grading. It only selects sun, sky and
// ambient color; it never changes a saved graphics preset, gameplay visibility,
// render resolution, geometry, textures or the player's camera.
namespace sceniclighting {
struct Palette { Color sky{}, sunlight{}; float ambient{}; };
inline Palette at(double daylight,double twilight){
    const float day=float(std::clamp(daylight,0.,1.));
    const float dusk=float(std::clamp(twilight,0.,1.));
    const Color night{.021f,.038f,.065f};
    const Color noon{.32f,.53f,.66f};
    // Warm horizon at dawn/dusk, transitioning continuously to the
    // cooler, slightly desaturated daytime sky.
    const Color sky{(1-day)*night.r+day*noon.r+.16f*dusk,
                    (1-day)*night.g+day*noon.g+.055f*dusk,
                    (1-day)*night.b+day*noon.b+.015f*dusk};
    const Color sun{1.f+.20f*dusk,1.f-.05f*dusk,1.f-.19f*dusk};
    // Raise night fill gently so scenery remains readable, but keep real
    // shadows and preserve the nighttime horror atmosphere.
    const float ambient=std::clamp(.17f+.67f*day+.065f*dusk,.17f,.91f);
    return {sky,sun,ambient};
}
inline Palette clouded(Palette p,const fieldweather::State& weather,double daylight){
    if(!weather.active)return p;
    const float veil=float(weather.overcast)*float(.35+.65*daylight);
    p.sky={std::lerp(p.sky.r,.39f,veil*.34f),std::lerp(p.sky.g,.47f,veil*.35f),
           std::lerp(p.sky.b,.53f,veil*.36f)};
    p.sunlight={std::lerp(p.sunlight.r,.78f,veil*.46f),std::lerp(p.sunlight.g,.86f,veil*.34f),
                std::lerp(p.sunlight.b,.92f,veil*.22f)};
    p.ambient*=1.f-.11f*veil;
    return p;
}

}

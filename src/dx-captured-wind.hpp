#pragma once
#include "render.hpp"
#include <algorithm>
#include <cmath>

// Convert captured scene vertices to the same visual positions as fieldVertex.
// Shadow producer uses its own undisplaced canopy mesh and is intentionally
// untouched. Only tagged ground-cover tips move; geometry/collision is immutable.
namespace dxwind {
struct Field {
    Vec rustleCenter{};
    float radius{},strength{},directionX{},directionZ{},phase{},amplitude{};
};
inline Field capture(const View& view,int detail){
    Field f{view.rustleCenter,view.rustleRadius,view.rustleStrength};
    if(view.weather.active&&!view.submerged&&detail>=3){
        const double phase=std::remainder(view.effectTime+view.weather.shift,fieldweather::Period)*(2*Pi/fieldweather::Period);
        f.directionX=float(view.weather.direction.x);f.directionZ=float(view.weather.direction.z);
        f.phase=float(std::remainder(view.camera.x*.64+view.camera.z*.39-phase*271,2*Pi));
        f.amplitude=float(.025+.035*(view.weather.wind-.64));
    }
    return f;
}
inline float smooth(float lower,float upper,float value){
    const float t=std::clamp((value-lower)/(upper-lower),0.f,1.f);
    return t*t*(3.f-2.f*t);
}
inline Vec bend(Vec relative,float material,const Field& f){
    const float blade=material-std::floor(material);
    // Exactly the GLSL fieldVertex tag range. Vault relief, player structures,
    // coastal host tags, leaf cards and all integral layers are unaffected.
    if(!(blade>0.f&&blade<.20f)||(!(f.strength>0.f)&&!(f.amplitude>0.f)))return relative;
    float x=float(relative.x),y=float(relative.y),z=float(relative.z);
    if(f.strength>0.f&&f.radius>0.f){
        const float rx=x-float(f.rustleCenter.x),ry=y-float(f.rustleCenter.y),rz=z-float(f.rustleCenter.z);
        const float dist=std::sqrt(rx*rx+rz*rz);
        const float fall=(1.f-smooth(0.f,f.radius,dist))*(1.f-smooth(.60f,1.30f,std::abs(ry)));
        const float amount=blade*8.f*f.strength*fall;
        const float r=std::max(dist,.012f);
        x+=rx/r*amount;y-=.42f*amount;z+=rz/r*amount;
    }
    if(f.amplitude>0.f){
        const float dist=x*x+y*y+z*z;
        if(dist<900.f){
            const float air=.55f+.45f*std::sin(x*.64f+z*.39f+f.phase);
            const float tip=blade*8.f;
            const float amount=tip*tip*f.amplitude*air*(1.f-smooth(230.f,900.f,dist));
            x+=f.directionX*amount;y-=.23f*amount;z+=f.directionZ*amount;
        }
    }
    return {x,y,z};
}
}

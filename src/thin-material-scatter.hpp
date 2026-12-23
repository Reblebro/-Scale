#pragma once
#include <algorithm>
#include <cmath>
namespace thinscatter {
// One scalar optical response used by both GLSL and SM5. The optical depth
// is an authored material proxy, not a ray-traced thickness measurement.
// Wrap diffuse supplies the terminator lobe; transmission is strongest
// when the light and observer are on opposite sides of a thin surface.
inline constexpr const char* Shader=R"SCATTER(
float thinMaterialScatter(float nl,float nv,float vl,float thickness){
    float wrap=max(0.,(nl+.42)/1.42)-max(0.,nl);
    float back=max(0.,-nl);
    float forward=max(0.,-vl);
    float path=thickness/(.36+.64*abs(nv));
    float transmitted=exp(-path)*back*(.24+.76*forward*forward);
    return clamp(.36*wrap+.80*transmitted,0.,.75);
}
)SCATTER";
inline float response(float nl,float nv,float vl,float thickness){
    const float wrap=std::max(0.f,(nl+.42f)/1.42f)-std::max(0.f,nl);
    const float back=std::max(0.f,-nl),forward=std::max(0.f,-vl);
    const float path=thickness/(.36f+.64f*std::abs(nv));
    return std::clamp(.36f*wrap+.80f*std::exp(-path)*back*(.24f+.76f*forward*forward),0.f,.75f);
}
}

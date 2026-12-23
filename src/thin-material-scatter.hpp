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
    return .75*(1.-exp(-2.4*(.50*wrap+1.32*transmitted)));
}
)SCATTER";
inline float response(float nl,float nv,float vl,float thickness){
    const float wrap=std::max(0.f,(nl+.42f)/1.42f)-std::max(0.f,nl);
    const float back=std::max(0.f,-nl),forward=std::max(0.f,-vl);
    const float path=thickness/(.36f+.64f*std::abs(nv));
    return .75f*(1.f-std::exp(-2.4f*(.50f*wrap+1.32f*std::exp(-path)*back*(.24f+.76f*forward*forward))));
}
}

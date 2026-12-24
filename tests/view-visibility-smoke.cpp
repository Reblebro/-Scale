#include "../src/view-visibility.hpp"
#include "../src/witness-eye-light.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
struct Point { float x,y,z; };
int main(){
    using namespace viewvisibility;
    const std::array<Point,4> coords{{{-1,-1,-1},{1,1,1},{-1,1,0},{1,-1,0}}};
    const Sphere s=enclose(coords);
    assert(s.valid && s.center==Vec{} && s.radius>1.7 && s.radius<1.74);
    const Vec eye{},forward{0,0,-1},right{1,0,0},up{0,1,0};
    auto sees=[&](Sphere q){return visible(q,eye,forward,right,up,1.5,16./9.,.03,120.0);};
    assert(sees(placed(s,{0,0,-12},1,0,0)));
    assert(!sees(placed(s,{0,0,14},1,0,0)));
    assert(!sees(placed(s,{140,0,-12},1,0,0)));
    assert(!sees(placed(s,{0,0,-150},1,0,0)));
    assert(sees(placed(s,{0,0,-1},1,0,0)));  // near-camera meshes are always safe
    assert(sees(placed(s,{9.2,0,-11},3.,0,0))); // straddling the frustum
    assert(sees(placed(s,{0,0,-20},2.,.5,.8,0.18)));
    // Verify incline then yaw using the shader's actual column-major matrices.
    Sphere offset{{1,2,3},1,true};
    auto transformed=placed(offset,{10,0,0},2,Pi/2,Pi/2);
    assert(transformed.valid);
    assert(std::abs(transformed.center.x-6)<1e-7);
    assert(std::abs(transformed.center.y-6)<1e-7);
    assert(std::abs(transformed.center.z+2)<1e-7);
    assert(std::abs(transformed.radius-2)<1e-7);

    const Sphere invalid=enclose(std::array<Point,1>{{{NAN,0,0}}});
    assert(!invalid.valid && sees(invalid)); // safety, not disappearance
    const Sphere nanRotation=placed(s,{0,0,0},1,NAN,0);
    assert(!nanRotation.valid && sees(nanRotation));
    // A crimson pin lives only in the central cap, not the iris or socket.
    for(bool clouded:{true,false}){
        const auto pupil=witnesseye::crimsonPin(0,clouded);
        const auto iris=witnesseye::crimsonPin(clouded?.28:.42,clouded);
        const auto back=witnesseye::crimsonPin(1.4,clouded);
        assert(pupil>.8f && pupil<=1.f && iris<.001f && back<.001f);
        assert(witnesseye::crimsonPin(.10,clouded)>0.1f && witnesseye::crimsonPin(.25,clouded)==0.f);
        assert(witnesseye::emissive(clouded)<.25f);
    }
    std::cout<<"PASS conservative view culling and recessed crimson god eyes\n";
}

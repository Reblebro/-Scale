#include "../src/dlss-game-bridge.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace dlssgame;
    Size s{2,2};
    std::vector<float> color(16,1),depth(4,.5f),ray(8,0);
    const float z=float(.1/(1-.5+.5*.1/100));
    // Bottom-left ray pixel maps to top-down lower-left color.
    ray[0]=z;ray[1]=1;
    assert(applyRayShadows(color,depth,s,ray,s,{0,0},.1,100,false)==1);
    assert(color[8]==.7f&&color[11]==1&&color[0]==1&&color[12]==1);
    color.assign(16,1);ray[0]=z*2;
    assert(applyRayShadows(color,depth,s,ray,s,{0,0},.1,100,false)==0);
    ray[0]=z;depth[2]=1;
    assert(applyRayShadows(color,depth,s,ray,s,{0,0},.1,100,false)==0);
    depth[2]=.5f;
    assert(applyRayShadows(color,depth,s,ray,s,{0,.5f},.1,100,false)==0);
    assert(applyRayShadows(color,depth,s,ray,s,{0,-.5f},.1,100,false)==1);
    std::cout<<"PASS pre-NGX shadow composition: orientation, depth rejection and jitter\n";
}

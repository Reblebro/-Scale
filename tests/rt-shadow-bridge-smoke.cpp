#include "../src/rt-shadow-bridge.hpp"
#include <cassert>
#include <iostream>
int main(int argc,char** argv){
    if(argc!=2)return 2;
    rtbridge::Request r;
    r.camera={0,0,1,.01f,1,0,0,1,0,1,0,16.f/9.f,-.65f,.8f,-.4f,100};
    // Camera-relative ground and wall (camera y=2, z=-5).
    r.vertices={-12,-2,3,12,-2,3,12,-2,20, -12,-2,3,12,-2,20,-12,-2,20,
        -.8f,-2,9,.8f,-2,9,.8f,0,9, -.8f,-2,9,.8f,0,9,-.8f,0,9};
    assert(rtbridge::valid(r));
    auto p=rtbridge::transform({1,0,0},{2,3,4},2,Pi/2,0,0);
    assert(std::abs(p.x-2)<1e-8&&std::abs(p.z-2)<1e-8);
    std::vector<float> out;std::string error;
    if(!rtbridge::shadows(r,argv[1],out,error)){std::cerr<<error<<"\n";return error=="no ray-query Vulkan device"?77:1;}
    size_t hits=0,shadows=0;
    for(size_t i=0;i<out.size();i+=2){hits+=out[i]>0;shadows+=out[i+1]==1;}
    if(!hits||!shadows||out.size()!=rtbridge::Width*rtbridge::Height*2)return 1;
    // Repeat to catch command pool/resource lifetime issues.
    std::vector<float> second;
    if(!rtbridge::shadows(r,argv[1],second,error)||out!=second)return 1;
    std::cout<<"PASS game ray-shadow bridge: hits="<<hits<<" shadow="<<shadows<<" repeated deterministic output\n";
}

#include "../src/dx-material-atlas.hpp"
#include <cassert>
#include <iostream>
#include <numeric>
int main(){
    const auto a=dxmaterial::generate();
    const auto b=dxmaterial::generate();
    assert(a==b && a.size()==128*128*4);
    for(std::size_t i=3;i<a.size();i+=4)assert(a[i]==255);
    auto base=[&](unsigned tile){
        unsigned col=tile%4,row=tile/4;
        auto at=(std::size_t(row*32+16)*128+col*32+16)*4;
        return std::array<std::uint8_t,3>{a[at],a[at+1],a[at+2]};
    };
    assert(base(0)!=base(1) && base(1)!=base(2) && base(2)!=base(3));
    std::cout<<"PASS DX11/DX12 shared procedural preview atlas 128x128, deterministic RGBA8\n";
}

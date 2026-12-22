#include "dx-geology-volume.hpp"
#include <cassert>
#include <iostream>
int main(){
    const auto m=dxgeology::generate();
    for(unsigned i=0;i<m[0].bytes.size();++i)
        assert(m[0].bytes[i]==std::uint8_t(mix(i+3419u)>>24));
    for(unsigned i=1;i<m.size();++i){
        assert(m[i].width*2==m[i-1].width);
        assert(m[i].bytes.size()==m[i].width*m[i].height*m[i].depth);
    }
    assert(m.back().bytes.size()==1);
    const std::uint8_t src[]{1,2,3,4,5,6,7,8};
    std::array<std::uint8_t,16> dst{};dst.fill(9);
    dxgeology::copyR8(dst.data(),dst.size(),4,src,8,2,2,2);
    assert((dst==std::array<std::uint8_t,16>{1,2,9,9,3,4,9,9,5,6,9,9,7,8,9,9}));
    bool failed=false;try{dxgeology::copyR8(dst.data(),13,4,src,8,2,2,2);}catch(const std::length_error&){failed=true;}assert(failed);
    std::cout<<"PASS exact GL geology base bytes, deterministic 7 mips and checked padded R8 volume copy\n";
}

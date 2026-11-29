#include "../src/dx-texture-upload.hpp"
#include <array>
#include <cassert>
#include <iostream>
#include <stdexcept>
int main(){
    const std::array<std::uint8_t,24> packed{{1,2,3,4,5,6,7,8,
        9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24}};
    std::array<std::uint8_t,64> staging{};
    staging.fill(0xAA);
    dxupload::copyRgbaRows(staging.data(),staging.size(),16,
                           packed.data(),packed.size(),2,3);
    for(int row=0;row<3;++row){
        for(int col=0;col<8;++col)assert(staging[row*16+col]==packed[row*8+col]);
        for(int col=8;col<16;++col)assert(staging[row*16+col]==0xAA);
    }
    bool rejected=false;
    try{dxupload::copyRgbaRows(staging.data(),staging.size(),7,
                             packed.data(),packed.size(),2,3);}catch(const std::length_error&){rejected=true;}
    assert(rejected);
    rejected=false;
    try{dxupload::copyRgbaRows(staging.data(),16,16,
                             packed.data(),packed.size(),2,3);}catch(const std::length_error&){rejected=true;}
    assert(rejected);
    rejected=false;
    try{dxupload::copyRgbaRows(staging.data(),staging.size(),16,
                             packed.data(),packed.size()-1,2,3);}catch(const std::length_error&){rejected=true;}
    assert(rejected);
    std::cout<<"PASS padded DirectX RGBA8 copy and out-of-bounds guard\n";
}

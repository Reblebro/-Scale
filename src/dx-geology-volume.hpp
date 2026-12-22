#pragma once
// Shared base-level geology bytes used by GL's original procedural volume.
// DX12 averages each 2x2x2 block for deterministic R8 mipmaps; the GL
// driver-generated mipmap algorithm may differ by a rounding unit.
#include "math.hpp"
#include <array>
#include <cstdint>
#include <vector>
#include <limits>
#include <cstring>
#include <stdexcept>
namespace dxgeology {
inline constexpr unsigned Size=64, MipLevels=7;
struct Mip {
    unsigned width{},height{},depth{};
    std::vector<std::uint8_t> bytes;
};
inline std::vector<std::uint8_t> base(){
    std::vector<std::uint8_t> noise(Size*Size*Size);
    for(unsigned i=0;i<noise.size();++i)noise[i]=std::uint8_t(mix(i+3419u)>>24);
    return noise;
}
inline std::array<Mip,MipLevels> generate(){
    std::array<Mip,MipLevels> mips{};
    mips[0]={Size,Size,Size,base()};
    for(unsigned level=1;level<MipLevels;++level){
        const auto& prev=mips[level-1];auto& dst=mips[level];
        const unsigned n=prev.width/2,p=prev.width;
        dst={n,n,n,std::vector<std::uint8_t>(n*n*n)};
        for(unsigned z=0;z<n;++z)for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x){
            unsigned sum=0;
            for(unsigned dz=0;dz<2;++dz)for(unsigned dy=0;dy<2;++dy)for(unsigned dx=0;dx<2;++dx)
                sum+=prev.bytes[((2*z+dz)*p+2*y+dy)*p+2*x+dx];
            dst.bytes[(z*n+y)*n+x]=std::uint8_t((sum+4)/8);
        }
    }
    return mips;
}
// D3D12 copy footprints pad each row, including the final row of each slice.
inline void copyR8(void* dst,std::size_t capacity,std::size_t rowPitch,
                   const std::uint8_t* src,std::size_t count,unsigned w,unsigned h,unsigned d){
    if(!dst||!src||!w||!h||!d||rowPitch<w||w>SIZE_MAX/h||
       std::size_t(w)*h>SIZE_MAX/d||std::size_t(w)*h*d!=count||
       std::size_t(h)>SIZE_MAX/d||
       (std::size_t(h)*d-1)>(SIZE_MAX-w)/rowPitch||
       (std::size_t(h)*d-1)*rowPitch+w>capacity)
        throw std::length_error("invalid R8 padded texture extent");
    auto* bytes=static_cast<std::uint8_t*>(dst);
    for(unsigned z=0;z<d;++z)for(unsigned y=0;y<h;++y)
        std::memcpy(bytes+(std::size_t(z)*h+y)*rowPitch,src+(std::size_t(z)*h+y)*w,w);
}
}

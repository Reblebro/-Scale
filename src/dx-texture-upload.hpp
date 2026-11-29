#pragma once
// Portable row-pitch handling used by the native Direct3D texture upload.
// D3D12 row pitches are often padded; copying a packed image with one memcpy
// would silently misalign its second and subsequent rows.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
namespace dxupload {
inline void copyRgbaRows(void* destination,std::size_t dstCapacity,
                         std::size_t rowPitch,const std::uint8_t* source,
                         std::size_t sourceCapacity,std::size_t width,
                         std::size_t height){
    if(!destination || !source || !width || !height ||
       width>std::numeric_limits<std::size_t>::max()/4)
        throw std::invalid_argument("invalid RGBA8 texture dimensions/pointers");
    const auto rowBytes=width*4;
    if(rowPitch<rowBytes ||
       height-1>(std::numeric_limits<std::size_t>::max()-rowBytes)/rowPitch ||
       height>sourceCapacity/rowBytes ||
       (height-1)*rowPitch+rowBytes>dstCapacity)
        throw std::length_error("invalid padded DirectX texture upload extent");
    auto* dst=static_cast<std::uint8_t*>(destination);
    for(std::size_t row=0;row<height;++row)
        std::memcpy(dst+row*rowPitch,source+row*rowBytes,rowBytes);
}
}

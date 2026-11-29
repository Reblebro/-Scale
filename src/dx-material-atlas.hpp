#pragma once
// Portable procedural preview texture. The real !Scale material system can
// later provide the same RGBA8 contract; this does NOT replace game textures.
#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
namespace dxmaterial {
inline constexpr unsigned TileSize=32;
inline constexpr unsigned Grid=4;
inline constexpr unsigned Width=TileSize*Grid;
inline constexpr unsigned Height=TileSize*Grid;
inline constexpr unsigned BytesPerPixel=4;
using Pixels=std::array<std::uint8_t,Width*Height*BytesPerPixel>;
struct Rgb {int r,g,b;};
inline constexpr std::array<Rgb,16> Palette{{
    {95,135,72},   // grass / soil
    {133,92,59},   // tree trunks
    {55,148,81},   // leaves
    {137,144,155}, // rock
    {170,140,96},{105,119,104},{148,130,108},{80,119,125},
    {118,95,120},{119,145,95},{149,124,92},{96,109,123},
    {171,154,128},{104,132,105},{124,118,107},{135,148,142}
}};
inline std::uint32_t noise(unsigned x,unsigned y,unsigned material){
    std::uint32_t n=(x+1u)*73856093u ^ (y+7u)*19349663u ^ (material+11u)*83492791u;
    n^=n>>13;n*=1274126177u;n^=n>>16;return n;
}
inline Pixels generate(){
    Pixels pixels{};
    for(unsigned y=0;y<Height;++y)for(unsigned x=0;x<Width;++x){
        const unsigned col=x/TileSize,row=y/TileSize,material=row*Grid+col;
        const unsigned localX=x%TileSize,localY=y%TileSize;
        const auto base=Palette[material];
        const auto n=noise(localX,localY,material);
        int change=int(n%29u)-14;
        if(material==1)change+=int(localX%7u==0u?16:0); // bark grain
        if(material==2)change+=int((localX+localY)%9u==0u?15:0); // foliage
        if(material==3)change+=int(localY%11u==0u?-15:0); // stone strata
        const std::size_t pixel=(std::size_t(y)*Width+x)*BytesPerPixel;
        pixels[pixel+0]=std::uint8_t(std::clamp(base.r+change,0,255));
        pixels[pixel+1]=std::uint8_t(std::clamp(base.g+change,0,255));
        pixels[pixel+2]=std::uint8_t(std::clamp(base.b+change,0,255));
        pixels[pixel+3]=255;
    }
    return pixels;
}
}

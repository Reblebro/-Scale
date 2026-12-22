#pragma once
// Shared OpenGL RGB8 source bytes; DX12 converts to opaque RGBA8 and builds
// deterministic per-slice mips. GL keeps its original driver mip generation.
#include "render.hpp"
#include "world.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <vector>

namespace worldmaterial {
constexpr std::array<std::array<int,3>,TextureCount> palette={{
    {110,120,120},{93,147,66},{116,83,55},{117,126,128},{152,99,64},{135,113,94},{53,60,65},
    {78,102,112},{139,97,53},{73,116,58},{160,109,85},{120,104,78},{168,150,100},{160,134,189},
    {48,117,150},{68,72,76},{155,154,147},{153,93,64},{198,105,59},{124,150,153},{204,116,56},
    {122,152,148},{137,82,94},{94,116,108},{190,110,51},{255,201,93},{109,153,153},
    {96,229,193},{114,52,42},{91,117,126},{216,119,61},{145,172,181},
    {228,186,161},{177,167,159},{57,58,69},{209,151,79},{105,219,224},{165,99,77}
}};
constexpr int TextureSize=256;
inline float rnd(int x,int y,int seed) {
    return float(mix(std::uint32_t(x)*0x9e3779b9u ^ std::uint32_t(y)*0x7f4a7c15u ^ std::uint32_t(seed))&65535)/65535;
}
inline float noise(float x,float y,int grid,int seed) {
    float gx=x*grid/TextureSize,gy=y*grid/TextureSize;
    int i=int(gx),j=int(gy); float a=gx-i,b=gy-j;
    a=a*a*(3-2*a);b=b*b*(3-2*b);
    auto get=[&](int X,int Y){return rnd(X%grid,Y%grid,seed);};
    return std::lerp(std::lerp(get(i,j),get(i+1,j),a),std::lerp(get(i,j+1),get(i+1,j+1),a),b);
}
inline std::vector<std::uint8_t> baseRgb() {
    std::vector<std::uint8_t> data;
    data.reserve(TextureCount*TextureSize*TextureSize*3);
    for(int id=0;id<TextureCount;id++)for(int y=0;y<TextureSize;y++)for(int x=0;x<TextureSize;x++) {
        auto base=palette[id];
        const float fleck=rnd(x,y,id), fine=noise(x,y,18,id*8), waves=noise(x,y,4,id+41);
        const int px=x/2,py=y/2;
        const float pores=noise(x,y,46,id*17+110);
        float shade=0.77f+waves*0.23f+fine*0.11f+pores*0.12f+fleck*0.09f;
        if(id==SkinTexture)shade=0.93f+0.04f*fine+0.025f*waves+0.015f*pores;
        if(id==ClothTexture)shade=0.82f+fine*0.13f+0.055f*std::cos((px+py)*Pi/2)+0.045f*std::cos((px-py)*Pi/2);
        if(id==LeatherTexture)shade=0.70f+pores*0.12f+fine*0.14f+waves*0.09f;
        if(id==BrassTexture)shade=0.76f+fine*0.08f+0.15f*std::sin((py+0.8f*waves)*Pi/16);
        if(id==FluxTexture)shade=0.84f+fine*0.12f+0.18f*std::sin((px+py*0.5f)*Pi/16);
        if(id==RoofingTexture){
            const int course=x*3/TextureSize;
            const int tile=int(py+course*11)%43;
            const double seam=std::sin((px%43)*Pi/43);
            shade=0.74f+0.21f*seam+0.085f*fine+0.045f*pores;
            if(tile<2)shade*=0.72f;
            if(px%43<3)shade*=0.80f;
        }
        if(id==Grass || id==Leaves) {
            shade+=0.25f*(noise(x,y,22,13)-0.45f);
            if(fine>0.68f && fleck>0.5f) {base[0]+=40;base[1]+=24;}
        }
        if(id==CampTile){
            shade*=0.80f+0.18f*fine+0.12f*std::sin((py+waves*3)*float(Pi)/10);
            if(py%32<2)shade*=0.65f;
        }
        if(id==Timber) {
            shade+=0.16f*std::sin((px+waves*4)*Pi/4)-0.09f*std::sin((px+fine)*Pi/2);
        }
        if(id==Stone || id==Quartz || id==IronOre || id==CopperOre || id==Coal || id==Lodestone) {
            const float seam=std::abs(noise(x,y,6,id*11)-0.48f);
            if (seam<0.035f) shade*=0.62f;
            if (id==CopperOre && fine>0.51f && waves>0.47f) base={106,164,139};
            if (id==IronOre && fine>0.56f) base={177,109,72};
            if (id==Quartz && fine>0.48f) base={205,186,226};
            if (fleck>0.975f) shade*=1.32f;
        }
        if(id==Dirt || id==Sand || id==Clay) {
            if(fine>0.67f && fleck>0.44f) shade*=0.76f;
            if(fleck>0.947f) shade*=1.28f;
        }
        if(id==Timber || id==Quartz || id==CopperOre || id==IronOre || id==Grass || id==Leaves){
            const float grain=noise(x,y,31,id*61+18);
            shade*=0.94f+0.13f*grain;
            if((id==Quartz || id==CopperOre || id==IronOre) && fleck>0.97f)
                shade*=1.12f;
        }
        if(id==CampTile) {
            if(px%64<3 || py%64<3) shade*=0.56f;
            if(((px/64)^(py/64))!=0) shade*=0.87f;
        }
        if(id>=Copper && id!=Enamel && id!=SampleCopper && id!=SampleIron) {
            shade=0.81f+waves*0.15f+fleck*0.10f+0.08f*std::sin(px*Pi/2);
        }
        for(int i:base) data.push_back(std::uint8_t(std::clamp(int(i*shade),0,255)));
    }
    return data;
}
inline constexpr unsigned Layers=TextureCount,MipLevels=9,BytesPerPixel=4;
static_assert(TextureSize==(1u<<(MipLevels-1)) && Layers==38 && Water==14);

struct Mip {
    unsigned size{};
    std::vector<std::uint8_t> bytes;
    std::span<const std::uint8_t> layer(unsigned id) const {
        if(id>=Layers || !size || size>TextureSize ||
           bytes.size()!=std::size_t(size)*size*BytesPerPixel*Layers)
            throw std::out_of_range("invalid world material layer");
        const auto slice=std::size_t(size)*size*BytesPerPixel;
        return std::span<const std::uint8_t>(bytes).subspan(id*slice,slice);
    }
};
inline constexpr unsigned subresource(unsigned layer,unsigned mip) {
    if(layer>=Layers||mip>=MipLevels)
        throw std::out_of_range("invalid world material subresource");
    return layer*MipLevels+mip;
}

inline std::array<Mip,MipLevels> generate(std::span<const std::uint8_t> rgb) {
    constexpr std::size_t texels=std::size_t(Layers)*TextureSize*TextureSize;
    if(rgb.size()!=texels*3)throw std::length_error("invalid RGB world material extent");
    std::array<Mip,MipLevels> mips{};
    mips[0]={TextureSize,std::vector<std::uint8_t>(texels*BytesPerPixel)};
    for(std::size_t i=0;i<texels;++i){
        std::memcpy(mips[0].bytes.data()+4*i,rgb.data()+3*i,3);
        mips[0].bytes[4*i+3]=255;
    }
    for(unsigned l=1;l<MipLevels;++l){
        const Mip& src=mips[l-1]; Mip& dst=mips[l];
        const unsigned p=src.size,n=p/2;
        const auto slice=std::size_t(n)*n*4;
        dst={n,std::vector<std::uint8_t>(slice*Layers)};
        for(unsigned id=0;id<Layers;++id){
            const auto prev=src.layer(id);
            auto* out=dst.bytes.data()+slice*id;
            for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x){
                const auto i=(std::size_t(2*y)*p+2*x)*4;
                const auto j=(std::size_t(y)*n+x)*4;
                for(unsigned c=0;c<3;++c)
                    out[j+c]=std::uint8_t((prev[i+c]+prev[i+c+4]+prev[i+c+4*p]+prev[i+c+4*p+4]+2)/4);
                out[j+3]=255;
            }
        }
    }
    return mips;
}
inline std::array<Mip,MipLevels> generate(){return generate(baseRgb());}

inline void copyLayer(const Mip& mip,unsigned id,std::span<std::uint8_t> dst,std::size_t rowPitch) {
    const auto src=mip.layer(id);
    const auto row=std::size_t(mip.size)*BytesPerPixel;
    if(dst.size()<row || rowPitch<row || (mip.size-1)>(dst.size()-row)/rowPitch)
        throw std::length_error("invalid world material padded copy extent");
    for(unsigned y=0;y<mip.size;++y)
        std::memcpy(dst.data()+y*rowPitch,src.data()+y*row,row);
}

// Mirror the fallback eligibility in MaterialArrayHlsl, not all shader logic.
// Wet solid receiver tags do not select a separate texture; GL's terrain
// flag does. Sap keeps its procedural path deliberately even at low quality.
inline bool usesArray(float raw,float v,bool terrain,int quality) {
    if(!std::isfinite(raw)||raw<0||raw>=Layers)return false;
    const int id=int(raw);
    const float tag=raw-float(id);
    if(id==Water)return false;
    if(id==Quartz && !terrain && std::abs(tag-.2275390625f)<.0001f)return false;
    if(quality==3 && !terrain && tag>.229f && tag<.24f)return false;
    if(quality==3 && terrain && id==Stone && tag>.21f && tag<.226f && v>=-97.f && v<=-96.f)
        return false;
    return !terrain || !((id>=Grass && id<=Quartz && id!=CampTile)||id==Bedrock);
}
}

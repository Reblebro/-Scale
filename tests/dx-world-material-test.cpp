#include "world-material-textures.hpp"
#include <cassert>
#include <iostream>
#include <limits>

int main(){
    using namespace worldmaterial;
    const auto rgb=baseRgb();
    const auto arr=generate(rgb);
    assert(rgb.size()==7471104);
    for(unsigned id=0;id<Layers;++id){
        for(unsigned l=0;l<MipLevels;++l){
            const auto& m=arr[l]; const auto p=m.layer(id); const unsigned n=TextureSize>>l;
            assert(m.size==n && p.size()==4*n*n && subresource(id,l)==9*id+l);
            for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x){
                const auto i=(y*n+x)*4;
                assert(p[i+3]==255);
                for(unsigned c=0;c<3;++c){
                    if(!l)assert(p[i+c]==rgb[(id*n*n+y*n+x)*3+c]);
                    else {
                        const auto prev=arr[l-1].layer(id); const auto j=(2*y*(2*n)+2*x)*4+c;
                        assert(p[i+c]==(prev[j]+prev[j+4]+prev[j+8*n]+prev[j+8*n+4]+2)/4);
                    }
                }
            }
        }
    }
    constexpr unsigned row=128*4,pitch=768;
    std::vector<std::uint8_t> padded(pitch*128,0xa5);
    copyLayer(arr[1],Copper,padded,pitch);
    const auto copper=arr[1].layer(Copper);
    for(unsigned y=0;y<128;++y){
        assert(std::equal(copper.begin()+y*row,copper.begin()+(y+1)*row,padded.begin()+y*pitch));
        assert(std::all_of(padded.begin()+y*pitch+row,padded.begin()+(y+1)*pitch,
            [](std::uint8_t v){return v==0xa5;}));
    }
    auto reject=[](auto run){
        bool refused=false;
        try{run();}catch(const std::logic_error&){refused=true;}
        assert(refused);
    };
    reject([&]{copyLayer(arr[1],Layers,padded,pitch);});
    reject([&]{copyLayer(arr[1],Copper,padded,row-1);});
    reject([&]{copyLayer(arr[1],Copper,std::span<std::uint8_t>(padded).first((128-1)*pitch+row-1),pitch);});
    reject([&]{copyLayer(arr[1],Copper,padded,SIZE_MAX);});
    reject([&]{(void)generate(std::span<const std::uint8_t>(rgb).first(3));});
    reject([&]{(void)subresource(Layers,0);});
    reject([&]{(void)subresource(0,MipLevels);});
    assert(usesArray(float(Grass),.1f,false,3));
    assert(usesArray(float(CampTile),0.f,true,3));
    assert(usesArray(float(Stone)+.23f,0.f,false,2));
    assert(!usesArray(float(Stone)+.23f,0.f,false,3));
    assert(!usesArray(float(Stone)+.219f,-96.5f,true,3));
    assert(!usesArray(float(Quartz)+.2275390625f,0.f,false,1));
    assert(!usesArray(float(Grass)+.34f,0.f,true,1));
    assert(!usesArray(float(Water),0.f,false,0));
    assert(!usesArray(float(NorthSkinTexture),0.f,false,0));
    assert(!usesArray(float(LanternGlassTexture),0.f,false,0));
    assert(!usesArray(std::numeric_limits<float>::infinity(),0.f,false,0));
    assert(!usesArray(std::numeric_limits<float>::quiet_NaN(),0.f,false,0));
    assert(!usesArray(-.001f,0.f,false,0));
    std::cout<<"38-layer world material array: RGB expansion, every mip texel, padded upload and exclusions verified\n";
}

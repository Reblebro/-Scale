#include "../src/dx-world-terrain-hlsl.hpp"
#include "../src/dx-geology-volume.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <string_view>

namespace {
double phase(double point,double eye,int numerator,int denominator){
    const auto whole=static_cast<int>(std::floor(eye));
    const auto bounded=(whole%640000)%denominator;
    const auto coarse=((bounded/256)*numerator)%denominator;
    const float anchor=float((coarse*256+(bounded%256)*numerator)%denominator)/float(denominator);
    const float f=float(numerator)/float(denominator);
    const float local=(float(point-eye)+float(eye-whole))*f;
    return double(anchor)+double(local);
}
// Normalized-coordinate R8 interpolation, with source sample centers at
// (i+1/2)/64 and the existing shared repeat sampler in all three axes.
double geology(const std::vector<std::uint8_t>& bytes,double x,double y,double z){
    const int a=int(std::floor(x*64-.5)),b=int(std::floor(y*64-.5)),c=int(std::floor(z*64-.5));
    const double u=x*64-.5-a,v=y*64-.5-b,w=z*64-.5-c;
    double res=0.;
    for(int dz=0;dz<2;++dz)for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx)
        res+=double(bytes[((unsigned(c+dz)&63)*64+(unsigned(b+dy)&63))*64+(unsigned(a+dx)&63)])/255.*
             (dx?u:1.-u)*(dy?v:1.-v)*(dz?w:1.-w);
    return res;
}
}
int main(int argc,char**){
    constexpr std::string_view body=dxfractal::TerrainMaterialHlsl;
    assert(body.size()<15000 && body.find("geologyVolume.SampleGrad")!=body.npos);
    if(argc==1){
        const auto bytes=dxgeology::base();
        double worst=0.,worstR8=0.;
        for(int i=-1024;i<=1024;++i){
            const double point=i*8011.937+sin(i*.31)*.013;
            for(auto [n,d]:std::array<std::array<int,2>,15>{{{180,6400},{32,6400},{9200,6400},
                {480,6400},{1344,6400},{7040,6400},{448,6400},{3328,6400},
                {42000,64000},{1344,64000},{16000,6400},{73500,64000},{13975,10000},{9718,10000},{77380,10000}}}){
                const double a=phase(point,point-.012,n,d),b=phase(point,point+.019,n,d);
                const double ref=std::remainder(point*n/d,1.);
                worst=std::max({worst,std::abs(std::remainder(a-ref,1.)),std::abs(std::remainder(b-ref,1.))});
                const auto sample=geology(bytes,a,.381,.622);
                worstR8=std::max({worstR8,std::abs(sample-geology(bytes,ref,.381,.622)),
                    std::abs(sample-geology(bytes,b,.381,.622))});
            }
        }
        assert(worst<1e-6 && worstR8<5e-5);
        std::cout<<"PASS 30,735 signed split phases and shared R8 interpolation; max phase "<<worst
                 <<", max R8 luminance "<<worstR8<<"\n";
        return 0;
    }
    std::cout<<R"HLSL(
#define DX_FRACTAL_SHARED_GEOLOGY 1
Texture3D<float> geologyVolume : register(t2);
SamplerState geologySampler : register(s2);
)HLSL"<<body<<R"HLSL(
cbuffer Fixture : register(b0) {
   float4 wholeQuality,fineScale;
};
struct In {
    float4 position : SV_POSITION;
    float3 relative : TEXCOORD0;
    float3 normal : TEXCOORD1;
    nointerpolation float layer : TEXCOORD2;
    float2 uv : TEXCOORD3;
    float3 tint : COLOR0;
};
float4 main(In input) : SV_TARGET {
    float3 dx=ddx(input.relative),dy=ddy(input.relative);
    if(!dxTerrainUsesGeology(int(input.layer)))return float4(input.tint,1.);
    float3 albedo,normal;
    float roughness;
    dxTerrainGeology(input.relative,wholeQuality.xyz,fineScale.xyz,dx,dy,normalize(input.normal),
        input.tint,int(input.layer),input.uv,wholeQuality.w,fineScale.w,albedo,normal,roughness);
    return float4(albedo*(.35+.65*saturate(normal.y)),roughness);
}
)HLSL";
}

#include "../src/dx-fractal-world-hlsl.hpp"
#include "../src/dx-fractal-sky-hlsl.hpp"
#include "../src/shore-waterline.hpp"
#include "../src/world.hpp"
#include <cassert>
#include <iostream>
#include <string_view>

// Material ABI remains that of the actual captured OpenGL draw spans.
// This test also emits a fixture whose constants intentionally vary at
// runtime so a real HLSL compiler cannot fold the relevant branches away.
int main(int argc,char**){
    static_assert(Grass==1 && Dirt==2 && Stone==3 && Timber==8 && Leaves==9);
    static_assert(Sand==12 && Quartz==13 && Water==14 && Copper==18);
    static_assert(Door==40 && Seat==41 && Plank==43 && OpenDoor==45 && SlopedPlank==46);
    static_assert(shore_waterline::WaterTag==-128.f && shore_waterline::OpticsTag==.5f);
    constexpr std::string_view hlsl=dxfractal::WorldMaterialHlsl;
    assert(hlsl.size()>=2048 && hlsl.size()<25000);
    assert(hlsl.find("int layer=(int)rawMaterial;")!=hlsl.npos);
    const auto colorInit=hlsl.find("float3 color=sky;");
    const auto waterBranch=hlsl.find("if(layer==14){",colorInit);
    const auto commonReturn=hlsl.find("return lerp(color,sky,fog);",waterBranch);
    assert(colorInit!=hlsl.npos&&waterBranch!=hlsl.npos&&commonReturn!=hlsl.npos);
    assert(colorInit<waterBranch&&waterBranch<commonReturn);
    assert(hlsl.find("if(layer==14)return")==hlsl.npos);
    assert(hlsl.find("tag>.229 && tag<.240")!=hlsl.npos);
    constexpr std::string_view sky=dxfractal::SkyFieldHlsl;
    assert(sky.find("dxSplitPlanet")!=sky.npos && sky.size()<15000);
    assert(sky.find("debris>=0")!=sky.npos && sky.find("transmission*=cloudTransmission")!=sky.npos);
    assert(sky.find("cloudTransmission*=1.-alpha")!=sky.npos &&
           sky.find("1.-exp(-optical)")!=sky.npos &&
           sky.find("quality>=3.0?5:3")!=sky.npos);
    constexpr std::string_view air=dxfractal::AtmosphereHlsl;
    assert(air.find("dxWeatherAir")!=air.npos && air.find("SampleCmpLevelZero")!=air.npos);
    assert(hlsl.find("22592u")!=hlsl.npos && hlsl.find("dxFractalWorldSplit")!=hlsl.npos);
    for(const char* band:{"q,x,y,1.","q,x,y,3.","q,x,y,11.","q,x,y,89.","q,x,y,353."})
        assert(hlsl.find(band)!=hlsl.npos);
    assert(hlsl.find("geologyVolume.SampleGrad")!=hlsl.npos);
    assert(hlsl.find("dx*=invBody;dy*=invBody;")!=hlsl.npos);
    assert(hlsl.find("vault&&!terrainSurface&&quality>=3.0")!=hlsl.npos);
    // Mirrors the GPU integer/fine decomposition, checking every GL
    // grain band through integer crossings, positive/negative far origins,
    // and two nearby eye frames representing exactly the same world point.
    const auto phase=[](double point,double eye,unsigned k){
        const auto whole=(int)std::floor(eye);
        const auto sub=(float)(eye-whole),local=(float)(point-eye);
        const auto anchor=((unsigned(whole)&1023u)*(k&1023u))&1023u;
        const auto offset=local*float(k)+sub*float(k);
        return std::remainder(double(anchor)+std::remainder(double(offset),1024.),1024.);
    };
    double worst=0.;
    for(int i=-1024;i<=1024;++i){
        const double pt=i*1.937+std::sin(i*.31)*.013;
        for(unsigned k:{64u,192u,704u,5696u,22592u}){
            const auto a=phase(pt,pt-.012,k),b=phase(pt,pt+.019,k);
            const auto expected=std::remainder(pt*k,1024.);
            worst=std::max({worst,std::abs(std::remainder(a-expected,1024.)),
                           std::abs(std::remainder(b-expected,1024.))});
        }
    }
    assert(worst<.005);
    if(argc==1){
        std::cout<<"PASS exact modular basis and 10,245 world phase samples; max "<<worst<<" cell error\n";
        std::cout<<"PASS actual replay material/tag ABI and SM5 source size budget: "<<hlsl.size()<<" bytes\n";
        return 0;
    }
    if(argc>2)std::cout<<"#define DX_FRACTAL_SHARED_GEOLOGY 1\n";
    std::cout<<hlsl<<air<<sky<<R"HLSL(
Texture2D<float> fixtureShadow : register(t4);
SamplerComparisonState fixtureCompare : register(s4);
cbuffer Fixture : register(b0) {
    float4 eyeTime;
    float4 sunAmbient;
    float4 skyChoice;
    float4 viewFogQuality;
    float4 fineOrigin;
    float4 cloudPhase,fieldWeather,mistPhase;
};
struct Inputs {
    float4 pos : SV_POSITION;
    float3 position : TEXCOORD0;
    float3 normal : TEXCOORD1;
    nointerpolation float material : TEXCOORD2;
    float3 tint : COLOR0;
    float2 uv : TEXCOORD3;
};
float4 main(Inputs p) : SV_TARGET {
    float3 color;
    if(skyChoice.w>0.0)
        color=dxFractalSkyField(p.position,sunAmbient.xyz,skyChoice.xyz,eyeTime.w,
                                viewFogQuality.w,viewFogQuality.x,viewFogQuality.y,
                                fineOrigin.w,cloudPhase,sunAmbient.w>.05);
    else
        color=dxFractalWorldSplit(p.position,eyeTime.xyz,fineOrigin.xyz,p.normal,p.tint,p.material,p.uv,eyeTime.w,
                               sunAmbient.xyz,skyChoice.xyz,sunAmbient.w,viewFogQuality.z,
                               viewFogQuality.w);
    float3 dir=normalize(p.position);
    color+=dxCanopyAir(dir,viewFogQuality.z,p.pos.xy,fixtureShadow,fixtureCompare,
        eyeTime.xyz,sunAmbient.xyz,float3(1,0,0),float3(0,1,0),12.,8,.7,
        viewFogQuality.y,fieldWeather,mistPhase);
    return float4(dxWeatherAir(color,dir,viewFogQuality.z,sunAmbient.xyz,
                               viewFogQuality.y,fieldWeather,mistPhase),1.0);
}
)HLSL";
}

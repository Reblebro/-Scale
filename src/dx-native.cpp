#include "dx-native.hpp"
#include "thin-material-scatter.hpp"
#include "natural-world.hpp"
#include "dx-geometry-bridge.hpp"
#include "dx-preview-scene.hpp"
#include "dx-frame.hpp"
#include "dx-material-atlas.hpp"
#include "dx-texture-upload.hpp"
#include <ostream>
#include <exception>
namespace dxnative {
int reportScene(std::ostream& log){
    try{
        const auto& scene=dxscene::previewScene();
        log<<"DirectX shared scene: "<<scene.packets.size()<<" draw packets, "
           <<scene.mesh.vertices.size()<<" unique vertices, "
           <<scene.mesh.indices.size()/3<<" triangles, "
           <<scene.sourceTriangleVertices<<" source vertices, "
           <<(scene.mesh.vertices.size()*sizeof(dxbridge::Vertex)+
              scene.mesh.indices.size()*sizeof(std::uint32_t))
           <<" estimated GPU geometry bytes\n";
        for(const float t:{0.f,9.f,18.f}){
            const auto visibility=dxscene::collect(scene,dxframe::previewView(t),960,540);
            log<<"Camera t="<<t<<"s: "<<visibility.visiblePackets.size()
               <<" visible packets, "<<visibility.culledPackets<<" culled, "
               <<visibility.visibleTriangles<<" visible triangles\n";
        }
        return 0;
    }catch(const std::exception& e){
        log<<"DirectX scene preparation failed: "<<e.what()<<"\n";
        return 1;
    }
}
}
#ifndef _WIN32
namespace dxnative {
int checkShaders(std::ostream& log){log<<"Native D3DCompile requires Windows.\n";return 2;}
int runPreview(const Options&,std::ostream& log){
    log<<"Native Direct3D preview requires Windows. Game rendering remains OpenGL on Linux.\n";
    return 2;
}
struct LiveSurface::Impl {};
LiveSurface::LiveSurface(void*,bool){}
LiveSurface::~LiveSurface()=default;
bool LiveSurface::available()const noexcept{return false;}
bool LiveSurface::resize(unsigned,unsigned){return false;}
LiveResult LiveSurface::submit(const renderpacket::Frame&,std::ostream&,const std::filesystem::path&){
    return {LiveStatus::Unavailable,"Live Direct3D 12 requires Windows."};
}
}
#else
#include "dx-replay.hpp"
#include "dx-fractal-world-hlsl.hpp"
#include "dx-world-terrain-hlsl.hpp"
#include "dx-geology-volume.hpp"
#include "world-material-textures.hpp"
#include "dx-world-material-hlsl.hpp"
#include "dx-fractal-sky-hlsl.hpp"
#include "dx-water-hlsl.hpp"
#include "dx-postprocess.hpp"
#include "dx-colored-bounce.hpp"
#include "dx-temporal-motion.hpp"
#include <span>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <array>
#include <cstring>
#include <climits>
#include <chrono>
#include <cstddef>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <algorithm>
#include <vector>
#include <optional>
#undef near
#undef far
#include "dx-streamline-runtime.hpp"
using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT kBufferCount=2;
constexpr DXGI_FORMAT kPixelFormat=DXGI_FORMAT_R8G8B8A8_UNORM;
using Vertex=dxbridge::Vertex;
// Preview materials use real !Scale CPU Geometry, with a camera, sky, fog and
// sun lighting supplied by View. This is NOT the full game world renderer.
const dxbridge::IndexedResult& previewMesh(){
    return dxscene::previewScene().mesh;
}
constexpr const char* shaderSource=R"HLSL(
Texture2D materialAtlas : register(t0);
SamplerState materialSampler : register(s0);
cbuffer SceneFrame : register(b0) {
    row_major float4x4 viewProjection;
    float4 cameraAndTime;
    float4 sunAndAmbient;
    float4 fogAndExposure;
    float4 skyColor;
    float4 localRelic;
    float4 sapRelic[2];
    float4 roofCracks[2];
    float4 replaySettings; // crack strength; reserved
    float4 waterSunTint,fieldAlignment; // original 256-byte frame prefix
    float4 fieldLamps[8],fieldTints[8],fieldGates[2];
    float4 fieldBeam,fieldExtinction,fieldHost,fieldFlags;
    float4 replayWaterLow,replayWaterCurl,replayWaterChop,replayWaterFineCaustic;
    float4 replayWaterRipple,replayWaterControl,replayWaterLunar,replayWaterWeather,replayWaterMist,replayWaterSun;
    float4 lightingSources[20],lightingColors[20];
    uint4 lightingMasks[36];
    float4 lightingLimits,temporalJitter;
};
struct VSInput {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float material : TEXCOORD1;
    float3 color : COLOR;
};
struct PSInput {
    float4 position : SV_POSITION;
    float3 world : TEXCOORD2;
    float3 normal : TEXCOORD3;
    float2 uv : TEXCOORD0;
    nointerpolation float material : TEXCOORD1;
    float3 color : COLOR;
    float4 unjittered : TEXCOORD4;
    float4 previous : TEXCOORD5;
    float2 history : TEXCOORD6;
    float3 vertexLight : TEXCOORD7;
};
PSInput VSMain(VSInput input) {
    PSInput output;
    output.position=mul(float4(input.position,1.0),viewProjection);
    output.world=input.position;
    output.normal=input.normal;
    output.uv=input.uv;
    output.material=input.material;
    output.color=input.color;
    const float3 n=input.normal;
    output.vertexLight=sunAndAmbient.w*(lerp(float3(.68,.59,.51),float3(.80,.88,.98),.5+.5*n.y)+
        float3(.41,.36,.29)*waterSunTint.rgb*max(dot(n,sunAndAmbient.xyz),0.));
    output.unjittered=output.position;output.previous=output.position;output.history=float2(1.,0.);
    return output;
}
struct TemporalVertex {
    float3 position : POSITION;float3 normal : NORMAL;float2 uv : TEXCOORD0;
    float material : TEXCOORD1;float3 color : COLOR;
    float4 previousClip : TEXCOORD4;float2 history : TEXCOORD6;
};
PSInput VSTemporal(TemporalVertex input){
    PSInput output;
    output.position=mul(float4(input.position,1.),viewProjection);
    output.unjittered=output.position;
    output.position.xy+=2.*temporalJitter.xy/max(temporalJitter.zw,float2(1,1))*float2(1,-1)*output.position.w;
    output.world=input.position;output.normal=input.normal;output.uv=input.uv;
    output.material=input.material;output.color=input.color;
    const float3 n=input.normal;
    output.vertexLight=sunAndAmbient.w*(lerp(float3(.68,.59,.51),float3(.80,.88,.98),.5+.5*n.y)+
        float3(.41,.36,.29)*waterSunTint.rgb*max(dot(n,sunAndAmbient.xyz),0.));
    output.previous=input.previousClip;output.history=input.history;
    return output;
}
float4 PSMain(PSInput input) : SV_TARGET {
    float3 n=normalize(input.normal);
    float sunlight=saturate(dot(n,normalize(sunAndAmbient.xyz)));
    float3 bounce=lerp(float3(0.68,0.59,0.51),float3(0.80,0.88,0.98),0.5+0.5*n.y);
    float light=sunAndAmbient.w+(1.0-sunAndAmbient.w)*sunlight;
    // Four-by-four atlas of preview material tiles. Stay away from the tile
    // edges to prevent linear-filter bleed into a neighboring material.
    uint material=(uint)abs(input.material)%16;
    float2 tile=float2(material%4,material/4);
    float2 atlasUV=(tile+0.05+0.90*frac(input.uv))/4.0;
    float3 tex=materialAtlas.Sample(materialSampler,atlasUV).rgb;
    float3 color=saturate(input.color*lerp(float3(1,1,1),tex,0.55)*bounce*light);
    float fogDistance=length(input.world-cameraAndTime.xyz);
    float fog=saturate((fogDistance-fogAndExposure.x)/max(0.01,fogAndExposure.y-fogAndExposure.x));
    color=lerp(color,skyColor.rgb,fog);
    return float4(color,1.0);
}
)HLSL";
constexpr const char* replayPixelSource=R"HLSL(
Texture2D<float> capturedCanopyMap : register(t4);
Texture2D<float> capturedCreatureMap : register(t5);
SamplerComparisonState capturedDepthCmp : register(s1);
cbuffer ReplayShadow : register(b2) {
    CapturedShadowAtlas capturedTreeAtlas;
    CapturedShadowAtlas capturedActorAtlas;
    float4 capturedShadowOptions; // map ready flags, filter, source weight
};
cbuffer ReplayDraw : register(b1) {
    float4 cutLoInset;
    float4 cutHiMode;
    float4 worldOriginQuality;
    float4 drawFogTwoSided;
    float4 depthForward; // forward.xyz; logarithmic flag
    float4 depthRange; // near, inverse log2(far/near), reserved
    float4 wholePhase; // exactly reduced integer origin
    float4 finePhase; // captured double fractional metre
};
float3 dxLocalLight(float3 pos,float3 n,float4 source,float3 tint,float radiusSquared,float floorFacing) {
    float3 delta=source.xyz-pos;
    float d2=dot(delta,delta);
    if(radiusSquared<=0.0 || d2>=radiusSquared)return float3(0,0,0);
    float fall=1.0-d2/radiusSquared;
    float facing=floorFacing+(1.0-floorFacing)*max(0.0,dot(n,delta/max(sqrt(d2),.0001)));
    return tint*fall*fall*facing;
}
float3 dxCrackLight(float3 pos,float3 n,float4 source) {
    float3 delta=source.xyz-pos;
    float radius=source.w;
    if(radius<=0.0 || delta.y<=0.0)return float3(0,0,0);
    float lateral=length(delta.xz-float2(.27,-.18)*delta.y)/radius;
    float reach=1.0-smoothstep(radius*.85,radius*2.5,delta.y);
    float dapple=1.0-smoothstep(.14,.85,lateral);
    float facing=.18+.82*max(0.0,dot(n,dxUnit(delta,float3(0,1,0))));
    return float3(1.0,.84,.57)*replaySettings.x*dapple*dapple*reach*facing;
}
bool dxHostDiscard(float3 relative,float rawMaterial,float quality) {
    float owner=frac(rawMaterial);
    if(quality<3. || fieldFlags.x<.5 || owner<=.20 || owner>=.226)return false;
    float3 delta=relative-fieldHost.xyz;
    bool selected=owner>.21 && all(abs(delta)<float3(.63,.95,.63));
    if(fieldFlags.x==2.0&&!selected)return true;
    if(!selected)return false;
    if(fieldFlags.x==2.0 && abs(delta.x)<.23 && abs(delta.z)<.23 &&
        delta.y>-.015 && delta.y<.15)return true;
    float3 cell=floor(delta*float3(153.,181.,157.));
    float grain=frac(sin(dot(cell,float3(12.9898,78.233,39.425)))*43758.5453);
    return grain<fieldHost.w;
}
float3 dxFieldLight(float3 pos,float3 n,float microAlignmentWidth,uint lightMask,bool thinScatter,float3 scatterNormal,float3 scatterView,float3 scatterTint,float opticalDepth,float3 interiorTint,inout float3 interiorRadiance) {
    float3 light=float3(0,0,0);
    const float trailRadius2=DX_TRAIL_RADIUS_SQUARED;
    [loop] for(int j=0;j<(int)fieldFlags.z;++j){
        if((lightMask&(1u<<(uint)j))==0u)continue;
        float3 d=fieldLamps[j].xyz-pos;float d2=dot(d,d);
        float strength=fieldLamps[j].w,power=0.;
        if(strength<0. && d2<trailRadius2){
            float fall=1.0-d2/trailRadius2;
            float facing=.48+.52*max(0.0,dot(n,d/max(sqrt(d2),.001)));
            power=(-strength)*fall*fall;
            light+=fieldTints[j].rgb*power*facing;
        }else if(strength>0. && d2<30.303){
            power=strength*(1.0-d2*.033)/(1.0+d2*.4);
            light+=fieldTints[j].rgb*power;
        }
        if(thinScatter&&power>0.&&d2>1.e-16){
            float3 L=d*rsqrt(d2);
            light+=scatterTint*fieldTints[j].rgb*min(power,2.5)*thinMaterialScatter(dot(scatterNormal,L),dot(scatterNormal,scatterView),dot(scatterView,L),opticalDepth);
            interiorRadiance+=interiorTint*fieldTints[j].rgb*min(power,2.5)*1.5*
                thinMaterialInterior(dot(scatterNormal,L),dot(scatterNormal,scatterView),dot(scatterView,L),opticalDepth);
        }
    }
    [loop] for(int gateIndex=0;gateIndex<(int)fieldFlags.y;++gateIndex){
        if((lightMask&(1u<<(8u+(uint)gateIndex)))==0u)continue;
        float3 d=fieldGates[gateIndex].xyz-pos;float d2=dot(d,d);
        if(d2<30.){
            float fall=1.0-d2/30.0;
            float facing=.32+.68*max(0.0,dot(n,d/max(sqrt(d2),.001)));
            light+=float3(.13,.65,.81)*fall*fall*facing*(1.0+.09*sin(fmod(cameraAndTime.w,1200.)*2.1));
        }
    }
    if(fieldBeam.w>0.0){
        float3 scaled=pos/fieldBeam.w;
        float radius=length(scaled);float3 ray=scaled/max(radius,1.e-5);
        float alignment=dot(ray,fieldBeam.xyz),weight=0.;
        if(fieldFlags.w>.5){
            float edge=smoothstep(.78-microAlignmentWidth,.975+microAlignmentWidth,alignment);
            weight=edge*(1.0-smoothstep(.46,1.0,radius))*(1.0-.30*min(radius*radius,1.0));
        }else if(radius<1.0 && dot(pos,pos)>1.e-16){
            weight=smoothstep(.84,.965,alignment)*(1.0-radius*radius);
        }
        light+=float3(1.18,1.08,.90)*weight*(.24+.76*max(dot(n,-ray),0.0));
    }
    return light;
}
float3 dxReplayCanopyAir(float3 ray,float travel,float2 pixel){
    if(capturedShadowOptions.x<.5||replaySettings.z<.5)return float3(0,0,0);
    float2 glPixel=float2(pixel.x,replaySettings.y-pixel.y);
    return dxCanopyAir(ray,travel,glPixel,capturedCanopyMap,capturedDepthCmp,
        capturedTreeAtlas.eyeMinusCenter.xyz,capturedTreeAtlas.sunAndInvAtlas.xyz,
        capturedTreeAtlas.rightAndRadius.xyz,-capturedTreeAtlas.upAndDepthRange.xyz,
        capturedTreeAtlas.rightAndRadius.w,int(replaySettings.z),capturedShadowOptions.w,
        replaySettings.w,replayWaterWeather,replayWaterMist);
}
)HLSL"
    R"HLSL(// Match the dedicated GL fictional view-model materials, instead of
// treating the authored model and suit as generic world textures.
float3 dxViewModelMaterial(PSInput input,float3 N,int layer){
    float3 tint=input.color;
    if(layer==52)return tint*1.35;
    if(layer==46)return tint*(1.25+1.25*drawFogTwoSided.z);
    float3 V=dxUnit(-input.world,N),sun=normalize(sunAndAmbient.xyz);
    float ambient=sunAndAmbient.w;
    float broad=geologyVolume.Sample(geologySampler,float3(input.uv*.46,.39));
    float grain=geologyVolume.Sample(geologySampler,float3(input.uv*4.7,.71));
    float scratches=geologyVolume.Sample(geologySampler,float3(input.uv*float2(1.8,12.),.17));
    float facing=abs(dot(N,V));
    float key=.35+.48*max(0.,dot(N,sun))+.17*max(N.y,0.);
    float wear=smoothstep(.64,.91,scratches)*.11;
    float3 base=tint*(.73+.31*broad+.15*grain);
    if(layer==45){
        float rough=lerp(.42,.69,smoothstep(.20,.80,grain));
        float fresnel=.16+.84*pow(1.-facing,5.);
        float sheen=fresnel*(.12+.65*pow(max(0.,dot(N,dxUnit(V+sun,N))),2./(rough*rough)-1.));
        float streak=(scratches-.5)*(1.-smoothstep(.07,.30,fwidth(scratches)));
        base=base*(.40+key*1.05)+float3(.67,.72,.78)*(sheen+wear*.45+streak*.045)*(.4+.6*ambient);
    }else if(layer==47){
        base*=.55+.65*key+.12*grain;
        base+=float3(.032,.023,.016)*smoothstep(.48,.85,scratches);
    }else if(layer==49){
        float2 uv=input.uv*115.;
        float filterWidth=max(length(ddx(uv)),length(ddy(uv)));
        float braid=sin((uv.x+uv.y)*6.283185)*sin((uv.x-uv.y)*6.283185);
        braid*=1.-smoothstep(.23,.85,filterWidth);
        base=tint*(.66+.37*key+.18*broad+.14*braid);
        base+=float3(.035,.04,.052)*pow(1.-facing,3.)*.50;
    }else if(layer==50){
        float spec=pow(max(0.,dot(N,dxUnit(V+sun,N))),32.);
        base=tint*(.44+.80*key+.15*grain)+float3(.12,.14,.19)*(spec*.46+pow(1.-facing,3.)*.28);
    }else{
        base=tint*(.64+.45*key+.25*grain)+float3(.022,.025,.033)*pow(1.-facing,3.);
    }
    float3 illumination=(.40+.60*ambient).xxx;
    [loop] for(int j=0;j<(int)fieldFlags.z;++j){
        float3 delta=fieldLamps[j].xyz-input.world;float d2=dot(delta,delta);
        float strength=fieldLamps[j].w;
        if(strength<0.){
            float a=max(0.,1.-d2/DX_TRAIL_RADIUS_SQUARED);
            illumination+=float3(1.,.67,.32)*(-strength)*a*a*.40;
        }else if(d2<30.303)illumination+=float3(1.,.79,.49)*strength*(1.-d2*.033)/(1.+d2*.4)*.45;
    }
    return base*illumination;
}
)HLSL"
    R"HLSL(struct ReplayPixel { float4 color : SV_TARGET0; float4 surface : SV_TARGET1; float depth : SV_Depth; };
float4 reflectionSurface(float3 n,float weight){
    float3 right=normalize(float3(viewProjection[0][0],viewProjection[1][0],viewProjection[2][0]));
    float3 up=normalize(float3(viewProjection[0][1],viewProjection[1][1],viewProjection[2][1]));
    float3 forward=normalize(float3(viewProjection[0][3],viewProjection[1][3],viewProjection[2][3]));
    float3 viewNormal=float3(dot(n,right),dot(n,up),dot(n,forward));
    return float4(viewNormal*.5+.5,saturate(weight));
}
ReplayPixel replaySurface(PSInput input,bool frontFace) {
    float3 face=dxUnit(input.normal,float3(0,1,0));
    if(drawFogTwoSided.y>0.5 && !frontFace)face=-face;
    const float3 surfaceDx=ddx(input.world),surfaceDy=ddy(input.world);
    const float3 receiverPlane=cross(surfaceDx,surfaceDy);
    const float planeLength=length(receiverPlane);
    float3 receiver=planeLength>1.e-20?receiverPlane/planeLength:face;
    if(dot(receiver,face)<0.)receiver=-receiver;
    const float2 uvDx=ddx(input.uv),uvDy=ddy(input.uv);
    // Exact captured owner side test, in camera-relative metres. The high
    // bound is exclusive just as in the GL clipped material path.
    float3 owner=input.world-face*cutLoInset.w;
    bool inside=all(owner>=cutLoInset.xyz) && all(owner<cutHiMode.xyz);
    float microAlignmentWidth=0.;
    if(fieldBeam.w>0. && fieldFlags.w>.5){
        float3 scaled=input.world/fieldBeam.w;
        float alignment=dot(scaled/max(length(scaled),1.e-5),fieldBeam.xyz);
        microAlignmentWidth=clamp(.5*fwidth(alignment),0.,.018);
    }
    if((cutHiMode.w==1.0 && inside)||(cutHiMode.w==2.0 && !inside))discard;
    if(dxHostDiscard(input.world,input.material,worldOriginQuality.w))discard;
    ReplayPixel result;result.color=float4(0.,0.,0.,1.);result.surface=float4(.5,.5,.5,0.);
    const float distanceToEye=dot(input.world,depthForward.xyz);
    result.depth=input.position.z;
    if(depthForward.w>0.5)
        result.depth=saturate(log2(max(distanceToEye/depthRange.x,1.0))*depthRange.y);

    // Trail glass is layered over already rendered geometry. Use the
    // captured receiver plane and the original GL reflection/alpha curve.
    int layer=(int)input.material;
    bool submerged=fieldExtinction.w>.5;
    if(layer==74){
        result.color=float4(input.color*(.80+.20*sunAndAmbient.w),1.);
    }else if(layer==76){
        float radial=length(input.uv-.5)*2.;
        float coverage=1.-smoothstep(.08,1.,radial);
        result.color=float4(.012,.014,.016,coverage*coverage*clamp(input.color.r*drawFogTwoSided.z,0.,.83));
    }else if(layer==75){
        float radial=length(input.uv-.5)*2.;
        float coverage=(1.-smoothstep(.16,.99,radial))*(1.-smoothstep(.72,1.,radial));
        result.color=float4(input.color*(.40+.48*sunAndAmbient.w),coverage*saturate(drawFogTwoSided.z)*.44);
    }else if(layer==72){
        float facing=abs(dot(receiver,dxUnit(-input.world,face)));
        float rim=pow(1.0-saturate(facing),3.0);
        float fade=1.0-smoothstep(26.0,40.0,distanceToEye);
        float3 reflection=lerp(input.color*(.20+.40*sunAndAmbient.w),
                               skyColor.rgb*.70+float3(.13,.095,.064),rim);
        result.color=float4(reflection,lerp(.10,.28,rim)*fade);
    }else if(layer==48){
        float rim=pow(1.-abs(dot(face,dxUnit(-input.world,face))),3.);
        result.color=float4(lerp(input.color*.40,skyColor.rgb*.36+float3(.03,.05,.05),rim),.075+.16*rim);
    }else if(layer>=45&&layer<=52){
        result.color=float4(dxViewModelMaterial(input,face,layer),1.);
    }else if(replayWaterLow.w>.5&&layer==14){
        if(dxOmitInternalWater(input.uv,worldOriginQuality.w,submerged))discard;
        float3 wetNormal;
        float3 water=dxCapturedWater(input.world,receiver,input.uv,surfaceDx,surfaceDy,
            drawFogTwoSided.x,distanceToEye,submerged,
            submerged?float3(0,0,0):dxReplayCanopyAir(dxUnit(input.world,face),45.,input.position.xy),wetNormal);
        if(!submerged&&abs(receiver.y)>.65){
            float shoreCoverage=worldOriginQuality.w>=2.&&input.uv.y<-120.?
                smoothstep(.64,.98,saturate(input.uv.y+128.))*smoothstep(.35,.94,saturate(input.uv.x)):0.;
            result.surface=reflectionSurface(wetNormal,.80*(1.-.68*shoreCoverage));
        }
        result.color=float4(depthRange.z>0.5?max(water,float3(0,0,0)):saturate(water),1.);
    }else{
    const bool useArray=dxWorldMaterialUsesArray(input.material,input.uv,drawFogTwoSided.w>0.5,worldOriginQuality.w);
    float3 authoredTint=input.color;
    if(useArray)authoredTint*=dxSampleWorldMaterial(layer,input.uv,uvDx,uvDy,depthRange.w);
    float3 albedo,materialNormal;float materialRoughness;
    float3 color=dxFractalWorldSurface(input.world,worldOriginQuality.xyz,wholePhase.xyz,finePhase.xyz,face,authoredTint,
        input.material,input.uv,cameraAndTime.w,sunAndAmbient.xyz,skyColor.rgb,
        sunAndAmbient.w,submerged?1.e8:drawFogTwoSided.x,worldOriginQuality.w,useArray,drawFogTwoSided.w>.5,wholePhase.w,
        albedo,materialNormal,materialRoughness);
    if(layer==40){
        float3 p=float3(input.uv,input.uv.x*.31-input.uv.y*.19);
        float weather=geologyVolume.Sample(geologySampler,p*.30+float3(.17,.38,.51));
        float grain=geologyVolume.Sample(geologySampler,p*1.30+float3(.36,.10,.29));
        float pores=geologyVolume.Sample(geologySampler,p*5.8+float3(.08,.63,.32));
        float pit=1.-smoothstep(.19,.44,pores);
        float dirt=smoothstep(.52,.80,weather)*.46;
        float3 bone=input.color*(.57+.55*weather+.24*grain-.14*pit);
        albedo=lerp(bone,bone*float3(.54,.48,.40),dirt);
        materialNormal=face;
    }else if(layer==41)albedo=input.color*float3(.95,.90,.83);
    if(layer==43)albedo=input.color;
    if(layer==44){
        float3 uvw=float3(input.uv*float2(1.6,.85),.37);
        float worn=geologyVolume.Sample(geologySampler,uvw*.53);
        float nap=geologyVolume.Sample(geologySampler,uvw*float3(2.7,.24,1.));
        albedo=input.color*(.58+.30*worn+.23*nap);
    }
)HLSL"
    R"HLSL(    if(layer>=69&&layer<=71){
        float2 uv=input.uv;
        float footprint=max(length(ddx(uv)),length(ddy(uv)));
        float broad=geologyVolume.Sample(geologySampler,float3(uv*.71,.29));
        float grit=geologyVolume.Sample(geologySampler,float3(uv*5.6,.43));
        float fine=worldOriginQuality.w>=2.?geologyVolume.Sample(geologySampler,float3(uv*19.2,.61)):grit;
        float3 tint=input.color;
        if(layer==69){
            float chip=smoothstep(.73,.90,grit);
            float2 cellEdge=min(frac(uv),1.-frac(uv));
            float contact=min(cellEdge.x,cellEdge.y);
            float thickness=.012+.035*broad+.012*(grit-.5);
            float recess=(1.-smoothstep(thickness,thickness+.035,contact))*
                (.29+.71*smoothstep(.28,.73,broad+.19*grit));
            recess*=1.-smoothstep(.08,.32,footprint);
            albedo=tint*float3(.82,.81,.78)*(.74+.28*broad+.11*grit+.07*fine)*(1.-.045*chip);
            albedo=lerp(albedo,albedo*float3(.44,.48,.49),recess*.77);
        }else if(layer==70){
            float sweep=uv.x*3.8+.35*sin(uv.y*4.4+broad*2.8);
            float rings=.5+.5*cos(sweep*18.+grit*5.5);
            float knot=smoothstep(.78,.93,broad)*.18;
            float cut=1.-smoothstep(.025,.075,min(frac(uv.x*2.3),1.-frac(uv.x*2.3)));
            albedo=tint*float3(1.06,.94,.78)*(.57+.31*broad+.17*rings+.11*fine)*(1.-.20*cut-.16*knot);
        }else{
            float2 tile=uv*float2(1.75,2.85);
            tile.x+=fmod(floor(tile.y),2.)*.5;
            float2 edge=min(frac(tile),1.-frac(tile));
            float grout=1.-smoothstep(.015,.075,min(edge.x,edge.y));
            float id=frac(sin(dot(floor(tile),float2(223.6,163.9)))*39487.16);
            float scratch=.5+.5*sin((uv.x+grit*.035)*92.);
            albedo=tint*float3(.71,.78,.85)*(.75+.23*broad+.09*fine+.05*scratch);
            albedo*=lerp(.77,1.12,id);albedo=lerp(albedo,albedo*.32,grout*.88);
            if(worldOriginQuality.w>=2.)albedo+=float3(.02,.045,.028)*smoothstep(.75,.95,broad);
        }
    }
    if((layer>=53&&layer<=57)||layer==73){
        float3 p=float3(input.uv,input.uv.x*.31-input.uv.y*.19);
        float3 tint=input.color;
        if(layer==73){
            float fleck=geologyVolume.Sample(geologySampler,p*5.1+float3(.21,.17,.62));
            float ridge=geologyVolume.Sample(geologySampler,p*float3(3.1,14.2,4.7));
            float pit=geologyVolume.Sample(geologySampler,p*float3(20.,27.,19.)+float3(.31,.46,.09));
            float resolved=1.-smoothstep(.035,.16,max(length(ddx(input.uv)),length(ddy(input.uv))));
            float pores=(1.-smoothstep(.20,.46,pit))*resolved;
            albedo=tint*(.52+.35*fleck+.34*ridge-.26*pores)+float3(.10,.13,.17)*pow(1.-abs(dot(face,dxUnit(-input.world,face))),3.)*.36;
            if(worldOriginQuality.w>=2.)materialNormal=dxVaultRelief(surfaceDx,surfaceDy,face,pit*.66+ridge*.34,.025,wholePhase.w);
        }else{
            float grain=geologyVolume.Sample(geologySampler,p*1.7+float3(.14,.31,.52));
            float fine=geologyVolume.Sample(geologySampler,p*9.5+float3(.39,.11,.27));
            float broad=geologyVolume.Sample(geologySampler,p*.43);
            albedo=tint*(.76+.34*broad+.10*fine);
            if(layer==53){
                float pores=geologyVolume.Sample(geologySampler,p*32.+float3(.51,.22,.08));
                float resolved=1.-smoothstep(.018,.062,max(length(ddx(input.uv)),length(ddy(input.uv))));
                float pit=(1.-smoothstep(.21,.47,pores))*resolved;
                albedo=tint*(.72+.26*broad+.14*fine-.19*pit);
                albedo=lerp(albedo,albedo*float3(.87,.74,.68),smoothstep(.57,.82,grain)*.28);
            }else if(layer==54){
                float strand=geologyVolume.Sample(geologySampler,p*float3(19.,1.8,2.));
                float filaments=.5+.5*sin(input.uv.x*155.+grain*3.);
                filaments=lerp(filaments,.5,smoothstep(.025,.10,fwidth(input.uv.x)));
                albedo=tint*(.53+.29*strand+.17*grain+.16*filaments);
            }else if(layer==55){
                float crease=pow(1.-abs(2.*grain-1.),5.);
                albedo=tint*(.52+.40*broad+.20*fine-.14*crease);
            }else if(layer==56){
                float tarnish=smoothstep(.58,.82,broad)*smoothstep(.34,.66,grain);
                albedo=lerp(tint*(.53+.37*grain+.16*fine),tint*.54+float3(.082,.045,.026),tarnish*.72);
            }else if(layer==57){
                float weave=sin(input.uv.x*430.)*sin(input.uv.y*330.);
                weave*=1.-smoothstep(.05,.15,max(length(ddx(input.uv)),length(ddy(input.uv))));
                albedo=tint*(.72+.30*broad+.11*weave);
            }
        }
    }
    if(layer!=14){
        // Use the actual GL surface-light equations on the admitted material
        // reflectance. In particular shadow transmission multiplies diffuse
        // sky and sun; local authored lamps are added afterwards.
        float3 sun=normalize(sunAndAmbient.xyz);
        float ambient=sunAndAmbient.w,tag=frac(input.material);
        float3 n=materialNormal;
        float3 bounce=lerp(float3(.68,.59,.51),float3(.80,.88,.98),.5+.5*n.y);
        float3 light=ambient*(bounce+float3(.41,.36,.29)*waterSunTint.rgb*max(dot(n,sun),0.));
        bool terrain=drawFogTwoSided.w>.5;
        bool vault=tag>.229&&tag<.240;
        if(!terrain&&layer!=40&&layer!=43&&!vault)light=input.vertexLight;
        if(terrain&&layer==9)light+=ambient*float3(.12,.17,.055)*max(dot(-n,sun),0.);
        float directLight=1.;
        if(capturedShadowOptions.x>.5){
            float3 shadowReceiver=receiver;
            if(terrain&&layer==8&&tag<.125&&(fieldTints[1].w>1.5||
                (fieldTints[1].w<.5&&capturedShadowOptions.z>=3.&&worldOriginQuality.w>=3.))){
                float3 smoothNormal=dxUnit(input.normal,receiver);
                float collar=smoothstep(.055,.42,smoothNormal.y)*(1.-smoothstep(.72,.96,smoothNormal.y));
                float aligned=smoothstep(.58,.88,dot(receiver,smoothNormal));
                shadowReceiver=dxUnit(lerp(receiver,smoothNormal,.52*collar*aligned),receiver);
            }
            float direct=capturedDirectSun(capturedCanopyMap,capturedCreatureMap,capturedDepthCmp,true,
                capturedShadowOptions.y>.5,capturedTreeAtlas,capturedActorAtlas,input.world,shadowReceiver,int(capturedShadowOptions.z));
            float weight=saturate(capturedShadowOptions.w);
            directLight=lerp(1.,direct,weight);
            light*=lerp(float3(1,1,1),lerp(float3(.25,.32,.38),float3(1.04,1,.93),direct),weight);
        }
        bool sap=layer==13&&!terrain&&abs(tag-.2275390625)<.0001;
        bool leafScatter=worldOriginQuality.w>=2.&&terrain&&drawFogTwoSided.y>.5&&(layer==9||layer==12);
        bool amberScatter=worldOriginQuality.w>=2.&&!terrain&&(sap||(layer==18&&vault));
        bool thinScatter=leafScatter||amberScatter;
        float3 scatterView=-input.world/max(length(input.world),1.e-8);
        float3 scatterNormal=receiver;
)HLSL"
    R"HLSL(        float opticalDepth=lerp(amberScatter?.88:.59,amberScatter?.26:.13,saturate(dot(albedo,float3(.30,.59,.11))));
        if(leafScatter&&tag>.25)opticalDepth*=.28;
        float3 scatterTint=amberScatter?float3(1.35,.58,.12):layer==12?float3(.85,.55,.20):float3(1.08,1.18,.34);
        float scatterNV=dot(scatterNormal,scatterView);
    float3 interiorRadiance=float3(0.,0.,0.);
    float3 interiorTint=amberScatter?float3(1.35,.43,.055):layer==12?float3(.93,.65,.16):float3(.72,1.05,.23);
    // Thin sheets and resin carry spectral radiance independently of diffuse
    // albedo; otherwise dark pigments and sap's facet floor bury the glow.

        if(leafScatter&&!submerged){
            float response=thinMaterialScatter(dot(scatterNormal,sun),scatterNV,dot(scatterView,sun),opticalDepth);
            light+=scatterTint*waterSunTint.rgb*response*2.25*ambient*lerp(.22,1.,directLight)*smoothstep(.015,.22,sun.y);
        interiorRadiance+=interiorTint*waterSunTint.rgb*thinMaterialInterior(dot(scatterNormal,sun),scatterNV,dot(scatterView,sun),opticalDepth)
            *2.1*ambient*lerp(.18,1.,directLight)*smoothstep(.015,.17,sun.y);
        }
        if(!leafScatter&&layer==9&&drawFogTwoSided.y>.5&&tag>.25&&sun.y>.03&&!submerged){
            float back=max(0.,dot(-receiver,sun));
            float toward=max(0.,dot(dxUnit(input.world,face),sun));
            float transmit=back*lerp(.38,1.,toward)*lerp(.34,1.,directLight)*smoothstep(.03,.22,sun.y);
            light+=float3(.31,.41,.08)*transmit*ambient;
        }
        if(replayWaterLunar.w>0.&&!submerged&&terrain)
            light+=float3(.14,.22,.36)*replayWaterLunar.w*(.18+.82*max(0.,dot(receiver,replayWaterLunar.xyz)));
        bool coast=replayWaterCurl.w>.5&&tag>.25&&layer!=8&&layer!=9;
        float depth=replayWaterControl.w-input.world.y;
        if(coast&&depth>=-.35&&depth<=.25){
            float damp=(1.-smoothstep(.02,.35,-depth))*(1.-smoothstep(0.,.25,depth));
            albedo*=lerp(float3(1,1,1),float3(.65,.73,.77),damp*.75);
            if(!submerged&&layer==3)result.surface=reflectionSurface(n,damp*.30);
        }
        if(finePhase.w>0.&&!terrain){
            float2 grid=frac(input.uv),edge=min(grid,1.-grid);
            float sharp=1.-saturate(max(fwidth(input.uv.x),fwidth(input.uv.y))*1.2);
            albedo*=1.-finePhase.w*sharp*(1.-smoothstep(.005,.055,min(edge.x,edge.y)));
        }
        light+=dxLocalLight(input.world,n,localRelic,float3(.28,.83,.76)*.85,localRelic.w*localRelic.w,.28);
        [unroll] for(int localIndex=0;localIndex<2;++localIndex){
            if(vault||sap)light+=dxLocalLight(input.world,n,sapRelic[localIndex],float3(1.03,.49,.13)*.78,sapRelic[localIndex].w,.25);
            if(vault)light+=dxCrackLight(input.world,n,roofCracks[localIndex]);
            if(amberScatter){
                float3 d=sapRelic[localIndex].xyz-input.world;
                float d2=dot(d,d),r2=sapRelic[localIndex].w;
                if(d2>1.e-16&&r2>0.&&d2<r2){
                    float3 L=d*rsqrt(d2);float fall=1.-d2/r2;
                    light+=scatterTint*float3(1.03,.49,.13)*2.15*fall*fall*thinMaterialScatter(dot(scatterNormal,L),scatterNV,dot(scatterView,L),opticalDepth);
                // Sap's own source is embedded in the translucent cluster.
                // Multiple internal bounces still reach a front-facing facet.
                float volume=sap?exp(-opticalDepth*1.4)*(.34+.66*(1.-abs(scatterNV))):0.;
                interiorRadiance+=interiorTint*float3(1.03,.77,.35)*4.6*fall*fall*
                    (thinMaterialInterior(dot(scatterNormal,L),scatterNV,dot(scatterView,L),opticalDepth)+1.9*volume);
                }
                d=roofCracks[localIndex].xyz-input.world;float radius=roofCracks[localIndex].w;
                if(vault&&radius>0.&&d.y>0.){
                    float3 L=dxUnit(d,float3(0,1,0));
                    float lateral=length(d.xz-float2(.27,-.18)*d.y)/radius;
                    float reach=1.-smoothstep(radius*.85,radius*2.5,d.y);
                    float dapple=1.-smoothstep(.14,.85,lateral);
                    light+=scatterTint*float3(1.,.84,.57)*replaySettings.x*1.6*dapple*dapple*reach*thinMaterialScatter(dot(scatterNormal,L),scatterNV,dot(scatterView,L),opticalDepth);
                interiorRadiance+=interiorTint*float3(1.,.84,.57)*replaySettings.x*5.8*dapple*dapple*reach*
                    thinMaterialInterior(dot(scatterNormal,L),scatterNV,dot(scatterView,L),opticalDepth);
                }
            }
        }
        uint lightMask=dxLightMask(input.position.xy);
        light+=dxFieldLight(input.world,n,microAlignmentWidth,lightMask,thinScatter,scatterNormal,scatterView,scatterTint,opticalDepth,interiorTint,interiorRadiance);
        // Keep the tiled colored indirect response. The directly illuminated
        // canopy is not a second unoccluded source; reserve its stronger
        // contribution for ground under the actual captured shade.
        float indirectWeight=(capturedShadowOptions.x>.5&&!vault&&!submerged)?
            lerp(1.,.36,saturate(directLight*fieldAlignment.x)):1.;
        light+=dxColoredBounce(input.world,n,lightMask)*indirectWeight;
)HLSL"
    R"HLSL(        if(submerged&&replayWaterLow.w>.5)
            light+=dxProjectedWater(input.world,surfaceDx,surfaceDy,receiver,tag,layer,directLight);
        float emissive=drawFogTwoSided.z;
        float3 lit=albedo*max(light,emissive.xxx);
        if(sap)lit=lerp(lit,input.color*(.56+.16*max(n.y,0.)),.66);
    // A soft shoulder preserves tinted interiors instead of clipping white.
    if(thinScatter)lit+=interiorRadiance/(float3(1.,1.,1.)+interiorRadiance*.42);

        if(layer==39||layer==40||layer==41||layer==44){
            float dread=smoothstep(4.,48.,wholePhase.w);
            float gray=dot(lit,float3(.2126,.7152,.0722));
            float rim=pow(1.-abs(dot(n,dxUnit(-input.world,n))),3.);
            lit=lerp(lit,float3(gray*.52,gray*.55,gray*.62),dread*.86);
            lit+=float3(.065,.078,.105)*rim*dread*(.32+.68*max(directLight,0.));
        }
        if(layer==43){
            float3 V=dxUnit(-input.world,n),H=dxUnit(V+sun,n);
            float glint=pow(max(0.,dot(H,n)),160.)*ambient*directLight*.42;
            lit+=float3(.80,.78,.66)*glint;
        }
        // Preserve authored time-varying light floors rather than dimming
        // them along with unlit stone when the sun drops below the horizon.
        if(layer==73){
            float3 V=dxUnit(-input.world,n),H=dxUnit(V+sun,n);
            float fresnel=.08+.92*pow(1.-abs(dot(n,V)),5.);
            float shine=pow(max(0.,dot(n,H)),32.)*ambient*directLight;
            lit+=float3(.40,.43,.46)*fresnel*(.20+1.10*shine);
        }
        if(layer==53||layer==54||layer==56||layer==59){
            float3 V=dxUnit(-input.world,n),H=dxUnit(V+sun,n);
            float shine=pow(max(0.,dot(n,H)),layer==59?65.:layer==56?22.:layer==53?32.:13.);
            lit+=float3(1.,.72,.42)*shine*ambient*directLight*(layer==56?.40:layer==59?.15:layer==53?.055:.085);
        }
        if(layer==65)lit=max(lit,input.color*(.70+.20*sin(cameraAndTime.w*2.3+input.uv.y*4.)));
        if(layer==68)lit=max(lit,input.color*(1.05+.30*sin(cameraAndTime.w*1.8+input.uv.x*3.)));
        if(layer==58)lit=max(lit,input.color*1.15);
        bool castMetal=layer==19||layer==29||layer==35;
        bool vegetation=layer==1||layer==9;
        bool groundGloss=terrain&&(vegetation||layer==2||layer==42||
            (worldOriginQuality.w>=3.&&layer==3&&length(input.world)<22.&&wholePhase.w<16.));
        bool materialGloss=worldOriginQuality.w>=3.&&!submerged&&distanceToEye<26.&&(castMetal||groundGloss);
        if(materialGloss){
            float3 v=-input.world*rsqrt(max(dot(input.world,input.world),1.e-8));
            float damp=coast?smoothstep(-.35,-.06,depth)*(1.-smoothstep(0.,.07,depth)):0.;
            float rough=castMetal?lerp(.69,.46,saturate(dot(albedo,float3(.30,.59,.11)))):materialRoughness;
            rough=clamp(rough*(1.-.23*damp),.30,.96);
            float power=clamp(2./(rough*rough)-2.,2.5,36.);
            float grazing=1.-max(0.,dot(n,v)),g2=grazing*grazing;
            float f0=castMetal?.23:vegetation?.034:.045;
            float fresnel=f0+(1.-f0)*g2*g2*grazing;
            float3 h=dxUnit(v+sun,n);
            float sunny=pow(max(dot(n,h),0.),power)*max(0.,dot(n,sun))*directLight*fieldAlignment.x;
            float3 sheen=waterSunTint.rgb*sunny;
            float strongest=0.;float3 bestRay=float3(0,1,0),bestTint=float3(0,0,0);
            [loop] for(int j=0;j<(int)fieldFlags.z;++j){
                if((lightMask&(1u<<(uint)j))==0u)continue;
                float3 delta=fieldLamps[j].xyz-input.world;float d2=dot(delta,delta);
                float strength=fieldLamps[j].w,p=0.;
                if(strength<0.&&d2<DX_TRAIL_RADIUS_SQUARED){float f=1.-d2/DX_TRAIL_RADIUS_SQUARED;p=-strength*f*f;}
                else if(strength>0.&&d2<30.303)p=strength*(1.-d2*.033)/(1.+d2*.4);
                if(p>strongest&&d2>.0001&&dot(n,delta)>0.){
                    strongest=p;bestRay=delta*rsqrt(d2);bestTint=fieldTints[j].rgb;
                }
            }
            if(strongest>0.)sheen+=bestTint*pow(max(0.,dot(n,dxUnit(v+bestRay,n))),power)*max(0.,dot(n,bestRay))*min(strongest,2.5);
            float3 reflection=castMetal?lerp(float3(.83,.88,.95),albedo,.35):float3(.88,.95,.87);
            lit+=reflection*min(float3(.19,.19,.19),sheen*fresnel*(castMetal?.76:.57));
        }
)HLSL"
    R"HLSL(        if(worldOriginQuality.w>=3.&&!materialGloss&&(terrain||layer==40||layer==62||layer==66)){
            float3 v=dxUnit(-input.world,face),h=dxUnit(v+sun+float3(1.e-6,1.e-6,1.e-6),n);
            float rough=layer==40?.64:layer==8?.82:layer==9?.76:layer==66?.83:.91;
            float nh=max(0.,dot(n,h)),nv=max(.04,dot(n,v)),nl=max(0.,dot(n,sun));
            float a2=pow(rough,4.),d=nh*nh*(a2-1.)+1.;
            float distribution=a2/(3.14159*d*d),k=(rough+1.)*(rough+1.)*.125;
            float visibility=nv/(nv*(1.-k)+k)*nl/(nl*(1.-k)+k);
            float fresnel=.035+.965*pow(1.-saturate(dot(v,h)),5.);
            float spec=min(.16,distribution*visibility*fresnel/max(4.*nv*nl,.04));
            lit+=float3(1.,.88,.70)*spec*nl*ambient*directLight*.72;
        }
        if(!leafScatter&&worldOriginQuality.w>=3.&&terrain&&layer==9){
            float3 v=-input.world*rsqrt(max(dot(input.world,input.world),1.e-8));
            lit+=albedo*float3(.58,.78,.19)*pow(max(0.,dot(-v,sun)),3.)*ambient*directLight*.28;
        }
        float peak=max(lit.x,max(lit.y,lit.z));
        color=lit*(float3(1.06,1.04,1.025)-.08*min(lit,1.));
        if(emissive<.8&&layer!=58&&layer!=65&&layer!=68)color/=1.+.40*max(0.,peak-.80);
    }
    // Camera forward distance matches the original world shader's haze.
    if(submerged){
        float path=length(input.world);
        color=dxCapturedWaterColumn(color,path,drawFogTwoSided.x,input.world.y);
    }else{
        float travel=length(input.world);
        float3 ray=dxUnit(input.world,float3(0,1,0));
        float haze=smoothstep(drawFogTwoSided.x*.46,max(drawFogTwoSided.x,.02),distanceToEye);
        if(layer!=14)color=lerp(color,skyColor.rgb,haze);
        color+=dxReplayCanopyAir(ray,travel,input.position.xy);
        color+=float3(.16,.064,.022)*replaySettings.w*pow(max(0.,dot(ray,sunAndAmbient.xyz)),4.)*haze;
        color=dxWeatherAir(color,ray,lerp(travel,replayWaterWeather.z,haze),
            replayWaterLow.w>.5?replayWaterSun.xyz:sunAndAmbient.xyz,replaySettings.w,replayWaterWeather,replayWaterMist);
    }
    float clothAlpha=1.;
    if(layer==44&&abs(frac(input.material)-.245)<.003){
        float width=clamp(max(fwidth(input.uv.y)*1.3,.055),.055,.18);
        clothAlpha=smoothstep(0.,width,1.-input.uv.y);
    }
    result.color=float4(depthRange.z>0.5?max(color,float3(0,0,0)):saturate(color),clothAlpha);
    }
    return result;
}
struct BasicReplayPixel { float4 color : SV_TARGET0; float depth : SV_Depth; };
BasicReplayPixel PSReplay(PSInput input,bool frontFace : SV_IsFrontFace){
    ReplayPixel r=replaySurface(input,frontFace);
    BasicReplayPixel output;output.color=r.color;output.depth=r.depth;return output;
}
ReplayPixel PSReplayMrt(PSInput input,bool frontFace : SV_IsFrontFace){
    return replaySurface(input,frontFace);
}
struct TemporalPixel {
    float4 color : SV_TARGET0;float4 surface : SV_TARGET1;
    float2 motion : SV_TARGET2;float2 reactive : SV_TARGET3;float depth : SV_Depth;
};
TemporalPixel PSReplayTemporal(PSInput input,bool frontFace : SV_IsFrontFace){
    ReplayPixel scene=replaySurface(input,frontFace);
    TemporalPixel result;result.color=scene.color;result.surface=scene.surface;result.depth=scene.depth;
    float valid=step(.999,input.history.y)*step(1.e-9,input.previous.w)*step(1.e-9,input.unjittered.w);
    float2 previous=input.previous.xy/max(1.e-9,input.previous.w);
    float2 now=input.unjittered.xy/max(1.e-9,input.unjittered.w);
    result.motion=clamp((previous-now)*float2(.5,-.5),-1.,1.)*valid;
    float predicted=saturate(input.previous.z/max(1.e-9,input.previous.w));
    if(depthForward.w>.5)predicted=saturate(log2(max(input.previous.w/depthRange.x,1.))*depthRange.y);
    result.reactive=float2(lerp(1.,saturate(input.history.x),valid),lerp(1.,predicted,valid));
    return result;
}

)HLSL";
constexpr const char* replaySkySource=R"HLSL(
struct SkyVertex { float4 position : SV_POSITION; float2 screen : TEXCOORD0; };
SkyVertex skyVS(uint id:SV_VertexID) {
    SkyVertex v;float2 uv=float2((id<<1u)&2u,id&2u);
    v.screen=uv*float2(2.,-2.)+float2(-1.,1.);
    v.position=float4(v.screen,1.,1.);
    return v;
}
float4 skyPS(SkyVertex v):SV_TARGET {
    float3 ray=dxUnit(cutLoInset.xyz+(v.screen.x*cutHiMode.w*cutHiMode.xyz+v.screen.y*worldOriginQuality.xyz)/cutLoInset.w,cutLoInset.xyz);
    float3 color=dxFractalSkyField(ray,sunAndAmbient.xyz,skyColor.rgb,cameraAndTime.w,
        worldOriginQuality.w,depthForward.x,depthForward.y,depthForward.z,drawFogTwoSided,depthForward.w>.5);
    color+=dxReplayCanopyAir(ray,45.,v.position.xy);
    color=dxWeatherAir(color,ray,replayWaterWeather.z,
        replayWaterLow.w>.5?replayWaterSun.xyz:sunAndAmbient.xyz,replaySettings.w,replayWaterWeather,replayWaterMist);
    return float4(depthRange.z>0.5?max(color,float3(0,0,0)):saturate(color),1.0);
}
)HLSL";
std::string worldReplayShaderSource(){return std::string("#define DX_TRAIL_RADIUS_SQUARED 40.96\n")+std::string("#define DX_FRACTAL_SHARED_GEOLOGY 1\n#define DX_TERRAIN_MATERIAL 1\n")+shaderSource+dxfractal::MaterialArrayHlsl+dxfractal::WorldMaterialHlsl+dxfractal::TerrainMaterialHlsl+dxshadow::SamplingHlsl+dxfractal::AtmosphereHlsl+dxwater::Hlsl+dxlight::ShaderHlsl+thinscatter::Shader+replayPixelSource;}
void check(HRESULT hr,const char* where){
    if(SUCCEEDED(hr))return;
    std::ostringstream msg;msg<<where<<" failed (HRESULT 0x"<<std::hex<<std::uppercase<<static_cast<unsigned>(hr)<<")";
    throw std::runtime_error(msg.str());
}
ComPtr<ID3DBlob> compile(const char* entry,const char* profile,bool strictReplay=false,
                         std::string_view source=shaderSource){
    ComPtr<ID3DBlob> shader,errors;
    const HRESULT hr=D3DCompile(source.data(),source.size(),strictReplay?"scale-dx-replay":"scale-dx-preview",nullptr,nullptr,
        entry,profile,D3DCOMPILE_ENABLE_STRICTNESS |
            (strictReplay?D3DCOMPILE_WARNINGS_ARE_ERRORS:0u),0,&shader,&errors);
    if(FAILED(hr)){
        const auto details=errors?std::string(static_cast<const char*>(errors->GetBufferPointer()),errors->GetBufferSize()):std::string{};
        throw std::runtime_error(std::string("HLSL compile ")+entry+": "+details);
    }
    return shader;
}
ComPtr<IDXGIFactory4> makeFactory(){
    ComPtr<IDXGIFactory4> f;
    check(CreateDXGIFactory2(0,IID_PPV_ARGS(&f)),"CreateDXGIFactory2");
    return f;
}
bool supports(IDXGIAdapter1* adapter,dxlifecycle::Api api){
    if(api==dxlifecycle::Api::D3D11){
        ComPtr<ID3D11Device> dev;
        const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        return SUCCEEDED(D3D11CreateDevice(adapter,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,&level,1,
            D3D11_SDK_VERSION,&dev,nullptr,nullptr));
    }
    ComPtr<ID3D12Device> dev;
    return SUCCEEDED(D3D12CreateDevice(adapter,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
}
bool isSoftwareAdapter(const DXGI_ADAPTER_DESC1& desc){
    return dxlifecycle::softwareAdapter((desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)!=0,
        desc.VendorId,desc.DeviceId);
}
void reportAdapter(IDXGIAdapter1* adapter,std::ostream& log){
    DXGI_ADAPTER_DESC1 desc{};
    check(adapter->GetDesc1(&desc),"DXGI GetDesc1 selected adapter");
    char description[256]{};
    const auto len=WideCharToMultiByte(CP_UTF8,0,desc.Description,-1,description,
        int(sizeof(description)),nullptr,nullptr);
    log<<"DXGI selected adapter: "<<(len?description:"(name unavailable)")
       <<", vendor "<<desc.VendorId<<", device "<<desc.DeviceId
       <<", software="<<(isSoftwareAdapter(desc)?"yes":"no")<<"\n";
}
ComPtr<IDXGIAdapter1> findAdapter(IDXGIFactory4* factory,dxlifecycle::Api api,bool software,std::ostream& log){
    if(software){
        ComPtr<IDXGIAdapter> warp;
        check(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp)),"EnumWarpAdapter");
        ComPtr<IDXGIAdapter1> result;
        check(warp.As(&result),"WARP adapter interface");
        if(!supports(result.Get(),api))throw std::runtime_error("WARP does not support the requested Direct3D version");
        log<<"DirectX adapter: WARP software rasterizer (explicit request)\n";
        reportAdapter(result.Get(),log);
        return result;
    }
    ComPtr<IDXGIAdapter1> best;
    SIZE_T bestMemory=0;
    UINT selected=0;
    // Enumerating only the first DXGI adapter can choose an unsupported iGPU
    // while a capable dGPU exists. Prefer a supported high-memory GPU instead.
    for(UINT i=0;;++i){
        ComPtr<IDXGIAdapter1> a;
        const HRESULT hr=factory->EnumAdapters1(i,&a);
        if(hr==DXGI_ERROR_NOT_FOUND)break;
        check(hr,"EnumAdapters1");
        DXGI_ADAPTER_DESC1 desc{};
        if(FAILED(a->GetDesc1(&desc)) || isSoftwareAdapter(desc))continue;
        if(!supports(a.Get(),api))continue;
        if(!best || desc.DedicatedVideoMemory>bestMemory){
            selected=i;bestMemory=desc.DedicatedVideoMemory;best=a;
        }
    }
    if(best){
        log<<"DirectX adapter: supported GPU "<<selected<<", dedicated VRAM "
           <<(bestMemory/(1024*1024))<<" MiB\n";
        reportAdapter(best.Get(),log);
        return best;
    }
    throw std::runtime_error("No compatible hardware DXGI adapter. Explicit --dx-warp is available for testing.");
}
void makeSwapchain(IDXGIFactory4* factory,IUnknown* deviceOrQueue,HWND hwnd,
                   unsigned width,unsigned height,ComPtr<IDXGISwapChain3>& swap){
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width=width;sd.Height=height;sd.Format=kPixelFormat;
    sd.Stereo=FALSE;sd.SampleDesc.Count=1;
    sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.BufferCount=kBufferCount;
    sd.Scaling=DXGI_SCALING_STRETCH;sd.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.AlphaMode=DXGI_ALPHA_MODE_IGNORE;sd.Flags=0;
    ComPtr<IDXGISwapChain1> first;
    check(factory->CreateSwapChainForHwnd(deviceOrQueue,hwnd,&sd,nullptr,nullptr,&first),
          "CreateSwapChainForHwnd");
    check(first.As(&swap),"IDXGISwapChain3 interface");
    check(factory->MakeWindowAssociation(hwnd,DXGI_MWA_NO_ALT_ENTER),"MakeWindowAssociation");
}
struct Surface {
    dxlifecycle::SurfaceState state;
    explicit Surface(dxlifecycle::Api api):state(api){}
    virtual ~Surface()=default;
    virtual void initialize(HWND hwnd,unsigned w,unsigned h,bool warp,std::ostream& log)=0;
    virtual void resize(unsigned w,unsigned h)=0;
    virtual void frame(float elapsedSeconds)=0;
    virtual const char* name()const=0;
};
struct Dx11 final : Surface {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain3> swap;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11Texture2D> depthTexture;
    ComPtr<ID3D11DepthStencilView> depthView;
    ComPtr<ID3D11DepthStencilState> depthState;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> input;
    ComPtr<ID3D11Buffer> vertex;
    ComPtr<ID3D11Buffer> index;
    ComPtr<ID3D11Buffer> frameBuffer;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> textureView;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> rasterizer;
    Dx11():Surface(dxlifecycle::Api::D3D11){}
    const char* name()const override{return "Direct3D 11";}
    void initialize(HWND hwnd,unsigned w,unsigned h,bool warp,std::ostream& log)override{
        factory=makeFactory();auto adapter=findAdapter(factory.Get(),state.api,warp,log);
        const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0};
        D3D_FEATURE_LEVEL chosen{};
        check(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels,1,D3D11_SDK_VERSION,&device,&chosen,&context),"D3D11CreateDevice");
        if(chosen<D3D_FEATURE_LEVEL_11_0)throw std::runtime_error("DX11 feature level below 11_0");
        makeSwapchain(factory.Get(),device.Get(),hwnd,w,h,swap);
        auto shaderVS=compile("VSMain","vs_5_0"),shaderPS=compile("PSMain","ps_5_0");
        check(device->CreateVertexShader(shaderVS->GetBufferPointer(),shaderVS->GetBufferSize(),nullptr,&vs),"CreateVertexShader");
        check(device->CreatePixelShader(shaderPS->GetBufferPointer(),shaderPS->GetBufferSize(),nullptr,&ps),"CreatePixelShader");
        D3D11_INPUT_ELEMENT_DESC attr[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,position)),D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,normal)),D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,uv)),D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",1,DXGI_FORMAT_R32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,material)),D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,color)),D3D11_INPUT_PER_VERTEX_DATA,0}
        };
        check(device->CreateInputLayout(attr,5,shaderVS->GetBufferPointer(),shaderVS->GetBufferSize(),&input),"CreateInputLayout");
        const auto& mesh=previewMesh();
        if(mesh.vertices.empty() || mesh.indices.empty() ||
           mesh.vertices.size()>UINT_MAX/sizeof(Vertex) ||
           mesh.indices.size()>UINT_MAX/sizeof(std::uint32_t))
            throw std::runtime_error("DX11 preview mesh invalid or exceeds GPU buffer limits");
        D3D11_BUFFER_DESC vb{};
        vb.ByteWidth=UINT(mesh.vertices.size()*sizeof(Vertex));vb.Usage=D3D11_USAGE_IMMUTABLE;
        vb.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA upload{};upload.pSysMem=mesh.vertices.data();
        check(device->CreateBuffer(&vb,&upload,&vertex),"DX11 CreateBuffer(vertex)");
        D3D11_BUFFER_DESC ib=vb;
        ib.ByteWidth=UINT(mesh.indices.size()*sizeof(std::uint32_t));ib.BindFlags=D3D11_BIND_INDEX_BUFFER;
        upload.pSysMem=mesh.indices.data();
        check(device->CreateBuffer(&ib,&upload,&index),"DX11 CreateBuffer(index)");
        const auto pixels=dxmaterial::generate();
        D3D11_TEXTURE2D_DESC td{};
        td.Width=dxmaterial::Width;td.Height=dxmaterial::Height;
        td.MipLevels=1;td.ArraySize=1;td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count=1;td.Usage=D3D11_USAGE_IMMUTABLE;
        td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA texels{};
        texels.pSysMem=pixels.data();texels.SysMemPitch=dxmaterial::Width*4;
        check(device->CreateTexture2D(&td,&texels,&texture),"DX11 CreateTexture2D(atlas)");
        check(device->CreateShaderResourceView(texture.Get(),nullptr,&textureView),
              "DX11 CreateShaderResourceView(atlas)");
        D3D11_SAMPLER_DESC sample{};
        sample.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sample.AddressU=sample.AddressV=sample.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sample.MaxLOD=D3D11_FLOAT32_MAX;
        check(device->CreateSamplerState(&sample,&sampler),"DX11 CreateSamplerState(atlas)");
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth=sizeof(dxframe::FrameConstants);
        cb.Usage=D3D11_USAGE_DYNAMIC;
        cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        cb.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        check(device->CreateBuffer(&cb,nullptr,&frameBuffer),"D3D11 CreateBuffer(frame constants)");
        D3D11_RASTERIZER_DESC rast{};
        rast.FillMode=D3D11_FILL_SOLID;
        rast.CullMode=D3D11_CULL_NONE;
        rast.DepthClipEnable=TRUE;
        check(device->CreateRasterizerState(&rast,&rasterizer),"DX11 CreateRasterizerState");
        D3D11_DEPTH_STENCIL_DESC ds{};ds.DepthEnable=TRUE;
        ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;ds.DepthFunc=D3D11_COMPARISON_LESS;
        check(device->CreateDepthStencilState(&ds,&depthState),"DX11 CreateDepthStencilState");
        remakeTarget();state.created({w,h});
        log<<"DX11: indexed geometry, RGBA8 material atlas, HLSL shaders and flip-model swapchain.\n";
    }
    void remakeTarget(){
        ComPtr<ID3D11Texture2D> back;
        check(swap->GetBuffer(0,IID_PPV_ARGS(&back)),"DX11 GetBuffer");
        check(device->CreateRenderTargetView(back.Get(),nullptr,&rtv),"DX11 CreateRenderTargetView");
        D3D11_TEXTURE2D_DESC ds{};
        // The initial allocation precedes state.created(), so read the
        // backbuffer extent rather than relying on a stale cached size.
        D3D11_TEXTURE2D_DESC backDesc{};back->GetDesc(&backDesc);
        ds.Width=backDesc.Width;ds.Height=backDesc.Height;
        ds.MipLevels=1;ds.ArraySize=1;ds.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;
        ds.SampleDesc.Count=1;ds.Usage=D3D11_USAGE_DEFAULT;ds.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        check(device->CreateTexture2D(&ds,nullptr,&depthTexture),"DX11 depth texture");
        check(device->CreateDepthStencilView(depthTexture.Get(),nullptr,&depthView),"DX11 depth view");
    }
    void resize(unsigned w,unsigned h)override{
        if(!w||!h){state.resized({w,h});return;}
        if(!state.requiresResize({w,h})){
            if(state.minimized)state.resized({w,h});
            return;
        }
        context->OMSetRenderTargets(0,nullptr,nullptr);
        rtv.Reset();depthView.Reset();depthTexture.Reset();
        context->ClearState();context->Flush();
        check(swap->ResizeBuffers(kBufferCount,w,h,kPixelFormat,0),"DX11 ResizeBuffers");
        remakeTarget();state.resized({w,h});
    }
    void frame(float elapsedSeconds)override{
        if(!state.canRender())return;
        const auto currentView=dxframe::previewView(elapsedSeconds);
        const auto packets=dxscene::collect(dxscene::previewScene(),currentView,
                                             state.size.width,state.size.height);
        const dxframe::FrameConstants constants=dxframe::fromView(
            currentView,state.size.width,state.size.height,elapsedSeconds);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check(context->Map(frameBuffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"DX11 Map(frame constants)");
        std::memcpy(mapped.pData,&constants,sizeof(constants));
        context->Unmap(frameBuffer.Get(),0);
        const float clear[]={constants.skyColor[0],constants.skyColor[1],constants.skyColor[2],1.0f};
        context->OMSetRenderTargets(1,rtv.GetAddressOf(),depthView.Get());
        context->OMSetDepthStencilState(depthState.Get(),0);
        context->ClearRenderTargetView(rtv.Get(),clear);
        context->ClearDepthStencilView(depthView.Get(),D3D11_CLEAR_DEPTH,1.f,0);
        const D3D11_VIEWPORT viewport{0.f,0.f,float(state.size.width),float(state.size.height),0.f,1.f};
        context->RSSetViewports(1,&viewport);
        context->RSSetState(rasterizer.Get());
        context->VSSetConstantBuffers(0,1,frameBuffer.GetAddressOf());
        context->PSSetConstantBuffers(0,1,frameBuffer.GetAddressOf());
        context->PSSetShaderResources(0,1,textureView.GetAddressOf());
        context->PSSetSamplers(0,1,sampler.GetAddressOf());
        UINT stride=sizeof(Vertex),offset=0;
        context->IASetVertexBuffers(0,1,vertex.GetAddressOf(),&stride,&offset);
        context->IASetIndexBuffer(index.Get(),DXGI_FORMAT_R32_UINT,0);
        context->IASetInputLayout(input.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs.Get(),nullptr,0);context->PSSetShader(ps.Get(),nullptr,0);
        for(const auto& packet:packets.visiblePackets)
            context->DrawIndexed(packet.indexCount,packet.firstIndex,0);
        const HRESULT hr=swap->Present(1,0);
        if(FAILED(hr)){
            const HRESULT removed=device->GetDeviceRemovedReason();
            state.fault(hr==DXGI_ERROR_DEVICE_REMOVED?dxlifecycle::Failure::DeviceRemoved:
                        hr==DXGI_ERROR_DEVICE_RESET?dxlifecycle::Failure::DeviceReset:dxlifecycle::Failure::PresentFailure);
            check(FAILED(removed)?removed:hr,"DX11 Present / device removed");
        }
    }
};
struct Dx12 final : Surface {
    dxsl::Runtime streamline;
    ComPtr<ID3D12Resource> dlssOutput;
    View previousTemporalView{};
    bool dlssEvaluated=false,dlssPrior=false;
    int lastTemporalMode=0;
    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<IDXGISwapChain3> swap;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    ComPtr<ID3D12DescriptorHeap> dsvHeap;
    ComPtr<ID3D12Resource> depth;
    ComPtr<ID3D12Resource> targets[kBufferCount];
    ComPtr<ID3D12CommandAllocator> allocator[kBufferCount];
    ComPtr<ID3D12GraphicsCommandList> commands;
    ComPtr<ID3D12RootSignature> roots;
    ComPtr<ID3D12PipelineState> pipeline;
    std::array<ComPtr<ID3D12PipelineState>,dxreplay::ReplayPsoCount> replayPipelines{};
    ComPtr<ID3D12Resource> vertex;
    ComPtr<ID3D12Resource> index;
    ComPtr<ID3D12Resource> materialTexture;
    ComPtr<ID3D12Resource> geologyTexture,worldTexture;
    ComPtr<ID3D12PipelineState> skyPipeline,postPipeline;
    ComPtr<ID3D12RootSignature> postRoot;
    ComPtr<ID3D12RootSignature> shadowRoot;
    ComPtr<ID3D12PipelineState> shadowPipeline;
    ComPtr<ID3D12DescriptorHeap> shadowDsvHeap;
    struct NativeShadowAtlas {
        ComPtr<ID3D12Resource> texture;
        std::optional<dxshadow::AtlasKey> resident;
    };
    std::array<NativeShadowAtlas,2> shadowAtlases;
    std::array<std::array<ComPtr<ID3D12Resource>,2>,kBufferCount> shadowCasterUpload;
    std::array<ComPtr<ID3D12Resource>,kBufferCount> shadowBindings;
    struct alignas(256) ShadowBinding {
        dxshadow::Constants atlases[2]{};
        float options[4]{};
    };
    static_assert(sizeof(ShadowBinding)==256);
#if defined(__clang__)
    static_assert(__builtin_offsetof(ShadowBinding,options)==128);
#else
    static_assert(offsetof(ShadowBinding,options)==128);
#endif
    std::array<const dxshadow::Pass*,2> plannedShadowPasses{};
    unsigned nativeShadowOmitted{};
    std::size_t nativeShadowTriangles{};
    bool nativeCachedShadowMissing{},shadowFormatVerified{};

    ComPtr<ID3D12DescriptorHeap> postHeap;
    ComPtr<ID3D12Resource> sceneColor,msColor,resolvedDepth,reflectionSurface,msReflectionSurface;
    ComPtr<ID3D12Resource> motionSurface,reactiveSurface,liveMotion;
    std::array<ComPtr<ID3D12Resource>,2> historyColor,historyDepth;
    D3D12_VERTEX_BUFFER_VIEW motionView{};
    std::uint64_t motionCapacity{};
    unsigned temporalFrameIndex{},historyIndex{};
    bool temporalActive=false,psoTemporal=false,temporalRefused=false,historyValid=false;
    std::array<float,2> currentJitter{};
    ComPtr<ID3D12PipelineState> depthResolvePipeline,depthSurfaceResolvePipeline,temporalPipeline;
    ComPtr<ID3DBlob> sceneVS,scenePS,scenePsmrt,sceneVStemporal,scenePStemporal,sceneSkyVS,sceneSkyPS;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC scenePipelineDesc{};
    int psoSamples=0;
    bool ssrActive=false,psoSSR=false,ssrRefused=false,proofSkipSSR=false,proofSkipBounce=false;
    unsigned msaaDisabled{}; // remember a rejected mode rather than retrying each frame
    bool depthResolveSupported=false;
    struct MsAllocationFailure{};
    std::optional<dxpost::Targets> postTargets;
    dxpost::Constants postConstants{};
    DXGI_FORMAT sceneFormat=kPixelFormat;
    ComPtr<ID3D12DescriptorHeap> textureHeap;
    ComPtr<ID3D12RootSignature> hudRoots;
    ComPtr<ID3D12PipelineState> hudPipeline;
    ComPtr<ID3D12DescriptorHeap> hudAtlasHeap;
    std::array<ComPtr<ID3D12Resource>,2> hudAtlases;
    ComPtr<ID3D12Resource> hudVertices;
    D3D12_VERTEX_BUFFER_VIEW hudVertexView{};
    UINT hudVertexCount=0;
    // One GPU-visible upload block per backbuffer. Never rewrite a block until
    // its corresponding DX12 fence has completed.
    ComPtr<ID3D12Resource> frameConstants[kBufferCount];
    void* mappedFrame[kBufferCount]{};
    D3D12_VERTEX_BUFFER_VIEW vbView{};
    D3D12_INDEX_BUFFER_VIEW ibView{};
    ComPtr<ID3D12Fence> fence;
    HANDLE fenceEvent=nullptr;
    UINT rtvStep=0;
    std::uint64_t nextFence=1;
    std::uint64_t inflight[kBufferCount]{};
    const dxreplay::Archive* replay=nullptr;
    const bool liveReplay;
    DWORD fenceWaitMs=10000;
    bool hdrSupported=false;
    std::uint64_t sceneBudgetBytes=240ull<<20;
    ComPtr<ID3D12Resource> liveVertex,liveIndex;
    std::shared_ptr<const dxhud::Atlases> liveHudAtlas;
    static constexpr UINT LiveGeometryLimit=256u*1024u*1024u;
    ComPtr<ID3D12Resource> colorReadback;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT captureLayout{};
    UINT64 captureBytes=0;
    unsigned presented=0,occluded=0;
    unsigned nativeBounceSources=0,nativeBounceTiles=0,nativeTemporalMatched=0,nativeTemporalRejected=0;
    bool captureNext=false;
    explicit Dx12(const dxreplay::Archive* archive,bool live=false):
        Surface(dxlifecycle::Api::D3D12),replay(archive),liveReplay(live){}
    void makeCaptureBuffer(ID3D12Resource* resource){
        const auto desc=resource->GetDesc();
        UINT rows=0; UINT64 rowBytes=0;
        device->GetCopyableFootprints(&desc,0,1,0,&captureLayout,&rows,&rowBytes,&captureBytes);
        const auto w=state.size.width,h=state.size.height;
        if(desc.Format!=kPixelFormat || !w || !h || w>4096 || h>4096 ||
           rows!=h || rowBytes!=UINT64(w)*4 || captureLayout.Footprint.RowPitch<rowBytes ||
           !captureBytes || captureBytes>UINT64(4096)*4096*4+4096)
            throw std::runtime_error("DX12 invalid color readback footprint");
        D3D12_HEAP_PROPERTIES hp{}; hp.Type=D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC b{};
        b.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;b.Width=captureBytes;b.Height=1;
        b.DepthOrArraySize=1;b.MipLevels=1;b.SampleDesc.Count=1;
        b.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&b,
            D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&colorReadback)),
            "DX12 create color readback buffer");
    }
    void writeCapture(const std::filesystem::path& path){
        if(!colorReadback)throw std::runtime_error("DX12 capture missing GPU readback");
        flush();
        const auto w=state.size.width,h=state.size.height;
        const auto header="P6\n"+std::to_string(w)+" "+std::to_string(h)+"\n255\n";
        std::vector<unsigned char> bytes(header.begin(),header.end());
        bytes.resize(header.size()+std::size_t(w)*h*3);
        void* mapped=nullptr;
        const D3D12_RANGE read{0,SIZE_T(captureBytes)};
        check(colorReadback->Map(0,&read,&mapped),"DX12 map color readback");
        const auto* base=static_cast<const unsigned char*>(mapped)+captureLayout.Offset;
        for(unsigned y=0;y<h;++y){
            const auto* src=base+std::size_t(y)*captureLayout.Footprint.RowPitch;
            auto* dst=bytes.data()+header.size()+std::size_t(y)*w*3;
            for(unsigned x=0;x<w;++x)std::memcpy(dst+x*3,src+x*4,3);
        }
        const D3D12_RANGE noWrites{0,0};
        colorReadback->Unmap(0,&noWrites);
        // Evidence must not overwrite a previous capture, the replay, or an
        // unrelated file. Open atomically for new output through Win32.
        HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)throw std::runtime_error("DX12 capture output cannot be created (use a new file)");
        DWORD wrote=0;
        const bool ok=WriteFile(file,bytes.data(),DWORD(bytes.size()),&wrote,nullptr) &&
            wrote==bytes.size() && FlushFileBuffers(file);
        CloseHandle(file);
        if(!ok){DeleteFileW(path.c_str());throw std::runtime_error("DX12 color capture could not be written completely");}
    }
    ~Dx12()override{
        if(queue && fence && fenceEvent){try{flush();streamline.reset();}catch(...){}}
        // Drop the hooked swapchain while its interposer still owns a live
        // module, and shut down the feature before releasing the device.
        swap.Reset();streamline.finish();
        for(UINT i=0;i<kBufferCount;++i){
            if(frameConstants[i] && mappedFrame[i])frameConstants[i]->Unmap(0,nullptr);
        }
        if(fenceEvent)CloseHandle(fenceEvent);
    }
    const char* name()const override{return "Direct3D 12";}
    void await(std::uint64_t target){
        if(!target)return;
        const auto completed=fence->GetCompletedValue();
        if(completed==UINT64_MAX)check(DXGI_ERROR_DEVICE_REMOVED,"D3D12 fence device removed");
        if(completed>=target)return;
        check(fence->SetEventOnCompletion(target,fenceEvent),"D3D12 SetEventOnCompletion");
        const DWORD result=WaitForSingleObject(fenceEvent,fenceWaitMs);
        const auto after=fence->GetCompletedValue();
        if(after==UINT64_MAX)check(DXGI_ERROR_DEVICE_REMOVED,"D3D12 fence device removed");
        if(result!=WAIT_OBJECT_0||after<target){
            state.fault(dxlifecycle::Failure::FenceTimeout);
            const HRESULT reason=device->GetDeviceRemovedReason();
            if(FAILED(reason))check(reason,"D3D12 fence device removed");
            throw std::runtime_error("D3D12 GPU fence failed after bounded wait ("+
                std::to_string(fenceWaitMs)+"ms), refusing to reuse in-flight resources");
        }
    }
    void flush(){
        const auto value=nextFence++;
        check(queue->Signal(fence.Get(),value),"D3D12 queue fence Signal");
        await(value);
        for(auto& v:inflight)v=0;
    }
    void uploadStaticMesh(){
        const auto& mesh=replay?replay->scene.mesh:previewMesh();
        if(mesh.vertices.empty() || mesh.indices.empty() ||
           mesh.vertices.size()>UINT_MAX/sizeof(Vertex) ||
           mesh.indices.size()>UINT_MAX/sizeof(std::uint32_t))
            throw std::runtime_error("DX12 preview mesh invalid or exceeds GPU buffer limits");
        const UINT vertexBytes=UINT(mesh.vertices.size()*sizeof(Vertex));
        const UINT indexBytes=UINT(mesh.indices.size()*sizeof(std::uint32_t));
        D3D12_HEAP_PROPERTIES gpuHeap{};gpuHeap.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_HEAP_PROPERTIES cpuHeap{};cpuHeap.Type=D3D12_HEAP_TYPE_UPLOAD;
        ComPtr<ID3D12Resource> vertexUpload,indexUpload;
        auto makeBuffer=[&](const void* data,UINT bytes,
                            ComPtr<ID3D12Resource>& destination,
                            ComPtr<ID3D12Resource>& staging){
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
            desc.Width=bytes;desc.Height=1;desc.DepthOrArraySize=1;
            desc.MipLevels=1;desc.SampleDesc.Count=1;
            desc.Format=DXGI_FORMAT_UNKNOWN;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            check(device->CreateCommittedResource(&gpuHeap,D3D12_HEAP_FLAG_NONE,&desc,
                D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&destination)),
                "DX12 create GPU-local geometry");
            check(device->CreateCommittedResource(&cpuHeap,D3D12_HEAP_FLAG_NONE,&desc,
                D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&staging)),
                "DX12 create geometry staging buffer");
            void* mapped=nullptr;
            D3D12_RANGE noReads{0,0};
            check(staging->Map(0,&noReads,&mapped),"DX12 map staging geometry");
            std::memcpy(mapped,data,bytes);
            const D3D12_RANGE written{0,SIZE_T(bytes)};
            staging->Unmap(0,&written);
        };
        if(!liveReplay){
            makeBuffer(mesh.vertices.data(),vertexBytes,vertex,vertexUpload);
            makeBuffer(mesh.indices.data(),indexBytes,index,indexUpload);
        }
        const auto pixels=dxmaterial::generate();
        D3D12_HEAP_PROPERTIES texHeap{};texHeap.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC textureDesc{};
        textureDesc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        textureDesc.Width=dxmaterial::Width;textureDesc.Height=dxmaterial::Height;
        textureDesc.DepthOrArraySize=1;textureDesc.MipLevels=1;
        textureDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        textureDesc.SampleDesc.Count=1;textureDesc.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
        check(device->CreateCommittedResource(&texHeap,D3D12_HEAP_FLAG_NONE,&textureDesc,
            D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&materialTexture)),
            "DX12 CreateCommittedResource(material atlas)");
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        UINT textureRows=0;UINT64 textureRowBytes=0,textureUploadBytes=0;
        device->GetCopyableFootprints(&textureDesc,0,1,0,&footprint,&textureRows,
                                      &textureRowBytes,&textureUploadBytes);
        if(textureRows!=dxmaterial::Height ||
           textureRowBytes!=dxmaterial::Width*dxmaterial::BytesPerPixel || !textureUploadBytes)
            throw std::runtime_error("DX12 invalid texture-copy footprint");
        D3D12_RESOURCE_DESC atlasUploadDesc{};
        atlasUploadDesc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        atlasUploadDesc.Width=textureUploadBytes;atlasUploadDesc.Height=1;
        atlasUploadDesc.DepthOrArraySize=1;atlasUploadDesc.MipLevels=1;
        atlasUploadDesc.SampleDesc.Count=1;atlasUploadDesc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> atlasUpload;
        check(device->CreateCommittedResource(&cpuHeap,D3D12_HEAP_FLAG_NONE,&atlasUploadDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&atlasUpload)),
            "DX12 CreateCommittedResource(atlas upload)");
        D3D12_RANGE noReads{0,0};void* texDestination=nullptr;
        check(atlasUpload->Map(0,&noReads,&texDestination),"DX12 Map(atlas upload)");
        dxupload::copyRgbaRows(static_cast<std::uint8_t*>(texDestination)+footprint.Offset,
            std::size_t(textureUploadBytes-footprint.Offset),
            footprint.Footprint.RowPitch,pixels.data(),pixels.size(),
            dxmaterial::Width,dxmaterial::Height);
        const D3D12_RANGE writtenAtlas{SIZE_T(footprint.Offset),SIZE_T(textureUploadBytes)};
        atlasUpload->Unmap(0,&writtenAtlas);
        check(allocator[0]->Reset(),"DX12 staging allocator Reset");
        check(commands->Reset(allocator[0].Get(),nullptr),"DX12 staging command list Reset");
        if(!liveReplay){
            commands->CopyBufferRegion(vertex.Get(),0,vertexUpload.Get(),0,vertexBytes);
            commands->CopyBufferRegion(index.Get(),0,indexUpload.Get(),0,indexBytes);
        }
        D3D12_TEXTURE_COPY_LOCATION texFrom{},texTo{};
        texFrom.pResource=atlasUpload.Get();
        texFrom.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        texFrom.PlacedFootprint=footprint;
        texTo.pResource=materialTexture.Get();
        texTo.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        texTo.SubresourceIndex=0;
        commands->CopyTextureRegion(&texTo,0,0,0,&texFrom,nullptr);
        D3D12_RESOURCE_BARRIER barriers[3]{};
        for(auto& barrier:barriers){
            barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_DEST;
        }
        barriers[0].Transition.pResource=vertex.Get();
        barriers[0].Transition.StateAfter=D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
        barriers[1].Transition.pResource=index.Get();
        barriers[1].Transition.StateAfter=D3D12_RESOURCE_STATE_INDEX_BUFFER;
        barriers[2].Transition.pResource=materialTexture.Get();
        barriers[2].Transition.StateAfter=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        if(liveReplay)commands->ResourceBarrier(1,&barriers[2]);
        else commands->ResourceBarrier(3,barriers);
        check(commands->Close(),"DX12 staging command list Close");
        ID3D12CommandList* work[]={commands.Get()};
        queue->ExecuteCommandLists(1,work);
        const auto submitted=nextFence++;
        check(queue->Signal(fence.Get(),submitted),"DX12 upload completion fence Signal");
        // Release staging resources only after the copy and transitions are
        // complete. This fence also makes allocator[0] reusable for frames.
        await(submitted);
        if(liveReplay)copyLiveGeometry();
        else{
            vbView.BufferLocation=vertex->GetGPUVirtualAddress();
            vbView.SizeInBytes=vertexBytes;vbView.StrideInBytes=sizeof(Vertex);
            ibView.BufferLocation=index->GetGPUVirtualAddress();
            ibView.SizeInBytes=indexBytes;ibView.Format=DXGI_FORMAT_R32_UINT;
        }
    }
    // Live submissions fence the previous frame before touching these shared
    // upload buffers. Allocation grows to a bounded 64 KiB bucket only when
    // needed; same-size frames reuse storage and never recreate the device.
    void writeLiveBuffer(ComPtr<ID3D12Resource>& resource,const void* src,UINT bytes,UINT limit){
        if(!bytes||bytes>limit)throw std::runtime_error("DX12 live upload exceeds bounded buffer");
        if(!resource || resource->GetDesc().Width<bytes){
            D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_UPLOAD;
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
            desc.Width=std::min<UINT64>(limit,(UINT64(bytes)+65535)&~UINT64(65535));
            desc.Height=1;desc.DepthOrArraySize=1;desc.MipLevels=1;
            desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            ComPtr<ID3D12Resource> fresh;
            check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&desc,
                D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&fresh)),
                "DX12 live upload buffer");
            resource=std::move(fresh);
        }
        void* dst=nullptr;
        const D3D12_RANGE read{0,0},written{0,bytes};
        check(resource->Map(0,&read,&dst),"DX12 live upload buffer map");
        std::memcpy(dst,src,bytes);
        resource->Unmap(0,&written);
    }
    void initializeShadowPipeline(){
        if(!replay)return;
        D3D12_DESCRIPTOR_HEAP_DESC heap{};heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;heap.NumDescriptors=2;
        check(device->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&shadowDsvHeap)),"DX12 shadow DSV heap");
        D3D12_ROOT_PARAMETER param{};param.ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        param.Constants={0,0,16};param.ShaderVisibility=D3D12_SHADER_VISIBILITY_VERTEX;
        D3D12_ROOT_SIGNATURE_DESC root{};root.NumParameters=1;root.pParameters=&param;
        root.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> sig,err;
        check(D3D12SerializeRootSignature(&root,D3D_ROOT_SIGNATURE_VERSION_1,&sig,&err),"DX12 shadow root serialize");
        check(device->CreateRootSignature(0,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(&shadowRoot)),"DX12 shadow root");
        auto vs=compile("shadowDepthVS","vs_5_0",true,dxshadow::DepthHlsl);
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        p.pRootSignature=shadowRoot.Get();p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};
        static const D3D12_INPUT_ELEMENT_DESC input{"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,
            D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0};
        p.InputLayout={&input,1};p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        p.RasterizerState.DepthClipEnable=TRUE;p.SampleMask=UINT_MAX;p.SampleDesc={1,0};
        p.DepthStencilState.DepthEnable=TRUE;p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS;p.DSVFormat=DXGI_FORMAT_D32_FLOAT;
        check(device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&shadowPipeline)),"DX12 real shadow depth PSO");
    }
    D3D12_CPU_DESCRIPTOR_HANDLE shadowDepthSlot(unsigned i)const{
        const auto h=shadowDsvHeap->GetCPUDescriptorHandleForHeapStart();
        return {h.ptr+SIZE_T(i)*device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV)};
    }
    void writeShadowSrv(unsigned i,ID3D12Resource* texture){
        const auto first=textureHeap->GetCPUDescriptorHandleForHeapStart();
        const auto step=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_FLOAT;
        srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.Texture2D.MipLevels=1;
        device->CreateShaderResourceView(texture,&srv,{first.ptr+SIZE_T(4+i)*step});
    }
    void prepareNativeShadows(UINT current){
        nativeShadowOmitted=replay->omittedShadow;
        nativeCachedShadowMissing=replay->cachedCanopy&&!replay->shadow;
        nativeShadowTriangles=0;
        plannedShadowPasses={};
        ShadowBinding binding{};
        if(replay->shadow){
            if(!shadowFormatVerified){
                D3D12_FEATURE_DATA_FORMAT_SUPPORT support{};
                support.Format=DXGI_FORMAT_R32_FLOAT;
                check(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&support,sizeof(support)),
                    "DX12 shadow comparison format query");
                if(!(support.Support1&D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE_COMPARISON))
                    throw std::runtime_error("DX12 adapter lacks R32 shadow comparison sampling");
                shadowFormatVerified=true;
            }
            const auto& shadows=*replay->shadow;
            binding.options[2]=float(shadows.filter);binding.options[3]=shadows.weight;
            for(const auto& shadow:shadows.passes){
                const auto& key=shadow.key;
                const unsigned i=key.target==renderpacket::Target::CanopyDepth?0u:1u;
                auto& atlas=shadowAtlases[i];
                if(shadow.reuse){
                    if(!atlas.texture||!dxshadow::reusable(shadow,atlas.resident)){
                        nativeCachedShadowMissing=true;++nativeShadowOmitted;continue;
                    }
                }else{
                    if(!atlas.texture||atlas.texture->GetDesc().Width!=UINT64(key.atlasSize)){
                        // One shader table is shared by in-flight buffers.
                        // Resize/repoint only after all old commands are done.
                        flush();
                        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
                        D3D12_RESOURCE_DESC tex{};tex.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
                        tex.Width=UINT64(key.atlasSize);tex.Height=UINT(key.atlasSize);tex.DepthOrArraySize=1;tex.MipLevels=1;
                        tex.Format=DXGI_FORMAT_R32_TYPELESS;tex.SampleDesc.Count=1;
                        tex.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
                        D3D12_CLEAR_VALUE clear{};clear.Format=DXGI_FORMAT_D32_FLOAT;clear.DepthStencil.Depth=1.f;
                        ComPtr<ID3D12Resource> made;
                        check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&tex,
                            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,&clear,IID_PPV_ARGS(&made)),"DX12 actual shadow atlas");
                        atlas.texture=std::move(made);atlas.resident.reset();
                        D3D12_DEPTH_STENCIL_VIEW_DESC depthView{};depthView.Format=DXGI_FORMAT_D32_FLOAT;
                        depthView.ViewDimension=D3D12_DSV_DIMENSION_TEXTURE2D;
                        device->CreateDepthStencilView(atlas.texture.Get(),&depthView,shadowDepthSlot(i));
                        writeShadowSrv(i,atlas.texture.Get());
                    }
                    if(!shadow.triangles.empty()){
                        const auto bytes=UINT(shadow.triangles.size()*sizeof(dxshadow::Position));
                        writeLiveBuffer(shadowCasterUpload[current][i],shadow.triangles.data(),bytes,
                            dxshadow::MaxVertices*sizeof(dxshadow::Position));
                    }
                    plannedShadowPasses[i]=&shadow;
                    nativeShadowTriangles+=shadow.triangles.size()/3;
                }
                binding.atlases[i]=dxshadow::constants(key,shadows.eye);
                binding.options[i]=1.f;
            }
        }
        writeLiveBuffer(shadowBindings[current],&binding,sizeof(binding),65536);
    }
    void drawNativeShadows(UINT current){
        for(unsigned i=0;i<2;++i){
            const auto* pass=plannedShadowPasses[i];if(!pass)continue;
            auto& atlas=shadowAtlases[i];
            // The direct queue orders producer/consumer commands. Clear and
            // sample on the same queue; no read on the texture while writable.
            D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition={atlas.texture.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_DEPTH_WRITE};
            commands->ResourceBarrier(1,&b);
            const auto h=shadowDepthSlot(i);commands->OMSetRenderTargets(0,nullptr,FALSE,&h);
            commands->ClearDepthStencilView(h,D3D12_CLEAR_FLAG_DEPTH,1.f,0,0,nullptr);
            const int side=pass->key.atlasSize;
            const D3D12_VIEWPORT vp{0,0,float(side),float(side),0,1};const D3D12_RECT rect{0,0,side,side};
            commands->RSSetViewports(1,&vp);commands->RSSetScissorRects(1,&rect);
            commands->SetGraphicsRootSignature(shadowRoot.Get());commands->SetPipelineState(shadowPipeline.Get());
            const auto c=dxshadow::constants(pass->key,replay->shadow->eye);
            commands->SetGraphicsRoot32BitConstants(0,16,&c,0);
            commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            if(!pass->triangles.empty()){
                const D3D12_VERTEX_BUFFER_VIEW vertices{shadowCasterUpload[current][i]->GetGPUVirtualAddress(),
                    UINT(pass->triangles.size()*sizeof(dxshadow::Position)),sizeof(dxshadow::Position)};
                commands->IASetVertexBuffers(0,1,&vertices);
                for(const auto& draw:pass->casters)commands->DrawInstanced(draw.count,1,draw.first,0);
            }
            std::swap(b.Transition.StateBefore,b.Transition.StateAfter);
            commands->ResourceBarrier(1,&b);
        }
    }
    void copyLiveGeometry(){
        const auto& mesh=replay->scene.mesh;
        const auto vertexBytes=UINT(mesh.vertices.size()*sizeof(Vertex));
        const auto indexBytes=UINT(mesh.indices.size()*sizeof(std::uint32_t));
        if(UINT64(vertexBytes)+indexBytes>LiveGeometryLimit)
            throw std::runtime_error("DX12 live combined geometry budget exceeded");
        writeLiveBuffer(liveVertex,mesh.vertices.data(),vertexBytes,LiveGeometryLimit);
        writeLiveBuffer(liveIndex,mesh.indices.data(),indexBytes,LiveGeometryLimit);
        vbView={liveVertex->GetGPUVirtualAddress(),vertexBytes,sizeof(Vertex)};
        ibView={liveIndex->GetGPUVirtualAddress(),indexBytes,DXGI_FORMAT_R32_UINT};
    }
    void uploadTemporalMotion(const dxtemporal::Batch& batch){
        if(!temporalActive)return;
        if(batch.vertices.size()!=replay->scene.mesh.vertices.size())
            throw std::runtime_error("DX12 temporal vertex correspondence mismatch");
        const auto bytes=std::uint64_t(batch.vertices.size())*sizeof(dxtemporal::MotionVertex);
        if(!bytes||bytes>dxtemporal::MotionBufferCap)throw std::runtime_error("DX12 temporal motion resource bound");
        writeLiveBuffer(liveMotion,batch.vertices.data(),bytes,dxtemporal::MotionBufferCap);
        motionView={liveMotion->GetGPUVirtualAddress(),UINT(bytes),sizeof(dxtemporal::MotionVertex)};
        const int mode=replay->post->settings.upscaler;
        if(batch.reset||mode!=lastTemporalMode){historyValid=false;temporalFrameIndex=0;dlssPrior=false;}
        lastTemporalMode=mode;
        nativeTemporalMatched=batch.matchedDraws;nativeTemporalRejected=batch.rejectedDraws;
    }
    ComPtr<ID3D12Resource> uploadWorldMaterials(){
        const auto mips=worldmaterial::generate();
        constexpr unsigned count=worldmaterial::Layers*worldmaterial::MipLevels;
        D3D12_RESOURCE_DESC tex{};tex.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        tex.Width=worldmaterial::TextureSize;tex.Height=worldmaterial::TextureSize;
        tex.DepthOrArraySize=worldmaterial::Layers;tex.MipLevels=worldmaterial::MipLevels;
        tex.Format=DXGI_FORMAT_R8G8B8A8_UNORM;tex.SampleDesc.Count=1;
        D3D12_HEAP_PROPERTIES gpu{};gpu.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_HEAP_PROPERTIES cpu{};cpu.Type=D3D12_HEAP_TYPE_UPLOAD;
        ComPtr<ID3D12Resource> resource,staging;
        check(device->CreateCommittedResource(&gpu,D3D12_HEAP_FLAG_NONE,&tex,D3D12_RESOURCE_STATE_COPY_DEST,
            nullptr,IID_PPV_ARGS(&resource)),"DX12 create authored array texture");
        std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> layouts(count);
        std::vector<UINT> rows(count);std::vector<UINT64> rowBytes(count);UINT64 total=0;
        device->GetCopyableFootprints(&tex,0,count,0,layouts.data(),rows.data(),rowBytes.data(),&total);
        if(!total||total>64ull*1024*1024)throw std::runtime_error("invalid world array footprint");
        D3D12_RESOURCE_DESC upload{};upload.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;upload.Width=total;
        upload.Height=1;upload.DepthOrArraySize=1;upload.MipLevels=1;upload.SampleDesc.Count=1;
        upload.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        check(device->CreateCommittedResource(&cpu,D3D12_HEAP_FLAG_NONE,&upload,D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,IID_PPV_ARGS(&staging)),"DX12 create authored array staging");
        void* data=nullptr;const D3D12_RANGE noReads{0,0};
        check(staging->Map(0,&noReads,&data),"DX12 map authored array");
        try{
            for(unsigned layer=0;layer<worldmaterial::Layers;++layer)for(unsigned mip=0;mip<worldmaterial::MipLevels;++mip){
                const auto k=worldmaterial::subresource(layer,mip);const auto& f=layouts[k];
                if(f.Offset>=total||rows[k]!=mips[mip].size||rowBytes[k]!=mips[mip].size*4||f.Footprint.Depth!=1)
                    throw std::runtime_error("invalid world array slice footprint");
                worldmaterial::copyLayer(mips[mip],layer,std::span<std::uint8_t>(static_cast<std::uint8_t*>(data)+f.Offset,
                    static_cast<std::size_t>(total-f.Offset)),f.Footprint.RowPitch);
            }
        }catch(...){staging->Unmap(0,nullptr);throw;}
        staging->Unmap(0,nullptr);
        check(allocator[0]->Reset(),"DX12 authored array allocator reset");
        check(commands->Reset(allocator[0].Get(),nullptr),"DX12 authored array list reset");
        for(unsigned j=0;j<count;++j){
            D3D12_TEXTURE_COPY_LOCATION from{},to{};
            from.pResource=staging.Get();from.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;from.PlacedFootprint=layouts[j];
            to.pResource=resource.Get();to.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;to.SubresourceIndex=j;
            commands->CopyTextureRegion(&to,0,0,0,&from,nullptr);
        }
        D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource=resource.Get();barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        barrier.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        commands->ResourceBarrier(1,&barrier);
        check(commands->Close(),"DX12 authored array list close");ID3D12CommandList* lists[]{commands.Get()};
        queue->ExecuteCommandLists(1,lists);const auto value=nextFence++;
        check(queue->Signal(fence.Get(),value),"DX12 authored array upload signal");await(value);
        return resource;
    }
    ComPtr<ID3D12Resource> uploadR8(std::span<const dxgeology::Mip> mips,bool volume){
        if(mips.empty()||mips.size()>16)throw std::runtime_error("invalid R8 mip chain");
        const auto& top=mips.front();
        D3D12_RESOURCE_DESC tex{};tex.Dimension=volume?D3D12_RESOURCE_DIMENSION_TEXTURE3D:D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        tex.Width=top.width;tex.Height=top.height;tex.DepthOrArraySize=static_cast<UINT16>(top.depth);
        tex.MipLevels=static_cast<UINT16>(mips.size());tex.Format=DXGI_FORMAT_R8_UNORM;
        tex.SampleDesc.Count=1;tex.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
        D3D12_HEAP_PROPERTIES gpu{};gpu.Type=D3D12_HEAP_TYPE_DEFAULT;
        D3D12_HEAP_PROPERTIES cpu{};cpu.Type=D3D12_HEAP_TYPE_UPLOAD;
        ComPtr<ID3D12Resource> resource,staging;
        check(device->CreateCommittedResource(&gpu,D3D12_HEAP_FLAG_NONE,&tex,D3D12_RESOURCE_STATE_COPY_DEST,
            nullptr,IID_PPV_ARGS(&resource)),"DX12 create R8 texture");
        std::array<D3D12_PLACED_SUBRESOURCE_FOOTPRINT,16> layout{};
        std::array<UINT,16> rows{};std::array<UINT64,16> rowBytes{};
        UINT64 total=0;const UINT n=static_cast<UINT>(mips.size());
        device->GetCopyableFootprints(&tex,0,n,0,layout.data(),rows.data(),rowBytes.data(),&total);
        if(!total||total>128ull*1024*1024)throw std::runtime_error("invalid R8 texture footprint");
        D3D12_RESOURCE_DESC upload{};upload.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;upload.Width=total;
        upload.Height=1;upload.DepthOrArraySize=1;upload.MipLevels=1;upload.SampleDesc.Count=1;
        upload.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        check(device->CreateCommittedResource(&cpu,D3D12_HEAP_FLAG_NONE,&upload,D3D12_RESOURCE_STATE_GENERIC_READ,
             nullptr,IID_PPV_ARGS(&staging)),"DX12 create R8 staging");
        void* mapped=nullptr;const D3D12_RANGE noReads{0,0};
        check(staging->Map(0,&noReads,&mapped),"DX12 map R8 staging");
        try{
            for(UINT j=0;j<n;++j){
                const auto& f=layout[j];const auto& m=mips[j];
                if(rows[j]!=m.height||rowBytes[j]!=m.width||f.Footprint.Depth!=m.depth||f.Offset>=total)
                    throw std::runtime_error("invalid R8 mip footprint");
                dxgeology::copyR8(static_cast<std::uint8_t*>(mapped)+f.Offset,static_cast<std::size_t>(total-f.Offset),
                    f.Footprint.RowPitch,m.bytes.data(),m.bytes.size(),m.width,m.height,m.depth);
            }
        }catch(...){staging->Unmap(0,nullptr);throw;}
        staging->Unmap(0,nullptr);
        check(allocator[0]->Reset(),"DX12 R8 allocator reset");
        check(commands->Reset(allocator[0].Get(),nullptr),"DX12 R8 list reset");
        for(UINT j=0;j<n;++j){
            D3D12_TEXTURE_COPY_LOCATION from{},to{};
            from.pResource=staging.Get();from.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;from.PlacedFootprint=layout[j];
            to.pResource=resource.Get();to.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;to.SubresourceIndex=j;
            commands->CopyTextureRegion(&to,0,0,0,&from,nullptr);
        }
        D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource=resource.Get();barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        barrier.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        commands->ResourceBarrier(1,&barrier);
        check(commands->Close(),"DX12 R8 list close");ID3D12CommandList* submitted[]{commands.Get()};
        queue->ExecuteCommandLists(1,submitted);const auto value=nextFence++;
        check(queue->Signal(fence.Get(),value),"DX12 R8 upload signal");await(value);
        return resource;
    }
    void initializeReplayHud(std::ostream& log){
        if(!replay || !replay->hud){hudVertexCount=0;return;}
        const auto& hud=*replay->hud;
        dxreplay::validateHud(hud);
        const bool firstHud=!hudPipeline;
        if(firstHud||liveHudAtlas.get()!=hud.atlases.get()){
            const auto makeAtlas=[&](unsigned w,unsigned h,const auto& pixels){
                dxgeology::Mip mip{w,h,1,{}};
                mip.bytes.assign(pixels.begin(),pixels.end());
                return uploadR8(std::span<const dxgeology::Mip>(&mip,1),false);
            };
            hudAtlases[0]=makeAtlas(dxhud::Atlases::GlyphWidth,dxhud::Atlases::GlyphHeight,hud.atlases->glyphs);
            hudAtlases[1]=makeAtlas(dxhud::Atlases::MenuWidth,dxhud::Atlases::MenuHeight,hud.atlases->menu);
            D3D12_DESCRIPTOR_HEAP_DESC heap{};
            heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
            heap.NumDescriptors=2;
            heap.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            if(!hudAtlasHeap)check(device->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&hudAtlasHeap)),
                "DX12 HUD atlas heap");
            const auto start=hudAtlasHeap->GetCPUDescriptorHandleForHeapStart();
            const auto step=device->GetDescriptorHandleIncrementSize(heap.Type);
            D3D12_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format=DXGI_FORMAT_R8_UNORM;view.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
            view.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            view.Texture2D.MipLevels=1;
            for(std::size_t j=0;j<hudAtlases.size();++j){
                D3D12_CPU_DESCRIPTOR_HANDLE slot{start.ptr+j*SIZE_T(step)};
                device->CreateShaderResourceView(hudAtlases[j].Get(),&view,slot);
            }

            liveHudAtlas=hud.atlases;
        }
        if(firstHud){
            D3D12_DESCRIPTOR_RANGE range{};
            range.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;range.NumDescriptors=2;range.BaseShaderRegister=0;
            D3D12_ROOT_PARAMETER params[2]{};
            params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
            params[0].Constants={0,0,4};params[0].ShaderVisibility=D3D12_SHADER_VISIBILITY_VERTEX;
            params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
            params[1].DescriptorTable={1,&range};params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
            D3D12_STATIC_SAMPLER_DESC sampler{};
            sampler.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;
            sampler.MaxAnisotropy=1;
            sampler.MaxLOD=D3D12_FLOAT32_MAX;
            sampler.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
            D3D12_ROOT_SIGNATURE_DESC root{};
            root.NumParameters=2;root.pParameters=params;
            root.NumStaticSamplers=1;root.pStaticSamplers=&sampler;
            root.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
            ComPtr<ID3DBlob> blob,errors;
            check(D3D12SerializeRootSignature(&root,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&errors),
                  "DX12 HUD serialize root signature");
            check(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),
                  IID_PPV_ARGS(&hudRoots)),"DX12 HUD create root signature");
            const auto vs=compile("hudVS","vs_5_0",true,dxhud::Hlsl);
            const auto ps=compile("hudPS","ps_5_0",true,dxhud::Hlsl);
            const D3D12_INPUT_ELEMENT_DESC attrs[]{
                {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,8,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,16,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"TEXCOORD",1,DXGI_FORMAT_R32_FLOAT,0,32,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}
            };
            D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
            p.pRootSignature=hudRoots.Get();
            p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};
            p.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
            p.InputLayout={attrs,4};p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            p.SampleMask=UINT_MAX;p.SampleDesc.Count=1;p.NumRenderTargets=1;p.RTVFormats[0]=kPixelFormat;
            p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
            p.RasterizerState.DepthClipEnable=TRUE;
            p.DepthStencilState.DepthEnable=FALSE;p.DepthStencilState.StencilEnable=FALSE;
            p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
            p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
            auto& blend=p.BlendState.RenderTarget[0];
            blend.BlendEnable=TRUE;
            blend.SrcBlend=blend.SrcBlendAlpha=D3D12_BLEND_SRC_ALPHA;
            blend.DestBlend=blend.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;
            blend.BlendOp=blend.BlendOpAlpha=D3D12_BLEND_OP_ADD;
            blend.LogicOp=D3D12_LOGIC_OP_NOOP;
            blend.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
            check(device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&hudPipeline)),"DX12 HUD create pipeline");

        }
        if(liveReplay){
            hudVertexCount=static_cast<UINT>(hud.triangles.size());
            const auto bytes=UINT(hudVertexCount*sizeof(dxhud::Vertex));
            writeLiveBuffer(hudVertices,hud.triangles.data(),bytes,
                UINT(dxhud::MaxVertices*sizeof(dxhud::Vertex)));
            hudVertexView={hudVertices->GetGPUVirtualAddress(),bytes,sizeof(dxhud::Vertex)};
        }else{
            // The bounded archived triangles are immutable for the lifetime of
            // this replay. Keep one upload-heap VB, not one copy per backbuffer.
            hudVertexCount=static_cast<UINT>(hud.triangles.size());
            const auto vertexBytes=UINT(hudVertexCount*sizeof(dxhud::Vertex));
            D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_UPLOAD;
            D3D12_RESOURCE_DESC buffer{};
            buffer.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;buffer.Width=vertexBytes;
            buffer.Height=1;buffer.DepthOrArraySize=1;buffer.MipLevels=1;
            buffer.SampleDesc.Count=1;buffer.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&buffer,
                D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&hudVertices)),
                "DX12 HUD vertex buffer");
            void* memory=nullptr;
            const D3D12_RANGE noRead{0,0},written{0,vertexBytes};
            check(hudVertices->Map(0,&noRead,&memory),"DX12 HUD map geometry");
            std::memcpy(memory,hud.triangles.data(),vertexBytes);
            hudVertices->Unmap(0,&written);
            hudVertexView={hudVertices->GetGPUVirtualAddress(),vertexBytes,sizeof(dxhud::Vertex)};
        }
        if(firstHud)log<<"DX12 authored HUD: "<<hudVertexCount/3
           <<" ordered triangles, glyph and menu R8 atlases; overlay HLSL compiled with warnings as errors.\n";
    }
    void drawReplayHud(UINT current,D3D12_CPU_DESCRIPTOR_HANDLE slot){
        if(!hudVertexCount)return;
        const auto drawable=targets[current]->GetDesc();
        const auto w=static_cast<unsigned>(drawable.Width),h=drawable.Height;
        if(!replay || w!=replay->width || h!=replay->height)
            throw std::runtime_error("DX12 replay HUD drawable changed");
        const dxhud::Constants viewportSize{float(w),float(h),{}};
        const D3D12_VIEWPORT viewport{0,0,float(w),float(h),0,1};
        const D3D12_RECT scissor{0,0,LONG(w),LONG(h)};
        commands->OMSetRenderTargets(1,&slot,FALSE,nullptr);
        commands->RSSetViewports(1,&viewport);commands->RSSetScissorRects(1,&scissor);
        commands->SetPipelineState(hudPipeline.Get());
        commands->SetGraphicsRootSignature(hudRoots.Get());
        commands->SetGraphicsRoot32BitConstants(0,4,&viewportSize,0);
        ID3D12DescriptorHeap* heaps[]{hudAtlasHeap.Get()};
        commands->SetDescriptorHeaps(1,heaps);
        commands->SetGraphicsRootDescriptorTable(1,hudAtlasHeap->GetGPUDescriptorHandleForHeapStart());
        commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commands->IASetVertexBuffers(0,1,&hudVertexView);
        commands->DrawInstanced(hudVertexCount,1,0,0);
    }
    void createTargets(){
        auto base=rtvHeap->GetCPUDescriptorHandleForHeapStart();
        for(UINT i=0;i<kBufferCount;++i){
            check(swap->GetBuffer(i,IID_PPV_ARGS(&targets[i])),"D3D12 swapchain GetBuffer");
            D3D12_CPU_DESCRIPTOR_HANDLE slot{base.ptr+SIZE_T(i)*rtvStep};
            device->CreateRenderTargetView(targets[i].Get(),nullptr,slot);
        }
    }
    int samples()const{return postTargets?postTargets->samples:1;}
    void refreshPostConstants(){
        if(!postTargets)return;
        const auto encoding= samples()>1&&!resolvedDepth?dxpost::DepthEncoding::None:
            dxframe::logarithmicDepth(replay->view)?dxpost::DepthEncoding::LogarithmicZeroToOne:
                dxpost::DepthEncoding::DeviceZeroToOne;
        postConstants=dxpost::pack(*replay->post,replay->view,*postTargets,encoding);
        postConstants.effects[3]=ssrActive&&encoding!=dxpost::DepthEncoding::None?1.f:0.f;
    }
    void makeSceneResource(const D3D12_RESOURCE_DESC& desc,D3D12_RESOURCE_STATES state,
                           const D3D12_CLEAR_VALUE* clear,ComPtr<ID3D12Resource>& out,const char* label){
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
        const auto hr=device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&desc,state,clear,IID_PPV_ARGS(&out));
        if(samples()>1&&(hr==E_OUTOFMEMORY||hr==E_INVALIDARG||hr==DXGI_ERROR_UNSUPPORTED))throw MsAllocationFailure{};
        check(hr,label);
    }
    void createDepth(unsigned w,unsigned h){
        D3D12_RESOURCE_DESC texture{};
        texture.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        texture.Width=w;texture.Height=h;texture.DepthOrArraySize=1;
        texture.MipLevels=1;texture.Format=postTargets?DXGI_FORMAT_R32_TYPELESS:DXGI_FORMAT_D32_FLOAT;
        texture.SampleDesc.Count=UINT(samples());texture.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
        texture.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE clear{};clear.Format=DXGI_FORMAT_D32_FLOAT;
        clear.DepthStencil.Depth=1.f;
        makeSceneResource(texture,D3D12_RESOURCE_STATE_DEPTH_WRITE,&clear,depth,"D3D12 depth resource");
        D3D12_DEPTH_STENCIL_VIEW_DESC dsv{};dsv.Format=DXGI_FORMAT_D32_FLOAT;
        dsv.ViewDimension=samples()>1?D3D12_DSV_DIMENSION_TEXTURE2DMS:D3D12_DSV_DIMENSION_TEXTURE2D;
        device->CreateDepthStencilView(depth.Get(),&dsv,dsvHeap->GetCPUDescriptorHandleForHeapStart());
    }
    void createPostPipeline(){
        if(!postTargets)return;
        D3D12_DESCRIPTOR_RANGE srvs{};srvs.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        srvs.NumDescriptors=9;srvs.BaseShaderRegister=0;
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants={0,0,36};params[0].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable={1,&srvs};params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_STATIC_SAMPLER_DESC sample{};sample.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sample.AddressU=sample.AddressV=sample.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sample.MaxLOD=D3D12_FLOAT32_MAX;sample.MaxAnisotropy=1;sample.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        sample.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=2;desc.pParameters=params;
        desc.NumStaticSamplers=1;desc.pStaticSamplers=&sample;desc.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> blob,err;
        check(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&err),"DX12 post root serialize");
        check(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&postRoot)),"DX12 post root");
        auto vs=compile("postVS","vs_5_0",true,dxpost::ShaderHlsl);
        auto ps=compile("postPS","ps_5_0",true,dxpost::ShaderHlsl);
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};p.pRootSignature=postRoot.Get();
        p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};p.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
        p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.SampleMask=UINT_MAX;p.SampleDesc.Count=1;p.NumRenderTargets=1;p.RTVFormats[0]=kPixelFormat;
        p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        p.RasterizerState.DepthClipEnable=TRUE;p.DepthStencilState.DepthEnable=FALSE;p.DepthStencilState.StencilEnable=FALSE;
        p.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        check(device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&postPipeline)),"DX12 post graphics pipeline");
        {
            const auto source=std::string(dxpost::ShaderHlsl)+dxpost::TemporalHlsl;
            auto temporalPS=compile("temporalPS","ps_5_0",true,source);
            auto tp=p;tp.PS={temporalPS->GetBufferPointer(),temporalPS->GetBufferSize()};
            tp.NumRenderTargets=2;tp.RTVFormats[0]=DXGI_FORMAT_R16G16B16A16_FLOAT;
            tp.RTVFormats[1]=DXGI_FORMAT_R32_FLOAT;tp.BlendState.IndependentBlendEnable=TRUE;
            tp.BlendState.RenderTarget[1].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
            const auto hr=device->CreateGraphicsPipelineState(&tp,IID_PPV_ARGS(&temporalPipeline));
            if(hr!=E_INVALIDARG&&hr!=E_OUTOFMEMORY&&hr!=DXGI_ERROR_UNSUPPORTED)check(hr,"DX12 temporal PSO");
        }
        if(depthResolveSupported){
            const auto source=std::string(dxpost::ShaderHlsl)+dxpost::DepthResolveHlsl;
            auto dep=compile("resolveDepthPS","ps_5_0",true,source);
            p.PS={dep->GetBufferPointer(),dep->GetBufferSize()};p.RTVFormats[0]=DXGI_FORMAT_R32_FLOAT;
            const auto status=device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&depthResolvePipeline));
            if(status!=E_INVALIDARG&&status!=E_OUTOFMEMORY&&status!=DXGI_ERROR_UNSUPPORTED)
                check(status,"DX12 depth resolve pipeline");
            auto both=compile("resolveDepthSurfacePS","ps_5_0",true,source);
            p.PS={both->GetBufferPointer(),both->GetBufferSize()};p.NumRenderTargets=2;
            p.RTVFormats[1]=DXGI_FORMAT_R8G8B8A8_UNORM;
            p.BlendState.IndependentBlendEnable=TRUE;
            p.BlendState.RenderTarget[1].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
            const auto combinedStatus=device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&depthSurfaceResolvePipeline));
            if(combinedStatus!=E_INVALIDARG&&combinedStatus!=E_OUTOFMEMORY&&combinedStatus!=DXGI_ERROR_UNSUPPORTED)
                check(combinedStatus,"DX12 reflection surface resolve pipeline");
        }
        D3D12_DESCRIPTOR_HEAP_DESC heap{};heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;heap.NumDescriptors=18;
        heap.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        check(device->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&postHeap)),"DX12 post descriptor heap");
    }
    void resetScene(){
        streamline.reset();dlssOutput.Reset();dlssEvaluated=false;dlssPrior=false;
        depth.Reset();sceneColor.Reset();msColor.Reset();resolvedDepth.Reset();
        reflectionSurface.Reset();msReflectionSurface.Reset();ssrActive=false;
        motionSurface.Reset();reactiveSurface.Reset();
        for(auto& image:historyColor)image.Reset();
        for(auto& image:historyDepth)image.Reset();
        temporalActive=false;historyValid=false;temporalFrameIndex=0;historyIndex=0;
    }
    bool wantsTemporal()const{
        if(!liveReplay||temporalRefused||!replay||!replay->post||!postTargets||!temporalPipeline||
           !replay->post->settings.upscaler||samples()!=1)return false;
        const auto bytes=dxtemporal::historyBytes(unsigned(postTargets->width),unsigned(postTargets->height),
            unsigned(postTargets->outputWidth),unsigned(postTargets->outputHeight));
        return postTargets->bytes<=sceneBudgetBytes&&bytes<=sceneBudgetBytes-postTargets->bytes&&
            dxpost::reflectionBytes(*postTargets)<=sceneBudgetBytes-postTargets->bytes-bytes;
    }
    bool wantsSSR()const{
        if(proofSkipSSR||ssrRefused||!replay||!postTargets||replay->detail<2||!replay->water)return false;
        const auto reserved=wantsTemporal()?dxtemporal::historyBytes(unsigned(postTargets->width),unsigned(postTargets->height),
            unsigned(postTargets->outputWidth),unsigned(postTargets->outputHeight)):0ull;
        if(reserved>sceneBudgetBytes||!dxpost::reflectionBudget(*postTargets,sceneBudgetBytes-reserved))return false;
        if(samples()>1&&(!depthResolvePipeline||!depthSurfaceResolvePipeline||
                        !(supportedSamples(DXGI_FORMAT_R8G8B8A8_UNORM)&unsigned(samples()))))return false;
        D3D12_FEATURE_DATA_FORMAT_SUPPORT format{DXGI_FORMAT_R8G8B8A8_UNORM};
        return SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&format,sizeof(format)))&&
            (format.Support1&D3D12_FORMAT_SUPPORT1_RENDER_TARGET)&&(format.Support1&D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE);
    }
    D3D12_CPU_DESCRIPTOR_HANDLE sceneRtv(unsigned offset=0)const{
        const auto begin=rtvHeap->GetCPUDescriptorHandleForHeapStart();
        return {begin.ptr+SIZE_T(kBufferCount+offset)*rtvStep};
    }
    void createSceneResources(unsigned w,unsigned h){
        if(!postTargets){createDepth(w,h);return;}
        const auto& plan=*postTargets;
        const bool ms=samples()>1;
        createDepth(unsigned(plan.width),unsigned(plan.height));
        D3D12_RESOURCE_DESC tex{};tex.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        tex.Width=UINT64(plan.width);tex.Height=UINT(plan.height);tex.DepthOrArraySize=1;tex.MipLevels=1;
        tex.Format=sceneFormat;tex.SampleDesc.Count=1;
        tex.Flags=ms?D3D12_RESOURCE_FLAG_NONE:D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_CLEAR_VALUE clear{};clear.Format=sceneFormat;clear.Color[3]=1.f;
        makeSceneResource(tex,ms?D3D12_RESOURCE_STATE_RESOLVE_DEST:D3D12_RESOURCE_STATE_RENDER_TARGET,
                          ms?nullptr:&clear,sceneColor,"DX12 resolved scene color");
        if(ms){
            tex.SampleDesc.Count=UINT(samples());tex.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            makeSceneResource(tex,D3D12_RESOURCE_STATE_RENDER_TARGET,&clear,msColor,"DX12 MSAA scene color");
            if(depthResolvePipeline){
                tex.SampleDesc.Count=1;tex.Format=DXGI_FORMAT_R32_FLOAT;
                makeSceneResource(tex,D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,resolvedDepth,"DX12 resolved scene depth");
                device->CreateRenderTargetView(resolvedDepth.Get(),nullptr,sceneRtv(1));
            }
        }
        device->CreateRenderTargetView(ms?msColor.Get():sceneColor.Get(),nullptr,sceneRtv());
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=sceneFormat;
        srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.Texture2D.MipLevels=1;
        const auto base=postHeap->GetCPUDescriptorHandleForHeapStart();
        device->CreateShaderResourceView(sceneColor.Get(),&srv,base);
        srv.Format=DXGI_FORMAT_R32_FLOAT;
        const UINT step=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        device->CreateShaderResourceView(ms?resolvedDepth.Get():depth.Get(),&srv,{base.ptr+step});
        srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2DMS;
        device->CreateShaderResourceView(resolvedDepth?depth.Get():nullptr,&srv,{base.ptr+2u*step});
        const bool requestSSR=wantsSSR(),requestTemporal=wantsTemporal();
        if(requestSSR||requestTemporal){
            // Normal/material mask is optional; an allocation refusal leaves
            // the original color/depth target intact instead of dropping AA.
            D3D12_RESOURCE_DESC mask=tex;
            mask.Format=DXGI_FORMAT_R8G8B8A8_UNORM;mask.SampleDesc.Count=1;
            mask.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
            const auto alloc=[&](const D3D12_RESOURCE_DESC& d,ComPtr<ID3D12Resource>& out){
                const auto hr=device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,
                    D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&out));
                if(hr==E_OUTOFMEMORY||hr==E_INVALIDARG||hr==DXGI_ERROR_UNSUPPORTED)return false;
                check(hr,"DX12 optional SSR normal/material target");return true;
            };
            bool ok=alloc(mask,reflectionSurface);
            if(ok&&ms){mask.SampleDesc.Count=UINT(samples());ok=alloc(mask,msReflectionSurface);}
            if(ok){
                device->CreateRenderTargetView(ms?msReflectionSurface.Get():reflectionSurface.Get(),nullptr,sceneRtv(2));
                if(ms)device->CreateRenderTargetView(reflectionSurface.Get(),nullptr,sceneRtv(3));
                ssrActive=requestSSR;
            }else{reflectionSurface.Reset();msReflectionSurface.Reset();ssrRefused=true;temporalRefused=true;}
        }
        srv.Format=DXGI_FORMAT_R8G8B8A8_UNORM;srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        device->CreateShaderResourceView(reflectionSurface.Get(),&srv,{base.ptr+3u*step});
        srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2DMS;
        device->CreateShaderResourceView(msReflectionSurface.Get(),&srv,{base.ptr+4u*step});
        if(requestTemporal&&reflectionSurface&&!ms){
            const auto alloc=[&](unsigned width,unsigned height,DXGI_FORMAT format,
                                 D3D12_RESOURCE_STATES state,ComPtr<ID3D12Resource>& out){
                D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
                d.Width=width;d.Height=height;d.DepthOrArraySize=1;d.MipLevels=1;d.Format=format;
                d.SampleDesc.Count=1;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
                if(format==DXGI_FORMAT_R16G16B16A16_FLOAT)d.Flags|=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
                D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
                const auto hr=device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&out));
                if(hr==E_OUTOFMEMORY||hr==E_INVALIDARG||hr==DXGI_ERROR_UNSUPPORTED)return false;
                check(hr,"DX12 temporal target");return true;
            };
            const auto rt=D3D12_RESOURCE_STATE_RENDER_TARGET,read=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            const unsigned iw=unsigned(plan.width),ih=unsigned(plan.height),ow=plan.outputWidth,oh=plan.outputHeight;
            bool ok=alloc(iw,ih,DXGI_FORMAT_R16G16_FLOAT,rt,motionSurface)&&alloc(iw,ih,DXGI_FORMAT_R16G16_FLOAT,rt,reactiveSurface);
            for(unsigned i=0;i<2&&ok;++i)
                ok=alloc(ow,oh,DXGI_FORMAT_R16G16B16A16_FLOAT,read,historyColor[i])&&
                   alloc(ow,oh,DXGI_FORMAT_R32_FLOAT,read,historyDepth[i]);
            if(ok){
                device->CreateRenderTargetView(motionSurface.Get(),nullptr,sceneRtv(4));
                device->CreateRenderTargetView(reactiveSurface.Get(),nullptr,sceneRtv(5));
                for(unsigned i=0;i<2;++i){
                    device->CreateRenderTargetView(historyColor[i].Get(),nullptr,sceneRtv(6+2*i));
                    device->CreateRenderTargetView(historyDepth[i].Get(),nullptr,sceneRtv(7+2*i));
                }
                temporalActive=true;historyValid=false;temporalFrameIndex=0;historyIndex=0;
                // Separate output: an unsuccessful vendor evaluation cannot
                // overwrite the already valid deterministic fallback history.
                const auto history=dxtemporal::historyBytes(iw,ih,ow,oh);
                const auto mask=dxpost::reflectionBytes(plan);
                const auto extra=8ull*ow*oh;
                if(streamline.available()&&plan.bytes+history+mask<=sceneBudgetBytes&&
                   extra<=sceneBudgetBytes-plan.bytes-history-mask)
                    (void)alloc(ow,oh,DXGI_FORMAT_R16G16B16A16_FLOAT,read,dlssOutput);

            }else{
                temporalRefused=true;motionSurface.Reset();reactiveSurface.Reset();
                for(auto& image:historyColor)image.Reset();
                for(auto& image:historyDepth)image.Reset();
            }
        }
        srv.Format=DXGI_FORMAT_R16G16_FLOAT;srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        device->CreateShaderResourceView(motionSurface.Get(),&srv,{base.ptr+5u*step});
        device->CreateShaderResourceView(reactiveSurface.Get(),&srv,{base.ptr+6u*step});
        srv.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        device->CreateShaderResourceView(nullptr,&srv,{base.ptr+7u*step});
        srv.Format=DXGI_FORMAT_R32_FLOAT;
        device->CreateShaderResourceView(nullptr,&srv,{base.ptr+8u*step});
        refreshPostConstants();
    }
    void createScene(unsigned w,unsigned h){
        // An actually refused MS allocation must not poison the single-
        // sample path or loop on future live packets. Cap retries to 8→4→2→1.
        for(;;){
            try{createSceneResources(w,h);return;}
            catch(const MsAllocationFailure&){
                msaaDisabled|=unsigned(samples());
                resetScene();
                auto pass=*replay->post;
                pass.drawableWidth=postTargets->outputWidth;pass.drawableHeight=postTargets->outputHeight;
                pass.sceneWidth=postTargets->width;pass.sceneHeight=postTargets->height;
                auto next=planLivePost(pass);
                next.limitedResolution=postTargets->limitedResolution;
                postTargets=next;
            }
        }
    }
    void transition(ID3D12Resource* resource,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to){
        D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition={resource,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,from,to};
        commands->ResourceBarrier(1,&b);
    }
    void postViewport(unsigned w,unsigned h){
        D3D12_VIEWPORT vp{0,0,FLOAT(w),FLOAT(h),0,1};
        D3D12_RECT rect{0,0,LONG(w),LONG(h)};commands->RSSetViewports(1,&vp);commands->RSSetScissorRects(1,&rect);
    }
    void postTriangle(){
        commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commands->IASetVertexBuffers(0,0,nullptr);commands->IASetIndexBuffer(nullptr);
        commands->DrawInstanced(3,1,0,0);
    }
    void drawTemporalPost(D3D12_CPU_DESCRIPTOR_HANDLE slot,unsigned w,unsigned h){
        const auto read=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,rt=D3D12_RESOURCE_STATE_RENDER_TARGET;
        const unsigned write=1u-historyIndex;
        const UINT step=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        const auto cpu=postHeap->GetCPUDescriptorHandleForHeapStart();
        const auto gpu=postHeap->GetGPUDescriptorHandleForHeapStart();
        const auto srv=[&](unsigned i,ID3D12Resource* resource,DXGI_FORMAT format){
            D3D12_SHADER_RESOURCE_VIEW_DESC d{};d.Format=format;d.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
            d.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;d.Texture2D.MipLevels=1;
            device->CreateShaderResourceView(resource,&d,{cpu.ptr+SIZE_T(i)*step});
        };
        srv(7,historyColor[historyIndex].Get(),DXGI_FORMAT_R16G16B16A16_FLOAT);
        srv(8,historyDepth[historyIndex].Get(),DXGI_FORMAT_R32_FLOAT);
        srv(9,historyColor[write].Get(),DXGI_FORMAT_R16G16B16A16_FLOAT);
        srv(10,historyDepth[write].Get(),DXGI_FORMAT_R32_FLOAT);
        // The post pass has no SSR recursion. Bind null descriptors for
        // unused slots, preserving a separate immutable table for each pass.
        for(unsigned i=11;i<18;++i)srv(i,nullptr,DXGI_FORMAT_R8G8B8A8_UNORM);
        transition(motionSurface.Get(),rt,read);transition(reactiveSurface.Get(),rt,read);
        transition(historyColor[write].Get(),read,rt);transition(historyDepth[write].Get(),read,rt);
        const D3D12_CPU_DESCRIPTOR_HANDLE slots[]{sceneRtv(6+2*write),sceneRtv(7+2*write)};
        commands->OMSetRenderTargets(2,slots,FALSE,nullptr);postViewport(w,h);
        auto temporalConstants=postConstants;
        temporalConstants.temporal={currentJitter[0],currentJitter[1],historyValid?1.f:0.f,.88f};
        commands->SetGraphicsRoot32BitConstants(0,36,&temporalConstants,0);
        commands->SetGraphicsRootDescriptorTable(1,gpu);
        commands->SetPipelineState(temporalPipeline.Get());postTriangle();
        commands->OMSetRenderTargets(1,&slot,FALSE,nullptr);
        transition(historyColor[write].Get(),rt,read);transition(historyDepth[write].Get(),rt,read);
        dlssEvaluated=false;
        // The engine uses logarithmic depth for extreme scale ratios, and SSR
        // is currently composed by the in-house TSU. Neither may be silently
        // fed to a vendor path that cannot represent those exact inputs.
        if(dlssOutput&&streamline.available()&&!ssrActive&&!dxframe::logarithmicDepth(replay->view)){
            transition(dlssOutput.Get(),read,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            View camera=replay->view;camera.camera=replay->originalCamera;
            dxsl::Input in{sceneColor.Get(),depth.Get(),motionSurface.Get(),reactiveSurface.Get(),dlssOutput.Get(),
                commands.Get(),camera,previousTemporalView,!historyValid||!dlssPrior,postTargets->linearHdr,
                unsigned(replay->post->settings.upscaler),unsigned(postTargets->width),unsigned(postTargets->height),w,h,currentJitter};
            dlssEvaluated=streamline.run(in);
            D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
            barrier.UAV.pResource=dlssOutput.Get();commands->ResourceBarrier(1,&barrier);
            transition(dlssOutput.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,read);
            if(dlssEvaluated)srv(9,dlssOutput.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT);
            previousTemporalView=camera;
            // Streamline may change the bound pipeline and descriptor tables.
            commands->SetGraphicsRootSignature(postRoot.Get());
            ID3D12DescriptorHeap* hps[]{postHeap.Get()};commands->SetDescriptorHeaps(1,hps);
            commands->OMSetRenderTargets(1,&slot,FALSE,nullptr);postViewport(w,h);
        }
        dlssPrior=dlssEvaluated;
        transition(motionSurface.Get(),read,rt);transition(reactiveSurface.Get(),read,rt);
        auto final=postConstants;
        final.texels={1.f/w,1.f/h,1.f/w,1.f/h};
        final.mode[0]=0;final.effects[3]=0; // no second SSR/FXAA
        commands->SetGraphicsRoot32BitConstants(0,36,&final,0);
        commands->SetGraphicsRootDescriptorTable(1,{gpu.ptr+9ull*step});
        commands->SetPipelineState(postPipeline.Get());postTriangle();
        historyIndex=write;
    }
    void drawReplayPost(D3D12_CPU_DESCRIPTOR_HANDLE slot,unsigned w,unsigned h){
        if(!postTargets)return;
        const bool ms=samples()>1;
        const auto read=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        const auto rt=D3D12_RESOURCE_STATE_RENDER_TARGET;
        const auto writeDepth=D3D12_RESOURCE_STATE_DEPTH_WRITE;
        const auto colorBefore=ms?D3D12_RESOURCE_STATE_RESOLVE_DEST:rt;
        commands->OMSetRenderTargets(1,&slot,FALSE,nullptr);
        if(ms){
            transition(msColor.Get(),rt,D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
            commands->ResolveSubresource(sceneColor.Get(),0,msColor.Get(),0,sceneFormat);
            transition(msColor.Get(),D3D12_RESOURCE_STATE_RESOLVE_SOURCE,rt);
        }
        commands->SetGraphicsRootSignature(postRoot.Get());
        ID3D12DescriptorHeap* heaps[]{postHeap.Get()};commands->SetDescriptorHeaps(1,heaps);
        commands->SetGraphicsRoot32BitConstants(0,36,&postConstants,0);
        commands->SetGraphicsRootDescriptorTable(1,postHeap->GetGPUDescriptorHandleForHeapStart());
        if(ms&&resolvedDepth){
            // The hardware depth/texture view is the ONLY input. The closest
            // covered sample retains thin foreground at antialiased silhouettes.
            transition(depth.Get(),writeDepth,read);
            const D3D12_CPU_DESCRIPTOR_HANDLE slots[]{sceneRtv(1),sceneRtv(3)};
            if(ssrActive)transition(msReflectionSurface.Get(),rt,read);
            commands->OMSetRenderTargets(ssrActive?2u:1u,slots,FALSE,nullptr);
            postViewport(unsigned(postTargets->width),unsigned(postTargets->height));
            commands->SetPipelineState(ssrActive?depthSurfaceResolvePipeline.Get():depthResolvePipeline.Get());
            postTriangle();
            if(ssrActive)transition(msReflectionSurface.Get(),read,rt);
            commands->OMSetRenderTargets(1,&slot,FALSE,nullptr);
            transition(depth.Get(),read,writeDepth);
            transition(resolvedDepth.Get(),rt,read);
        }else if(!ms)transition(depth.Get(),writeDepth,read);
        transition(sceneColor.Get(),colorBefore,read);
        if(ssrActive||temporalActive)transition(reflectionSurface.Get(),rt,read);
        postViewport(w,h);
        if(temporalActive)drawTemporalPost(slot,w,h);
        else{commands->SetPipelineState(postPipeline.Get());postTriangle();}
        transition(sceneColor.Get(),read,colorBefore);
        if(ssrActive||temporalActive)transition(reflectionSurface.Get(),read,rt);
        if(ms&&resolvedDepth)transition(resolvedDepth.Get(),read,rt);
        else if(!ms)transition(depth.Get(),read,writeDepth);
    }
    unsigned supportedSamples(DXGI_FORMAT color)const{
        D3D12_FEATURE_DATA_FORMAT_SUPPORT support{color};
        if(FAILED(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&support,sizeof(support)))||
           !(support.Support1&D3D12_FORMAT_SUPPORT1_MULTISAMPLE_RESOLVE)||
           !(support.Support1&D3D12_FORMAT_SUPPORT1_MULTISAMPLE_RENDERTARGET))return 1;
        unsigned mask=1;
        for(const unsigned n:{2u,4u,8u}){
            bool ok=true;
            for(const auto format:{color,DXGI_FORMAT_D32_FLOAT}){
                D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS quality{format,n,D3D12_MULTISAMPLE_QUALITY_LEVELS_FLAG_NONE,0};
                ok&=SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS,&quality,sizeof(quality)))&&
                    quality.NumQualityLevels>0;
            }
            if(ok)mask|=n;
        }
        return mask&~msaaDisabled;
    }
    dxpost::Targets planLivePost(const renderpacket::PostPass& pass)const{
        dxpost::Caps caps;
        caps.hdrTarget=hdrSupported;caps.maxTargetBytes=sceneBudgetBytes;
        caps.sampleCounts=supportedSamples(hdrSupported&&pass.settings.hdr?DXGI_FORMAT_R16G16B16A16_FLOAT:kPixelFormat);
        auto p=pass;
        if(liveReplay&&p.settings.upscaler){
            const double ratio=dxtemporal::renderRatio(p.settings.upscaler);
            p.sceneWidth=std::max(1,int(std::round(p.drawableWidth*ratio)));
            p.sceneHeight=std::max(1,int(std::round(p.drawableHeight*ratio)));
            if(const auto optimum=streamline.dimensions(unsigned(p.settings.upscaler),
                unsigned(p.drawableWidth),unsigned(p.drawableHeight),p.settings.hdr)){
                p.sceneWidth=int((*optimum)[0]);p.sceneHeight=int((*optimum)[1]);
            }
            p.settings.aa=1; // temporal path uses one jittered sample; original setting stays saved
        }
        return dxpost::planTargets(p,caps);
    }
    void updateLivePacket(std::ostream& log){
        flush(); // includes scene constants, allocator buffers, and HUD reads
        const auto w=replay->width,h=replay->height;
        const auto prior=state.size;
        const auto oldPost=postTargets;
        if(replay->post)postTargets=planLivePost(*replay->post);
        // resize() creates all targets at the new dimensions when required.
        // A post scene-scale change may need new offscreen resources even
        // when the actual swapchain drawable hasn't changed.
        resize(w,h);
        if(postTargets && prior.width==w && prior.height==h){
            if(oldPost->width!=postTargets->width || oldPost->height!=postTargets->height ||
               oldPost->samples!=postTargets->samples || wantsSSR()!=ssrActive || wantsTemporal()!=temporalActive){
                resetScene();createScene(w,h);createScenePipelines();
                if(oldPost->samples!=postTargets->samples)
                    log<<"DX12 scene changed to "<<postTargets->samples<<"x MSAA, "
                       <<(postConstants.depth[0]?"real scene depth":"SSAO/DoF disabled: no resolved depth")<<".\n";
            }else refreshPostConstants();
        }
        copyLiveGeometry();
        initializeReplayHud(log);
    }
    void createScenePipelines(){
        if(samples()==psoSamples&&ssrActive==psoSSR&&temporalActive==psoTemporal)return;
        pipeline.Reset();skyPipeline.Reset();
        for(auto& variant:replayPipelines)variant.Reset();
        auto p=scenePipelineDesc;
        p.SampleDesc.Count=UINT(samples());
        p.RasterizerState.MultisampleEnable=samples()>1;
        if(ssrActive||temporalActive){
            p.PS={scenePsmrt->GetBufferPointer(),scenePsmrt->GetBufferSize()};
            p.NumRenderTargets=2;p.RTVFormats[1]=DXGI_FORMAT_R8G8B8A8_UNORM;
            p.BlendState.IndependentBlendEnable=TRUE;
            p.BlendState.RenderTarget[1].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        }
        if(temporalActive){
            static const D3D12_INPUT_ELEMENT_DESC temporalAttributes[]{
                {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"TEXCOORD",1,DXGI_FORMAT_R32_FLOAT,0,32,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,36,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"TEXCOORD",4,DXGI_FORMAT_R32G32B32A32_FLOAT,1,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                {"TEXCOORD",6,DXGI_FORMAT_R32G32_FLOAT,1,16,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}
            };
            static_assert(sizeof(Vertex)==48&&sizeof(dxtemporal::MotionVertex)==24);
            p.InputLayout={temporalAttributes,7};
            p.VS={sceneVStemporal->GetBufferPointer(),sceneVStemporal->GetBufferSize()};
            p.PS={scenePStemporal->GetBufferPointer(),scenePStemporal->GetBufferSize()};
            p.NumRenderTargets=4;p.RTVFormats[2]=p.RTVFormats[3]=DXGI_FORMAT_R16G16_FLOAT;
            p.BlendState.RenderTarget[2].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
            p.BlendState.RenderTarget[3].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        }
        if(replay&&(replay->sky||liveReplay)){
            auto skyDesc=p;skyDesc.VS={sceneSkyVS->GetBufferPointer(),sceneSkyVS->GetBufferSize()};
            skyDesc.PS={sceneSkyPS->GetBufferPointer(),sceneSkyPS->GetBufferSize()};skyDesc.InputLayout={nullptr,0};
            skyDesc.BlendState.RenderTarget[1].RenderTargetWriteMask=0;
            skyDesc.BlendState.RenderTarget[2].RenderTargetWriteMask=0;
            skyDesc.BlendState.RenderTarget[3].RenderTargetWriteMask=0;
            skyDesc.DepthStencilState.DepthEnable=FALSE;skyDesc.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
            check(device->CreateGraphicsPipelineState(&skyDesc,IID_PPV_ARGS(&skyPipeline)),"DX12 sky pipeline");

        }
        if(replay){
            const auto cachePolicy=[&](unsigned flags){
                const auto policy=dxreplay::pipelineState(flags);
                const auto key=dxreplay::pipelineKey(policy);
                auto& variant=replayPipelines[key];
                if(variant)return;
                auto desc=p;
                desc.DepthStencilState.DepthEnable=policy.depthTest;
                desc.DepthStencilState.DepthWriteMask=policy.depthWrite?
                    D3D12_DEPTH_WRITE_MASK_ALL:D3D12_DEPTH_WRITE_MASK_ZERO;
                desc.DepthStencilState.DepthFunc=policy.lessEqual?
                    D3D12_COMPARISON_FUNC_LESS_EQUAL:D3D12_COMPARISON_FUNC_LESS;
                desc.RasterizerState.CullMode=policy.cullBack?
                    D3D12_CULL_MODE_BACK:D3D12_CULL_MODE_NONE;
                // Captured View keeps right/up clip coordinates: visual CCW
                // stays CCW after both APIs' upper-left readback conversion.
                desc.RasterizerState.FrontCounterClockwise=TRUE;
                auto& blend=desc.BlendState.RenderTarget[0];
                blend.BlendEnable=policy.straightAlpha;
                blend.SrcBlend=blend.SrcBlendAlpha=D3D12_BLEND_SRC_ALPHA;
                blend.DestBlend=blend.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;
                blend.BlendOp=blend.BlendOpAlpha=D3D12_BLEND_OP_ADD;
                blend.LogicOp=D3D12_LOGIC_OP_NOOP;
                // Transparent color never overwrites opaque depth/normal evidence.
                if((ssrActive||temporalActive)&&(!policy.depthWrite||policy.straightAlpha)){
                    desc.BlendState.RenderTarget[1].RenderTargetWriteMask=0;
                    desc.BlendState.RenderTarget[2].RenderTargetWriteMask=0;
                    // Visible transparent/emissive pixels must reject history
                    // even where their opaque background retains motion.
                }
                check(device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&variant)),
                    "D3D12 CreateGraphicsPipelineState(replay draw state)");
                if(!pipeline)pipeline=variant;
            };
            if(liveReplay){
                for(unsigned flags=0;flags<=dxreplay::PacketFlagMask;++flags)cachePolicy(flags);
            }else for(const auto& draw:replay->draws)cachePolicy(draw.flags);
            if(!pipeline)throw std::runtime_error("DX12 replay did not provide draw states");

        }else check(device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&pipeline)),"D3D12 CreateGraphicsPipelineState");
        psoSamples=samples();psoSSR=ssrActive;psoTemporal=temporalActive;
    }
    void initialize(HWND hwnd,unsigned w,unsigned h,bool warp,std::ostream& log)override{
        // Explicit CPU WARP replay on a constrained VM can legitimately
        // exceed a hardware watchdog. Keep a finite diagnostic-only wait.
        // Fresh full-resolution 4K + 1.42M-caster capture exceeded
        // the ordinary 120s software watchdog on a two-vCPU VM.
        // Allow a larger bounded diagnostic only for explicit archived
        // software replay at >4M actual requested scene pixels.
        const bool largeSoftwareReplay=warp&&replay&&replay->post&&
            std::uint64_t(replay->post->sceneWidth)*std::uint64_t(replay->post->sceneHeight)>4000000ull;
        fenceWaitMs=warp?(largeSoftwareReplay?300000u:120000u):10000u;
        if(warp)log<<"DX12 WARP proof fence wait bounded to "<<fenceWaitMs/1000u
            <<" seconds (hardware remains 10 seconds).\n";
        // Replay-only A/B witnesses. Never affect ordinary live gameplay.
        if(replay&&!liveReplay){
            const auto flag=[](const wchar_t* name){
                wchar_t value[2]{};return GetEnvironmentVariableW(name,value,2)==1&&value[0]==L'1';
            };
            proofSkipSSR=flag(L"SCALE_DX_PROOF_NO_REFLECTIONS");
            proofSkipBounce=flag(L"SCALE_DX_PROOF_NO_BOUNCE");
        }
        if(liveReplay&&replay&&replay->post&&replay->post->settings.upscaler)
            (void)streamline.initialize(warp); // before any DXGI / D3D device
        factory=makeFactory();auto adapter=findAdapter(factory.Get(),state.api,warp,log);
        check(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)),"D3D12CreateDevice");
        DXGI_ADAPTER_DESC1 memoryDesc{};
        if(SUCCEEDED(adapter->GetDesc1(&memoryDesc)))
            (void)streamline.bind(device.Get(),memoryDesc);
        ComPtr<IDXGIAdapter3> memoryAdapter;
        DXGI_QUERY_VIDEO_MEMORY_INFO memoryInfo{};
        if(!warp&&SUCCEEDED(adapter->GetDesc1(&memoryDesc))&&SUCCEEDED(adapter.As(&memoryAdapter))&&
           SUCCEEDED(memoryAdapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&memoryInfo)))
            sceneBudgetBytes=dxpost::targetBudget(false,memoryDesc.DedicatedVideoMemory,memoryInfo.Budget,memoryInfo.CurrentUsage);
        log<<"DX12 scene resource budget "<<sceneBudgetBytes/(1ull<<20)<<" MiB (actual adapter budget policy).\n";
        D3D12_FEATURE_DATA_FORMAT_SUPPORT support{DXGI_FORMAT_R16G16B16A16_FLOAT};
        hdrSupported=SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&support,sizeof(support)))&&
            (support.Support1&D3D12_FORMAT_SUPPORT1_RENDER_TARGET)&&(support.Support1&D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE);
        D3D12_FEATURE_DATA_FORMAT_SUPPORT msDepthSupport{DXGI_FORMAT_R32_FLOAT};
        depthResolveSupported=SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&msDepthSupport,sizeof(msDepthSupport)))&&
            (msDepthSupport.Support1&D3D12_FORMAT_SUPPORT1_MULTISAMPLE_LOAD)&&
            (msDepthSupport.Support1&D3D12_FORMAT_SUPPORT1_RENDER_TARGET);
        if(replay&&replay->post){
            postTargets=planLivePost(*replay->post);
            if(liveReplay&&replay->post->settings.hdr&&!postTargets->linearHdr)
                throw std::runtime_error("Live DX12 adapter cannot satisfy requested HDR");
            sceneFormat=postTargets->linearHdr?DXGI_FORMAT_R16G16B16A16_FLOAT:kPixelFormat;
        }
        D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
        check(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)),"D3D12 CreateCommandQueue");
        makeSwapchain(factory.Get(),queue.Get(),hwnd,w,h,swap);
        if(streamline.available()){
            auto* original=swap.Detach();void* proxy=original;
            const bool hooked=streamline.hook(&proxy);
            if(!proxy)throw std::runtime_error("Streamline swapchain upgrade returned no interface");
            swap.Attach(static_cast<IDXGISwapChain3*>(proxy));
            if(!hooked&&proxy!=original)throw std::runtime_error("Streamline swapchain upgrade failed after replacement");
        }
        D3D12_DESCRIPTOR_HEAP_DESC heap{};
        heap.NumDescriptors=kBufferCount+(postTargets?10u:0u);heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        check(device->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&rtvHeap)),"D3D12 CreateDescriptorHeap");
        D3D12_DESCRIPTOR_HEAP_DESC depthDesc{};
        depthDesc.NumDescriptors=1;depthDesc.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        check(device->CreateDescriptorHeap(&depthDesc,IID_PPV_ARGS(&dsvHeap)),"D3D12 depth heap");
        rtvStep=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        for(auto& a:allocator)check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&a)),"D3D12 CreateCommandAllocator");
        check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator[0].Get(),nullptr,IID_PPV_ARGS(&commands)),
              "D3D12 CreateCommandList");
        check(commands->Close(),"D3D12 close initial command list");
        auto shaderVS=compile("VSMain","vs_5_0",replay!=nullptr);
        ComPtr<ID3DBlob> shaderPS,skyVS,skyPS;
        if(replay){
            static_assert(natural::TrailLightRadius==6.4);
            const auto source=worldReplayShaderSource();
            shaderPS=compile("PSReplay","ps_5_0",true,source);
            scenePsmrt=compile("PSReplayMrt","ps_5_0",true,source);
            sceneVStemporal=compile("VSTemporal","vs_5_0",true,source);
            scenePStemporal=compile("PSReplayTemporal","ps_5_0",true,source);
            if(replay->sky||liveReplay){
                const auto skySource=source+dxfractal::SkyFieldHlsl+replaySkySource;
                skyVS=compile("skyVS","vs_5_0",true,skySource);
                skyPS=compile("skyPS","ps_5_0",true,skySource);
            }
            log<<"DX12 replay HLSL: VSMain vs_5_0 and PSReplay ps_5_0 compiled with warnings as errors.\n";
        }else shaderPS=compile("PSMain","ps_5_0");
        D3D12_ROOT_PARAMETER frameCbv{};
        frameCbv.ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
        frameCbv.Descriptor.ShaderRegister=0;
        frameCbv.Descriptor.RegisterSpace=0;
        frameCbv.ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_DESCRIPTOR_RANGE textureRange{};
        textureRange.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        textureRange.NumDescriptors=replay?6u:1u;textureRange.BaseShaderRegister=0;
        D3D12_ROOT_PARAMETER params[4]{frameCbv,{},{},{}};
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable.NumDescriptorRanges=1;
        params[1].DescriptorTable.pDescriptorRanges=&textureRange;
        params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_STATIC_SAMPLER_DESC staticSampler{};
        staticSampler.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        staticSampler.AddressU=staticSampler.AddressV=staticSampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        staticSampler.MaxLOD=D3D12_FLOAT32_MAX;
        staticSampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        staticSampler.MaxAnisotropy=1;
        staticSampler.ShaderRegister=0;
        staticSampler.ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        params[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[2].Constants={1,0,32};
        params[2].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC root{};
        params[3].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
        params[3].Descriptor.ShaderRegister=2;
        params[3].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        root.NumParameters=replay?4u:2u;root.pParameters=params;
        D3D12_STATIC_SAMPLER_DESC samplers[4]{staticSampler,staticSampler,staticSampler,staticSampler};
        samplers[1].ShaderRegister=2;
        samplers[1].AddressU=samplers[1].AddressV=samplers[1].AddressW=D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        samplers[2]=samplers[1];samplers[2].ShaderRegister=3;
        samplers[3].ShaderRegister=1;
        samplers[3].Filter=D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        samplers[3].ComparisonFunc=D3D12_COMPARISON_FUNC_LESS_EQUAL;
        root.NumStaticSamplers=replay?4u:1u;root.pStaticSamplers=samplers;
        root.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> signature,errors;
        const HRESULT sigHr=D3D12SerializeRootSignature(&root,D3D_ROOT_SIGNATURE_VERSION_1,&signature,&errors);
        if(FAILED(sigHr))throw std::runtime_error("D3D12 root signature serialization failed");
        check(device->CreateRootSignature(0,signature->GetBufferPointer(),signature->GetBufferSize(),IID_PPV_ARGS(&roots)),
              "D3D12 CreateRootSignature");
        static const D3D12_INPUT_ELEMENT_DESC attr[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,position)),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,normal)),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,uv)),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",1,DXGI_FORMAT_R32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,material)),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,static_cast<UINT>(offsetof(Vertex,color)),D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}
        };
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        p.pRootSignature=roots.Get();
        p.VS={shaderVS->GetBufferPointer(),shaderVS->GetBufferSize()};
        p.PS={shaderPS->GetBufferPointer(),shaderPS->GetBufferSize()};
        p.InputLayout={attr,5};p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.SampleMask=UINT_MAX;p.SampleDesc.Count=1;p.NumRenderTargets=1;p.RTVFormats[0]=sceneFormat;
        p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
        p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        p.RasterizerState.DepthClipEnable=TRUE;
        p.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        p.DepthStencilState.DepthEnable=TRUE;
        p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS;
        p.DepthStencilState.StencilEnable=FALSE;
        p.DSVFormat=DXGI_FORMAT_D32_FLOAT;
        sceneVS=shaderVS;scenePS=shaderPS;sceneSkyVS=skyVS;sceneSkyPS=skyPS;
        scenePipelineDesc=p;
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width=sizeof(dxframe::FrameConstants);desc.Height=1;
        desc.DepthOrArraySize=1;desc.MipLevels=1;
        desc.Format=DXGI_FORMAT_UNKNOWN;desc.SampleDesc.Count=1;
        desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_RANGE readRange{0,0};
        for(UINT i=0;i<kBufferCount;++i){
            D3D12_RESOURCE_DESC cbDesc=desc;
            cbDesc.Width=replay?sizeof(dxlight::Frame):sizeof(dxframe::FrameConstants);
            check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&cbDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&frameConstants[i])),
                "D3D12 CreateCommittedResource(frame constants)");
            check(frameConstants[i]->Map(0,&readRange,&mappedFrame[i]),"D3D12 Map(frame constants)");
        }
        check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"D3D12 CreateFence");
        fenceEvent=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!fenceEvent)throw std::runtime_error("D3D12 CreateEvent failed");
        uploadStaticMesh();
        if(replay){const auto mips=dxgeology::generate();geologyTexture=uploadR8(mips,true);worldTexture=uploadWorldMaterials();}
        D3D12_DESCRIPTOR_HEAP_DESC srvDesc{};
        srvDesc.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        srvDesc.NumDescriptors=replay?6u:1u;
        srvDesc.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        check(device->CreateDescriptorHeap(&srvDesc,IID_PPV_ARGS(&textureHeap)),
              "DX12 CreateDescriptorHeap(atlas SRV)");
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        view.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MipLevels=1;
        device->CreateShaderResourceView(materialTexture.Get(),&view,
                                         textureHeap->GetCPUDescriptorHandleForHeapStart());
        if(replay){
            const auto step=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            const auto first=textureHeap->GetCPUDescriptorHandleForHeapStart();
            D3D12_CPU_DESCRIPTOR_HANDLE nullSlot{first.ptr+step};
            D3D12_CPU_DESCRIPTOR_HANDLE geologySlot{first.ptr+2*SIZE_T(step)};
            device->CreateShaderResourceView(nullptr,&view,nullSlot);
            D3D12_SHADER_RESOURCE_VIEW_DESC noise{};noise.Format=DXGI_FORMAT_R8_UNORM;
            noise.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE3D;noise.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            noise.Texture3D.MipLevels=dxgeology::MipLevels;
            device->CreateShaderResourceView(geologyTexture.Get(),&noise,geologySlot);
            const D3D12_CPU_DESCRIPTOR_HANDLE materialSlot{first.ptr+3*SIZE_T(step)};
            D3D12_SHADER_RESOURCE_VIEW_DESC authored{};authored.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
            authored.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2DARRAY;authored.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            authored.Texture2DArray.MipLevels=worldmaterial::MipLevels;authored.Texture2DArray.ArraySize=worldmaterial::Layers;
            device->CreateShaderResourceView(worldTexture.Get(),&authored,materialSlot);
            log<<"DX12 authored GL material array: 38 layers, 9 mips, derivative-correct sampling.\n";
            log<<"DX12 authored geology: exact GL base 64x64x64 R8, 7 bounded CPU mip levels.\n";
        }
        initializeReplayHud(log);
        if(replay){writeShadowSrv(0,nullptr);writeShadowSrv(1,nullptr);initializeShadowPipeline();}
        createPostPipeline();
        createTargets();createScene(w,h);createScenePipelines();state.created({w,h});
        if(skyPipeline)log<<"DX12 replay authored sky HLSL compiled, native PSO created.\n";
        if(replay)log<<"DX12 replay PSO variants: "<<std::count_if(replayPipelines.begin(),replayPipelines.end(),
            [](const auto& v){return bool(v);})<<" (bounded depth, CCW cull, straight alpha).\n";
        if(postTargets)log<<"DX12 post targets: "<<postTargets->width<<"x"<<postTargets->height
            <<" -> "<<w<<"x"<<h<<", "<<postTargets->samples<<"x MSAA, AA="<<postTargets->effectiveAA
            <<", HDR="<<postTargets->linearHdr<<", "
            <<(postConstants.depth[0]?(samples()>1?"real nearest-sample R32 depth resolve":"real R32 depth"):
               "depth unavailable: no SSAO/DoF")<<", bounded bytes="<<postTargets->bytes+(ssrActive?dxpost::reflectionBytes(*postTargets):0ull)<<".\n";
        if(postTargets&&postTargets->limitedAA&&postTargets->samples==1&&!postTargets->effectiveAA)
            log<<"DX12: pure MSAA request constrained; four-tap 2x linear supersample resolve only.\n";
        if(liveReplay)log<<"DX12: bounded shared upload geometry, GPU-local textures, native shaders and swapchain.\n";
        else log<<"DX12: GPU-local indexed geometry/texture, fenced upload, native shaders and swapchain.\n";
    }
    void resize(unsigned w,unsigned h)override{
        if(!w||!h){state.resized({w,h});return;}
        if(!state.requiresResize({w,h})){
            if(state.minimized)state.resized({w,h});
            return;
        }
        flush();for(auto& target:targets)target.Reset();resetScene();
        check(swap->ResizeBuffers(kBufferCount,w,h,kPixelFormat,0),"D3D12 ResizeBuffers");
        if(postTargets){
            // Captured archive remains immutable; keep scene resolution ratio for new drawable.
            auto p=*replay->post;p.drawableWidth=int(w);p.drawableHeight=int(h);
            p.sceneWidth=std::max(1,int(double(p.sceneWidth)*w/replay->width));
            p.sceneHeight=std::max(1,int(double(p.sceneHeight)*h/replay->height));
            postTargets=planLivePost(p);
        }
        createTargets();createScene(w,h);createScenePipelines();state.resized({w,h});
    }
    void frame(float elapsedSeconds)override{
        if(!state.canRender())return;
        const UINT current=swap->GetCurrentBackBufferIndex();
        if(current>=kBufferCount)throw std::runtime_error("D3D12 invalid swapchain backbuffer index");
        await(inflight[current]);
        // The fence proves the GPU has stopped reading this backbuffer's CBV.
        const auto currentView=dxframe::previewView(elapsedSeconds);
        auto cb=replay?dxframe::fromCapturedView(replay->view,state.size.width,state.size.height,
                                                       float(replay->view.effectTime)):
            dxframe::fromView(currentView,state.size.width,state.size.height,elapsedSeconds);
        if(replay){
            std::copy(replay->localLights[0].begin(),replay->localLights[0].end(),cb.localRelic);
            for(int j=0;j<2;++j){
                std::copy(replay->localLights[1+j].begin(),replay->localLights[1+j].end(),cb.sapRelic[j]);
                std::copy(replay->localLights[3+j].begin(),replay->localLights[3+j].end(),cb.roofCracks[j]);
            }
            cb.replaySettings[0]=replay->crackStrength;
            cb.replaySettings[1]=float(postTargets?postTargets->height:state.size.height);
            cb.replaySettings[2]=replay->field?replay->field->tints[0][3]:0.f;
            cb.replaySettings[3]=replay->view.twilight;
            cb.fieldAlignment[0]=replay->sky&&replay->sky->dayCycle?replay->view.daylight:1.f;
            cb.waterSunTint[0]=replay->view.sunTint.r;cb.waterSunTint[1]=replay->view.sunTint.g;cb.waterSunTint[2]=replay->view.sunTint.b;
        }
        if(replay){
            const unsigned sw=postTargets?unsigned(postTargets->width):state.size.width;
            const unsigned sh=postTargets?unsigned(postTargets->height):state.size.height;
            dxlight::Frame extended{{cb,replay->field.value_or(dxframe::ReplayField{}),
                replay->water.value_or(waterframe::Field{})},dxlight::build(*replay,sw,sh)};
            if(proofSkipBounce)extended.grid={};
            currentJitter={};
            if(temporalActive){
                const auto jitter=dlss::jitter(temporalFrameIndex);
                currentJitter={float(jitter[0]),float(jitter[1])};
                extended.grid.temporal={currentJitter[0],currentJitter[1],float(sw),float(sh)};
            }
            nativeBounceSources=0;nativeBounceTiles=0;
            for(const auto& source:extended.grid.sources)if(source[3]>0.f)++nativeBounceSources;
            for(const auto& group:extended.grid.masks)for(auto mask:group)if(mask)++nativeBounceTiles;
            std::memcpy(mappedFrame[current],&extended,sizeof(extended));
        }else std::memcpy(mappedFrame[current],&cb,sizeof(cb));
        if(replay)prepareNativeShadows(current);
        check(allocator[current]->Reset(),"D3D12 allocator Reset");
        check(commands->Reset(allocator[current].Get(),pipeline.Get()),"D3D12 command list Reset");
        if(replay){drawNativeShadows(current);commands->SetPipelineState(pipeline.Get());}
        const auto resource=targets[current].Get();
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource=resource;
        barrier.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_RENDER_TARGET;
        commands->ResourceBarrier(1,&barrier);
        const auto begin=rtvHeap->GetCPUDescriptorHandleForHeapStart();
        const D3D12_CPU_DESCRIPTOR_HANDLE slot{begin.ptr+SIZE_T(current)*rtvStep};
        const auto depthHandle=dsvHeap->GetCPUDescriptorHandleForHeapStart();
        const D3D12_CPU_DESCRIPTOR_HANDLE sceneSlot=postTargets?D3D12_CPU_DESCRIPTOR_HANDLE{begin.ptr+SIZE_T(kBufferCount)*rtvStep}:slot;
        const unsigned sceneW=postTargets?unsigned(postTargets->width):state.size.width;
        const unsigned sceneH=postTargets?unsigned(postTargets->height):state.size.height;
        const D3D12_CPU_DESCRIPTOR_HANDLE sceneSlots[]{sceneSlot,
            (ssrActive||temporalActive)?sceneRtv(2):sceneSlot,
            temporalActive?sceneRtv(4):sceneSlot,temporalActive?sceneRtv(5):sceneSlot};
        commands->OMSetRenderTargets(temporalActive?4u:ssrActive?2u:1u,sceneSlots,FALSE,&depthHandle);
        if(ssrActive||temporalActive){
            const float normalClear[]{.5f,.5f,.5f,0.f};
            commands->ClearRenderTargetView(sceneSlots[1],normalClear,0,nullptr);
        }
        if(temporalActive){
            const float motionClear[]{0.f,0.f,0.f,0.f},reactiveClear[]{1.f,1.f,0.f,0.f};
            commands->ClearRenderTargetView(sceneSlots[2],motionClear,0,nullptr);
            commands->ClearRenderTargetView(sceneSlots[3],reactiveClear,0,nullptr);
        }
        commands->ClearDepthStencilView(depthHandle,D3D12_CLEAR_FLAG_DEPTH,1.f,0,0,nullptr);
        const FLOAT clear[]{cb.skyColor[0],cb.skyColor[1],cb.skyColor[2],1.f};
        commands->ClearRenderTargetView(sceneSlot,clear,0,nullptr);
        D3D12_VIEWPORT viewport{0,0,FLOAT(sceneW),FLOAT(sceneH),0,1};
        D3D12_RECT scissor{0,0,LONG(sceneW),LONG(sceneH)};
        commands->RSSetViewports(1,&viewport);commands->RSSetScissorRects(1,&scissor);
        commands->SetGraphicsRootSignature(roots.Get());
        commands->SetGraphicsRootConstantBufferView(0,frameConstants[current]->GetGPUVirtualAddress());
        if(replay)commands->SetGraphicsRootConstantBufferView(3,shadowBindings[current]->GetGPUVirtualAddress());
        ID3D12DescriptorHeap* heaps[]={textureHeap.Get()};
        commands->SetDescriptorHeaps(1,heaps);
        commands->SetGraphicsRootDescriptorTable(1,textureHeap->GetGPUDescriptorHandleForHeapStart());
        commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if(replay&&replay->sky){
            const auto& v=replay->view;const auto& sky=*replay->sky;
            const float daylight=sky.dayCycle?v.daylight:(v.skyMode==2?0.f:1.f);
            const float skyConstants[32]{
                float(v.forward.x),float(v.forward.y),float(v.forward.z),v.fov,
                float(v.right.x),float(v.right.y),float(v.right.z),float(sceneW)/sceneH,
                float(v.up.x),float(v.up.y),float(v.up.z),float(replay->detail),
                sky.phase[0],sky.phase[1],sky.phase[2],sky.phase[3],
                daylight,v.twilight,sky.overcast,sky.dayCycle?1.f:0.f,
                0.f,0.f,postTargets&&postTargets->linearHdr?1.f:0.f,0.f};
            commands->SetPipelineState(skyPipeline.Get());
            commands->SetGraphicsRoot32BitConstants(2,32,skyConstants,0);
            commands->DrawInstanced(3,1,0,0);
            commands->SetPipelineState(pipeline.Get());
        }
        if(temporalActive){
            const D3D12_VERTEX_BUFFER_VIEW views[]{vbView,motionView};
            commands->IASetVertexBuffers(0,2,views);
        }else commands->IASetVertexBuffers(0,1,&vbView);
        commands->IASetIndexBuffer(&ibView);
        if(replay){
            ID3D12PipelineState* active=pipeline.Get();
            for(std::size_t j=0;j<replay->scene.packets.size();++j){
                const auto& packet=replay->scene.packets[j];
                const auto& draw=replay->draws[j];
                auto* requested=replayPipelines[dxreplay::pipelineKey(draw.flags)].Get();
                if(requested!=active){
                    commands->SetPipelineState(requested);
                    active=requested;
                }
                const auto origin=replay->originalCamera;
                const auto& view=replay->view;
                const auto whole=[](double x){const double i=std::floor(x);return float(i-std::floor(i/640000.)*640000.);};
                const float drawConstants[32]{
                    float(draw.cutLo.x),float(draw.cutLo.y),float(draw.cutLo.z),draw.ownerInset,
                    float(draw.cutHi.x),float(draw.cutHi.y),float(draw.cutHi.z),float(draw.cutMode),
                    float(origin.x),float(origin.y),float(origin.z),float(replay->detail),
                    draw.fog>0.f?draw.fog:float(replay->view.fog),
                    (draw.flags&dxreplay::TwoSided)?1.f:0.f,draw.emissive,(draw.flags&dxreplay::Terrain)?1.f:0.f,
                    float(view.forward.x),float(view.forward.y),float(view.forward.z),dxframe::logarithmicDepth(view)?1.f:0.f,
                    float(view.near),float(1./std::log2(view.far/view.near)),postTargets&&postTargets->linearHdr?1.f:0.f,draw.lodBias,
                    whole(origin.x),whole(origin.y),whole(origin.z),float(1./std::clamp(view.detailBody,1.e-12,1.)),
                    float(replay->worldPhase.x),float(replay->worldPhase.y),float(replay->worldPhase.z),draw.cellGrid};
                commands->SetGraphicsRoot32BitConstants(2,32,drawConstants,0);
                commands->DrawIndexedInstanced(packet.indexCount,1,packet.firstIndex,0,0);
            }
        }else{
            const auto packets=dxscene::collect(dxscene::previewScene(),currentView,
                                               state.size.width,state.size.height);
            for(const auto& packet:packets.visiblePackets)
                commands->DrawIndexedInstanced(packet.indexCount,1,packet.firstIndex,0,0);
        }
        drawReplayPost(slot,state.size.width,state.size.height);
        // Output-resolution overlays are submitted after scene/post and
        // before the swapchain transitions for optional readback/present.
        drawReplayHud(current,slot);
        barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_RENDER_TARGET;
        if(captureNext){
            makeCaptureBuffer(resource);
            barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_COPY_SOURCE;
            commands->ResourceBarrier(1,&barrier);
            D3D12_TEXTURE_COPY_LOCATION source{},destination{};
            source.pResource=resource;source.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            destination.pResource=colorReadback.Get();destination.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            destination.PlacedFootprint=captureLayout;
            commands->CopyTextureRegion(&destination,0,0,0,&source,nullptr);
            barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_SOURCE;
        }
        barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_PRESENT;
        commands->ResourceBarrier(1,&barrier);
        check(commands->Close(),"D3D12 command list Close");
        ID3D12CommandList* lists[]={commands.Get()};queue->ExecuteCommandLists(1,lists);
        const HRESULT hr=swap->Present(1,0);
        if(FAILED(hr)){
            const HRESULT reason=device->GetDeviceRemovedReason();
            state.fault(hr==DXGI_ERROR_DEVICE_REMOVED?dxlifecycle::Failure::DeviceRemoved:
                        hr==DXGI_ERROR_DEVICE_RESET?dxlifecycle::Failure::DeviceReset:dxlifecycle::Failure::PresentFailure);
            check(FAILED(reason)?reason:hr,"D3D12 Present / device removed");
        }
        const auto value=nextFence++;
        check(queue->Signal(fence.Get(),value),"D3D12 fence Signal");
        inflight[current]=value;
        if(replay)for(unsigned i=0;i<2;++i)
            if(plannedShadowPasses[i])shadowAtlases[i].resident=plannedShadowPasses[i]->key;
        if(hr==S_OK){
            ++presented;
            if(temporalActive){historyValid=true;++temporalFrameIndex;}
        }else if(hr==DXGI_STATUS_OCCLUDED){++occluded;historyValid=false;}
        else throw std::runtime_error("DX12 Present returned an unexpected success status");
    }
};
LRESULT CALLBACK previewWindowProc(HWND hwnd,UINT message,WPARAM wp,LPARAM lp){
    if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
    if(message==WM_CLOSE){DestroyWindow(hwnd);return 0;}
    return DefWindowProcW(hwnd,message,wp,lp);
}
} // namespace
namespace dxnative {
struct LiveSurface::Impl {
    HWND window=nullptr;
    DWORD owner=0;
    bool warp=false;
    bool faulted=false;
    std::optional<dxlifecycle::Extent> expected;
    // Keep the archive at a stable address. Destroy the GPU surface before
    // destroying its referenced packet data.
    std::optional<dxreplay::Archive> archive;
    dxtemporal::Snapshot previous;
    std::unique_ptr<Dx12> surface;
};
LiveSurface::LiveSurface(void* nativeWindow,bool warp):impl(std::make_unique<Impl>()){
    impl->window=static_cast<HWND>(nativeWindow);
    impl->owner=GetWindowThreadProcessId(impl->window,nullptr);
    impl->warp=warp;
}
LiveSurface::~LiveSurface()=default;
bool LiveSurface::available()const noexcept{
    return impl && impl->window && !impl->faulted && impl->owner==GetCurrentThreadId() &&
           IsWindow(impl->window) && GetWindowThreadProcessId(impl->window,nullptr)==impl->owner;
}
bool LiveSurface::resize(unsigned w,unsigned h){
    if(!available()||w>4096||h>4096 || ((!w)!=(!h)))return false;
    impl->expected=dxlifecycle::Extent{w,h};
    return true;
}
LiveResult LiveSurface::submit(const renderpacket::Frame& frame,std::ostream& log,const std::filesystem::path& capture){
    if(impl->faulted)return {LiveStatus::Faulted,"DX12 live surface faulted; explicit fallback is required"};
    if(!available())return {LiveStatus::Unavailable,"DX12 live requires a valid HWND on its owning thread"};
    if(IsIconic(impl->window)||(impl->expected&&!impl->expected->width))
        return {LiveStatus::Suspended,"DX12 live drawable is minimized or suspended"};
    RECT client{};
    if(!GetClientRect(impl->window,&client))return {LiveStatus::Unavailable,"DX12 live cannot query HWND drawable"};
    const auto w=LONG(client.right-client.left),h=LONG(client.bottom-client.top);
    if(!w||!h)return {LiveStatus::Suspended,"DX12 live drawable is empty"};
    if(w<0||h<0||w>4096||h>4096||frame.drawableWidth!=w||frame.drawableHeight!=h||
       (impl->expected&&(impl->expected->width!=unsigned(w)||impl->expected->height!=unsigned(h))))
        return {LiveStatus::Rejected,"DX12 live packet does not match the current requested drawable"};
    dxreplay::Archive next;
    try{
        // Check the combined live allocation before fromFrame copies any
        // geometry. Already-retained source revisions remain caller-owned.
        std::uint64_t bytes=0;
        for(const auto& command:frame.commands){
            if(const auto* d=std::get_if<renderpacket::MeshDraw>(&command);
               d&&d->target==renderpacket::Target::Scene&&d->geometry&&d->elementCount>0){
                const auto vertices=d->geometry->vertices.size();
                const auto indices=unsigned(d->elementCount);
                if(vertices>Dx12::LiveGeometryLimit/sizeof(dxbridge::Vertex)||
                   indices>Dx12::LiveGeometryLimit/sizeof(std::uint32_t))
                    throw std::runtime_error("DX12 live geometry exceeds 256 MiB per packet");
                bytes+=std::uint64_t(vertices)*sizeof(dxbridge::Vertex)+
                    std::uint64_t(indices)*sizeof(std::uint32_t);
                if(bytes>Dx12::LiveGeometryLimit)throw std::runtime_error("DX12 live geometry exceeds 256 MiB per packet");
            }
        }
        next=dxreplay::fromFrame(frame);
        const bool missingHud=next.omittedHud&&std::any_of(frame.commands.begin(),frame.commands.end(),
            [](const auto& command){
                const auto* pass=std::get_if<renderpacket::HudPass>(&command);
                return pass&&!pass->triangles.empty()&&!pass->atlases;
            });
        if(next.omittedSky||next.omittedPost||missingHud)
            throw std::runtime_error("DX12 live packet requests an unsupported sky, post, or HUD pass");
        if(frame.samples>1&&!next.post)
            throw std::runtime_error("DX12 live multisampled packet is missing its post descriptor");
        if(next.post)dxreplay::validatePost(*next.post,next.width,next.height);
        else if(frame.offscreen&&(frame.sceneWidth!=w||frame.sceneHeight!=h))
            throw std::runtime_error("DX12 live scaled scene has no output resolve/post pass");
        if(!dxframe::finite(next.originalCamera)||
           !std::isfinite(float(next.originalCamera.x))||!std::isfinite(float(next.originalCamera.y))||
           !std::isfinite(float(next.originalCamera.z))||!std::isfinite(float(next.view.effectTime)))
            throw std::runtime_error("DX12 live camera/clock is not GPU-representable");
        (void)dxframe::fromCapturedView(next.view,next.width,next.height,float(next.view.effectTime));
    }catch(const std::exception& error){
        return {LiveStatus::Rejected,error.what()};
    }
    if(impl->surface){
        const auto current=impl->surface->postTargets;
        if(bool(current)!=bool(next.post))
            return {LiveStatus::RecreateRequired,"DX12 live post topology changed; construct a new surface or fall back"};
        if(next.post){
            try{
                const auto plan=impl->surface->planLivePost(*next.post);
                if(plan.linearHdr!=current->linearHdr)
                    return {LiveStatus::RecreateRequired,"DX12 live HDR scene format changed; construct a new surface or fall back"};
                if(next.post->settings.hdr&&!plan.linearHdr)
                    return {LiveStatus::Rejected,"DX12 live adapter cannot satisfy requested HDR"};
            }catch(const std::exception& error){
                return {LiveStatus::Rejected,error.what()};
            }
        }
    }
    try{
        impl->archive=std::move(next);
        if(!impl->surface){
            impl->surface=std::make_unique<Dx12>(&*impl->archive,true);
            impl->surface->initialize(impl->window,unsigned(w),unsigned(h),impl->warp,log);
            log<<"DX12 live: bounded synchronous in-memory packet submission; no GL or file replay.\n";
        }else impl->surface->updateLivePacket(log);
        auto& native=*impl->surface;
        if(native.temporalActive){
            const auto batch=dxtemporal::build(frame,impl->previous);
            native.uploadTemporalMotion(batch);
        }else impl->previous={};
        const auto before=native.presented,hidden=native.occluded;
        native.captureNext=!capture.empty();
        native.frame(float(impl->archive->view.effectTime));
        if(!capture.empty()){
            native.writeCapture(capture);
            log<<"DX12 live: fenced native backbuffer RGB readback written.\n";
        }
        native.captureNext=false;
        LiveResult result;
        if(native.presented!=before){
            result.status=LiveStatus::Presented;
            if(native.temporalActive)impl->previous=dxtemporal::snapshot(frame);
        }else if(native.occluded!=hidden){result.status=LiveStatus::Occluded;impl->previous={};}
        else return {LiveStatus::Suspended,"DX12 live did not submit a drawable frame"};
        result.sky=impl->archive->sky.has_value();
        result.post=native.postTargets.has_value();
        result.hud=native.hudVertexCount!=0;
        result.omittedShadows=native.nativeShadowOmitted;
        result.cachedCanopyOmitted=native.nativeCachedShadowMissing;
        result.sceneWidth=native.state.size.width;result.sceneHeight=native.state.size.height;
        if(native.nativeBounceSources&& !capture.empty())
            log<<"DX12 live: colored bounce "<<native.nativeBounceSources<<" admitted sources in "
               <<native.nativeBounceTiles<<" of 144 screen tiles.\n";
        if(native.nativeShadowTriangles)
            log<<"DX12 live: native D32 depth submitted "<<native.nativeShadowTriangles<<" captured caster triangles.\n";
        result.temporalActive=native.temporalActive;
        result.dlssActive=native.dlssEvaluated&&result.status==LiveStatus::Presented;
        result.temporalMatched=native.nativeTemporalMatched;
        result.temporalRejected=native.nativeTemporalRejected;
        result.upscalerState=result.dlssActive?3u:native.temporalActive?2u:frame.settings.upscaler?1u:0u;
        if(native.temporalActive && !capture.empty())
            log<<"DX12 temporal: "<<(native.dlssEvaluated?"DLSS evaluated":"TSU active")<<", actual Halton jitter and motion buffer, "
               <<native.nativeTemporalMatched<<" matched and "<<native.nativeTemporalRejected
               <<" reactive/unmatched draws; "<<(native.dlssEvaluated?"DLSS active.":"DLSS not active.")<<"\n";
        if(native.postTargets){
            result.sceneWidth=unsigned(native.postTargets->width);result.sceneHeight=unsigned(native.postTargets->height);
            result.samples=unsigned(native.postTargets->samples);result.effectiveAA=native.temporalActive?0:native.postTargets->effectiveAA;
            result.linearHdr=native.postTargets->linearHdr;
        }
        if(result.omittedShadows||result.cachedCanopyOmitted)
            result.detail="DX12 live submitted a scene subset; captured shadow/canopy inputs are omitted";
        return result;
    }catch(const std::exception& error){
        impl->faulted=true;
        return {LiveStatus::Faulted,error.what()};
    }
}
int checkShaders(std::ostream& log){
    unsigned passed=0,failed=0;
    const auto test=[&](const char* entry,const char* profile,std::string_view source){
        try{const auto shader=compile(entry,profile,true,source);
            log<<"PASS strict SM5 "<<entry<<" "<<profile<<" "<<shader->GetBufferSize()<<" bytes\n";++passed;}
        catch(const std::exception& e){log<<"FAIL strict SM5 "<<entry<<": "<<e.what()<<"\n";++failed;}
    };
    const auto world=worldReplayShaderSource();
    const auto sky=world+dxfractal::SkyFieldHlsl+replaySkySource;
    const auto postDepth=std::string(dxpost::ShaderHlsl)+dxpost::DepthResolveHlsl;
    test("VSMain","vs_5_0",shaderSource);test("PSMain","ps_5_0",shaderSource);
    test("PSReplay","ps_5_0",world);test("PSReplayMrt","ps_5_0",world);test("VSTemporal","vs_5_0",world);test("PSReplayTemporal","ps_5_0",world);test("skyVS","vs_5_0",sky);test("skyPS","ps_5_0",sky);
    test("shadowDepthVS","vs_5_0",dxshadow::DepthHlsl);
    test("hudVS","vs_5_0",dxhud::Hlsl);test("hudPS","ps_5_0",dxhud::Hlsl);
    test("postVS","vs_5_0",dxpost::ShaderHlsl);test("postPS","ps_5_0",dxpost::ShaderHlsl);
    test("temporalPS","ps_5_0",std::string(dxpost::ShaderHlsl)+dxpost::TemporalHlsl);
    test("resolveDepthPS","ps_5_0",postDepth);test("resolveDepthSurfacePS","ps_5_0",postDepth);
    log<<"Native shader compilation: "<<passed<<" passed, "<<failed<<" failed. No GPU or save used.\n";
    return failed?1:0;
}
int runPreview(const Options& o,std::ostream& log){
    try{
        if(!o.frames || o.frames>10000)throw std::runtime_error("DX preview invalid frame count");
        if(o.api!=dxlifecycle::Api::D3D12 && (!o.replay.empty() || !o.capture.empty()))
            throw std::runtime_error("DX replay/capture requires Direct3D 12");
        const auto replay=o.replay.empty()?std::optional<dxreplay::Archive>{}:
            std::optional<dxreplay::Archive>{dxreplay::read(o.replay)};
        const auto w=replay?replay->width:o.width,h=replay?replay->height:o.height;
        if(w==0 || h==0 || w>4096 || h>4096)throw std::runtime_error("DX preview invalid drawable bounds");
        if(replay){
            if(replay->scene.packets.empty() || replay->scene.mesh.indices.empty())
                throw std::runtime_error("DX replay contains no draw geometry");
            log<<"DX12 exact captured replay: "<<w<<"x"<<h<<", "<<replay->scene.packets.size()
               <<" packets, "<<replay->scene.mesh.indices.size()/3<<" triangles.\n";
            log<<"DX12 replay omissions: sky "<<replay->omittedSky<<", post "<<replay->omittedPost
               <<", HUD "<<replay->omittedHud<<", shadow commands "<<replay->omittedShadow
               <<", cached canopy "<<(replay->cachedCanopy?"yes":"no")<<"; capture is not game parity.\n";
            const auto cut=std::count_if(replay->draws.begin(),replay->draws.end(),
                [](const auto& draw){return draw.cutMode!=0;});
            const auto alpha=std::count_if(replay->draws.begin(),replay->draws.end(),
                [](const auto& draw){return (draw.flags&dxreplay::Alpha)!=0;});
            log<<"DX12 replay preserves owner clipping for "<<cut<<" packets. "<<alpha
               <<" alpha packets use straight-alpha replay; unported GL material/pass variants remain omitted.\n";
        }
        const wchar_t cls[]=L"ScaleDirectXNativePreview";
        const HINSTANCE instance=GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=previewWindowProc;
        wc.hInstance=instance;wc.lpszClassName=cls;wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
        if(!RegisterClassExW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("RegisterClassExW failed");
        RECT rect{0,0,LONG(w),LONG(h)};
        const DWORD windowStyle=o.hidden?WS_POPUP:WS_OVERLAPPEDWINDOW;
        if(!AdjustWindowRect(&rect,windowStyle,FALSE))throw std::runtime_error("AdjustWindowRect failed");
        HWND raw=CreateWindowExW(0,cls,o.api==dxlifecycle::Api::D3D11?L"!Scale DirectX 11 native preview":L"!Scale DirectX 12 native preview",
            windowStyle,CW_USEDEFAULT,CW_USEDEFAULT,
            rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,instance,nullptr);
        if(!raw)throw std::runtime_error("CreateWindowExW failed");
        struct CloseWindow {void operator()(HWND__* h)const{if(h && IsWindow(h))DestroyWindow(h);}};
        std::unique_ptr<HWND__,CloseWindow> hwnd(raw);
        std::unique_ptr<Surface> surface;
        if(o.api==dxlifecycle::Api::D3D11)surface=std::make_unique<Dx11>();
        else surface=std::make_unique<Dx12>(replay?&*replay:nullptr);
        auto* dx12=o.api==dxlifecycle::Api::D3D12?static_cast<Dx12*>(surface.get()):nullptr;
        surface->initialize(raw,w,h,o.warp,log);
        if(!o.hidden)ShowWindow(raw,SW_SHOW);
        unsigned frames=0;
        const auto started=std::chrono::steady_clock::now();
        MSG message{};
        while(frames<o.frames){
            while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){
                if(message.message==WM_QUIT)break;
                TranslateMessage(&message);DispatchMessageW(&message);
            }
            if(message.message==WM_QUIT)break;
            if(IsIconic(raw)){
                surface->resize(0,0);
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                continue;
            }
            RECT client{};if(!GetClientRect(raw,&client))throw std::runtime_error("GetClientRect failed");
            const auto w=std::max(0L,client.right-client.left),h=std::max(0L,client.bottom-client.top);
            if(replay && (unsigned(w)!=replay->width || unsigned(h)!=replay->height))
                throw std::runtime_error("DX12 replay requires its exact captured drawable size");
            surface->resize(unsigned(w),unsigned(h));
            if(!surface->state.canRender()){
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                continue;
            }
            const auto elapsed=std::chrono::duration<float>(
                std::chrono::steady_clock::now()-started).count();
            if(dx12)dx12->captureNext=!o.capture.empty()&&frames+1==o.frames;
            surface->frame(elapsed);++frames;
        }
        if(!o.capture.empty()){
            if(!dx12 || frames!=o.frames)throw std::runtime_error("DX12 capture interrupted before final draw");
            dx12->writeCapture(o.capture);
            log<<"DX12 readback: "<<surface->state.size.width<<"x"<<surface->state.size.height
               <<" RGB PPM copied from final fenced backbuffer.\n";
        }
        if(dx12&&replay)log<<"DX12 replay: screen-space reflections "<<(dx12->ssrActive?"active (actual scene depth, color and normal mask)":"inactive (quality, scene or budget)")<<".\n";
        if(dx12&&dx12->nativeBounceSources)
            log<<"DX12 replay: colored bounce "<<dx12->nativeBounceSources<<" admitted sources in "
               <<dx12->nativeBounceTiles<<" of 144 screen tiles.\n";
        if(dx12&&replay&&replay->shadow){
            log<<"DX12 replay: native D32 depth submitted "<<dx12->nativeShadowTriangles
               <<" captured caster triangles; unresolved cached canopy "<<dx12->nativeCachedShadowMissing
               <<", omitted shadow submissions "<<dx12->nativeShadowOmitted<<".\n";
        }
        if(dx12)log<<surface->name()<<" submitted "<<frames<<" frames; DXGI Present S_OK "
                   <<dx12->presented<<", occluded "<<dx12->occluded<<".\n";
        else log<<surface->name()<<" native GPU preview completed "<<frames<<" submitted frames.\n";
        return frames?0:2;
    }catch(const std::exception& error){
        log<<"DirectX preview failed safely: "<<error.what()<<"\n";
        return 1;
    }
}
}
#endif

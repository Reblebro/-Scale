#pragma once

#include "render-command-packet.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace dxpost {

enum class DepthEncoding : std::uint32_t { None, DeviceZeroToOne, LogarithmicZeroToOne };
struct Caps {
    // Bits are the supported sample counts (1|2|4|8), queried for *both*
    // the selected color format and D32 before a native allocation.
    unsigned sampleCounts=1;
    int maxSceneExtent=4096;
    std::uint64_t maxScenePixels=4096ull*2160;
    std::uint64_t maxTargetBytes=240ull<<20;
    bool hdrTarget=true;
};
// Preserve the conservative diagnostic/unknown-adapter allocation. A GPU
// with an independently queried local budget can afford a larger scene
// without sacrificing 4K sample count. Leave 75% of free local budget
// and at least 7/8 of dedicated memory outside this scene-specific cap.
inline constexpr std::uint64_t targetBudget(bool software,std::uint64_t dedicated,
        std::uint64_t localBudget,std::uint64_t localUsage){
    constexpr std::uint64_t MiB=1ull<<20, conservative=240*MiB;
    if(software||localBudget==0)return conservative;
    const auto free=localBudget>localUsage?localBudget-localUsage:0ull;
    const auto current=std::min<std::uint64_t>(768*MiB,free/4);
    if(dedicated<2ull*1024*MiB)return std::max<std::uint64_t>(32*MiB,std::min(conservative,current));
    return std::max<std::uint64_t>(32*MiB,std::min(current,dedicated/8));
}
struct Targets {
    int outputWidth{},outputHeight{},width{},height{},samples=1,effectiveAA{};
    bool linearHdr{},limitedResolution{},limitedAA{},limitedHdr{};
    std::uint64_t bytes{}; // scene resources; does not include swapchain
};
inline constexpr std::uint64_t reflectionBytes(const Targets& t){
    return std::uint64_t(std::max(0,t.width))*std::max(0,t.height)*4ull*
        (t.samples>1?unsigned(t.samples)+1u:1u);
}
inline constexpr bool reflectionBudget(const Targets& t,std::uint64_t budget){
    return t.width>0&&t.height>0&&t.bytes<=budget&&reflectionBytes(t)<=budget-t.bytes;
}
inline constexpr int requestedSamples(int aa){return aa==2?2:aa==4?8:aa==3||aa==5?4:1;}

inline Targets planTargets(const renderpacket::PostPass& post,Caps caps={}){
    if(post.drawableWidth<1||post.drawableHeight<1||post.drawableWidth>8192||post.drawableHeight>8192||
       post.sceneWidth<1||post.sceneHeight<1||post.sceneWidth>16384||post.sceneHeight>16384||
       caps.maxSceneExtent<1||caps.maxScenePixels<1||caps.maxTargetBytes<8)
        throw std::invalid_argument("invalid DX post target limits");
    Targets out;
    out.outputWidth=post.drawableWidth;out.outputHeight=post.drawableHeight;
    const auto& g=post.settings;
    out.linearHdr=g.hdr!=0&&caps.hdrTarget;
    out.limitedHdr=g.hdr!=0&&!out.linearHdr;
    const std::uint64_t rate=out.linearHdr?12ull:8ull; // float16 RGBA or UNORM8 RGBA, plus 32-bit depth
    if(caps.maxTargetBytes<rate)throw std::invalid_argument("DX post target budget cannot hold one pixel");
    const auto pixels=std::min(caps.maxScenePixels,caps.maxTargetBytes/rate);
    const double requested=double(post.sceneWidth)*post.sceneHeight;
    const double scale=std::min({1.,double(caps.maxSceneExtent)/std::max(post.sceneWidth,post.sceneHeight),
                                 std::sqrt(double(pixels)/requested)});
    out.width=std::max(1,int(std::floor(post.sceneWidth*scale)));
    out.height=std::max(1,int(std::floor(post.sceneHeight*scale)));
    // One severely undersized dimension can round up, exceeding the pixel cap.
    if(std::uint64_t(out.width)*out.height>pixels){
        if(out.width>=out.height)out.width=std::max(1,int(pixels/out.height));
        else out.height=std::max(1,int(pixels/out.width));
    }
    out.limitedResolution=out.width!=post.sceneWidth||out.height!=post.sceneHeight;
    const auto one=std::uint64_t(out.width)*out.height*rate;
    const auto aa=std::clamp(g.aa,0,5),wanted=requestedSamples(aa);
    // Keep spatial resolution before sample count. In MSAA mode reserve
    // both MS color/depth and resolved color/depth (conservative even if
    // integration has not installed a real depth resolve).
    for(int n:wanted==8?std::array<int,3>{8,4,2}:wanted==4?std::array<int,3>{4,2,0}:
                                    wanted==2?std::array<int,3>{2,0,0}:std::array<int,3>{0,0,0})
        if(n&&(caps.sampleCounts&unsigned(n))&&one<=caps.maxTargetBytes/(unsigned(n)+1)){
            out.samples=n;break;
        }
    out.limitedAA=out.samples!=wanted;
    // Preserve the four-tap linear supersample resolve for a pure MSAA
    // request when the native sample budget admits only 1x. An additional
    // FXAA pass on the already 2x scene softened foliage and differed from
    // the GL Ultra resolve; explicit hybrid FXAA stays enabled.
    const bool fullSupersample=out.width>=2*out.outputWidth&&out.height>=2*out.outputHeight;
    out.effectiveAA=out.samples==1&&aa>=2?(fullSupersample&&aa!=5?0:1):aa;
    out.bytes=one*(out.samples==1?1u:unsigned(out.samples)+1u);
    return out;
}

// HLSL uses eight consecutive 16-byte registers. Upload a zero-padded
// 256-byte-aligned CBV (or a root CBV backed by the same-size allocation).
struct alignas(16) Constants {
    std::array<float,4> texels{};       // scene.xy, output.zw
    std::array<float,4> projection{};   // near, far, aspect, fov
    std::array<float,4> light{};        // exposure, bloom threshold/gain/spread
    std::array<float,4> grade{};        // saturation, contrast, gamma, warmth
    std::array<float,4> effects{};      // AO gain, AO radius, film-grain phase, SSR active
    std::array<std::uint32_t,4> mode{}; // effective AA, bloom, bloom quality, tone curve
    std::array<std::uint32_t,4> tone{}; // HDR, sharpen, grain, vignette
    std::array<std::uint32_t,4> depth{};// encoding, AO, DOF, deband
    std::array<float,4> temporal{}; // jitter pixels, history-valid, frame weight
};
inline constexpr std::size_t ConstantBufferBytes=256;
static_assert(sizeof(Constants)==144&&alignof(Constants)==16);
#if defined(__clang__)
static_assert(__builtin_offsetof(Constants,projection)==16&&__builtin_offsetof(Constants,mode)==80&&__builtin_offsetof(Constants,depth)==112);
#else
static_assert(offsetof(Constants,projection)==16&&offsetof(Constants,mode)==80&&offsetof(Constants,depth)==112);
#endif

inline Constants pack(const renderpacket::PostPass& post,const View& view,const Targets& targets,
                      DepthEncoding encoding=DepthEncoding::None){
    if(targets.width<1||targets.height<1||targets.outputWidth<1||targets.outputHeight<1||
       !std::isfinite(view.near)||!std::isfinite(view.far)||!std::isfinite(view.fov)||
       view.near<1e-12||view.far<=view.near||view.far>std::numeric_limits<float>::max()||view.fov<=0.)
        throw std::invalid_argument("invalid DX post constants");
    const auto& g=post.settings;
    const auto u=[](int value,int max){return std::uint32_t(std::clamp(value,0,max));};
    constexpr std::array<float,5> exposure{.65f,.8f,1.f,1.25f,1.5f};
    constexpr std::array<float,5> threshold{.40f,.53f,.66f,.80f,1.f};
    constexpr std::array<float,5> radius{.70f,1.f,1.5f,2.f,2.f}; // keep legacy top setting bounded
    Constants c;
    c.texels={1.f/targets.width,1.f/targets.height,1.f/targets.outputWidth,1.f/targets.outputHeight};
    c.projection={float(view.near),float(view.far),float(targets.outputWidth)/targets.outputHeight,view.fov};
    if(!(c.projection[1]>c.projection[0]))throw std::invalid_argument("float DX depth precision collapsed");
    c.light={exposure[u(g.exposure,4)],threshold[u(g.bloomThreshold,4)],.5f*u(g.bloomPower,4),radius[u(g.bloomRadius,4)]};
    c.grade={1.f+.15f*(float(u(g.saturation,4))-2.f),1.f+.15f*(float(u(g.contrast,4))-2.f),
             1.f+.12f*(float(u(g.gamma,4))-2.f),.035f*(float(u(g.temperature,4))-2.f)};
    c.effects={.5f*u(g.aoPower,4),.5f*u(g.aoRadius,4),
               std::isfinite(view.effectTime)?float(std::fmod(view.effectTime,4096./60.)*60.):0.f,0.f};
    c.mode={u(targets.effectiveAA,5),u(g.bloom,3),u(g.bloomQuality,2),u(g.toneCurve,2)};
    c.tone={std::uint32_t(targets.linearHdr),u(g.sharpen,4),u(g.grain,3),u(g.vignette,3)};
    c.depth={std::uint32_t(encoding),encoding!=DepthEncoding::None?u(g.occlusion,4):0u,
             encoding!=DepthEncoding::None?u(g.depthOfField,3):0u,u(g.deband,3)};
    return c;
}

// Native API contract: render accepted world geometry to scene extent;
// render/resolve color before changing its resource state to PIXEL_SHADER_RESOURCE.
// t1 (if supplied) is R32_FLOAT from the existing scene depth, not luminance.
// MSAA requires a separate native PSO and real depth resolve policy; if no
// such depth is bound pass DepthEncoding::None AND a null SRV at t1.
// Draw postVS/postPS as a single fullscreen triangle to output UNORM target,
// then compose HUD at output resolution (never AA/filter UI with scene).
inline constexpr char ShaderHlsl[]=R"HLSL(
cbuffer DXPost : register(b0) {
    float4 texels,projection,light,grade,effects;
    uint4 mode,tone,depth;
    float4 temporal;
};
Texture2D<float4> postColor : register(t0);
Texture2D<float> postDepth : register(t1);
Texture2D<float4> postReflectiveSurface : register(t3);
SamplerState linearClamp : register(s0);
struct PostVertex { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
PostVertex postVS(uint id : SV_VertexID) {
    PostVertex v;
    v.uv=float2((id<<1u)&2u,id&2u);
    v.pos=float4(v.uv*float2(2.,-2.)+float2(-1.,1.),0.,1.);
    return v;
}
float3 colorAt(float2 uv){return postColor.SampleLevel(linearClamp,uv,0).rgb;}
float luma(float3 c){return dot(c,float3(.299,.587,.114));}
float3 bright(float3 c){return c*smoothstep(light.y,light.y+.34,max(c.r,max(c.g,c.b)));}
float2 depthCenter(float2 uv){return clamp((floor(uv/texels.xy)+.5)*texels.xy,texels.xy*.5,1.-texels.xy*.5);}
float depthAt(float2 uv){
    float z=postDepth.Load(int3(int2(floor(depthCenter(uv)/texels.xy)),0));
    if(z>=1.)return projection.y;
    return depth.x==2u?projection.x*exp2(z*log2(projection.y/projection.x)):
        projection.x/(1.-z+z*(projection.x/projection.y));
}
float3 viewPoint(float2 uv,float z){
    // D3D texture coordinates are top-down. Mirror Y back to view space
    // before computing normals so the sample hemisphere faces the camera.
    return float3((uv*2.-1.)*float2(projection.z,-1.)*z/projection.w,z);
}
float3 depthPoint(float2 uv){uv=depthCenter(uv);return viewPoint(uv,depthAt(uv));}
float4 surfaceAt(float2 uv){
    return postReflectiveSurface.Load(int3(int2(floor(depthCenter(uv)/texels.xy)),0));
}
float2 projectRay(float3 p){
    return p.xy*float2(projection.w/projection.z,-projection.w)/max(p.z,projection.x)*.5+.5;
}
float4 screenReflection(float2 uv){
    float4 material=surfaceAt(uv);
    if(material.w<.015)return float4(0,0,0,0);
    float z=depthAt(uv);
    if(z>=projection.y*.98)return float4(0,0,0,0);
    float3 p=viewPoint(depthCenter(uv),z);
    float3 n=material.xyz*2.-1.;
    float nn=dot(n,n);
    if(nn<.25)return float4(0,0,0,0);
    n*=rsqrt(nn);
    float3 incident=normalize(p);
    if(dot(n,incident)>0.)n=-n;
    float3 ray=reflect(incident,n);
    float fresnel=.04+.96*pow(1.-saturate(-dot(incident,n)),5.);
    // Physical-scale bias avoids self-hit. Screen step grows slowly with
    // distance. Native depth handles both perspectives and log depth.
    float stepSize=max(projection.x*2.,z*.018);
    float3 origin=p+n*max(projection.x*.20,z*.0008);
    float distance=stepSize;
    float previousDistance=0.;
    float previousDelta=-stepSize;
    float4 hit=float4(0,0,0,0);
    [loop] for(uint i=0u;i<32u;++i){
        float3 samplePoint=origin+ray*distance;
        if(samplePoint.z<=projection.x||samplePoint.z>=projection.y*.98)break;
        float2 q=projectRay(samplePoint);
        if(any(q<texels.xy)||any(q>1.-texels.xy))break;
        float sampled=depthAt(q);
        float delta=samplePoint.z-sampled;
        float thickness=max(projection.x*3.,samplePoint.z*.025);
        float separation=length((q-uv)/texels.xy);
        if(i>0u&&previousDelta<0.&&delta>=0.&&sampled<projection.y*.98&&separation>3.){
            // Refine first crossing. Discard disoccluded, distant or
            // reflective self-hits instead of smearing unrelated pixels.
            float lo=previousDistance,hi=distance;
            [unroll] for(uint k=0u;k<5u;++k){
                float mid=(lo+hi)*.5;
                float3 r=origin+ray*mid;
                float2 t=projectRay(r);
                if(r.z>=depthAt(t))hi=mid;else lo=mid;
            }
            float3 best=origin+ray*hi;
            float2 t=projectRay(best);
            float dz=best.z-depthAt(t);
            float2 edge=min(t,1.-t);
            float fade=smoothstep(.015,.09,min(edge.x,edge.y));
            float confidence=1.-smoothstep(thickness*.18,thickness,max(0.,dz));
            if(surfaceAt(t).w<.15&&dz>=-thickness*.1&&all(t>=texels.xy)&&all(t<=1.-texels.xy)){
                hit=float4(colorAt(t),material.w*fresnel*fade*confidence*.92);
            }
            break;
        }
        // The actual drawn sky is available in postColor at clear depth.
        // Use it only when the reflection ray projects to a clear texel.
        if(i>3u&&sampled>=projection.y*.98&&ray.y>0.&&separation>4.){
            float2 edge=min(q,1.-q);
            hit=float4(colorAt(q),material.w*fresnel*.45*smoothstep(.015,.09,min(edge.x,edge.y)));
        }
        previousDelta=delta;previousDistance=distance;
        distance+=stepSize*(1.+.11*(float)i);
    }
    return hit;
}
float ambientOcclusion(float2 uv){
    uv=depthCenter(uv);
    float z=depthAt(uv);
    if(z>=projection.y*.98)return 0.;
    float3 p=viewPoint(uv,z);
    float3 left=p-depthPoint(uv-float2(texels.x,0.)),right=depthPoint(uv+float2(texels.x,0.))-p;
    float3 south=p-depthPoint(uv-float2(0.,texels.y)),north=depthPoint(uv+float2(0.,texels.y))-p;
    float3 dx=abs(left.z)<abs(right.z)?left:right,dy=abs(south.z)<abs(north.z)?south:north;
    if(abs(dx.z)>z*.12||abs(dy.z)>z*.12)return 0.;
    float3 crossed=cross(dx,dy);float normalLength=length(crossed);
    if(normalLength<1e-20)return 0.;
    float3 normal=crossed/normalLength;
    float radius=clamp(z*.035,projection.x*4.,max(projection.x*4.,1.6*max(projection.x/.025,.001)));
    float2 extent=clamp(float2(projection.w/projection.z,projection.w)*radius/(2.*z)*effects.y,texels.xy*2.,texels.xy*24.);
    uint count=depth.y==1u?4u:depth.y==2u?8u:depth.y==3u?12u:24u;
    float precisionStep=depth.x==2u?z*log(projection.y/projection.x)*2e-7:z*z/projection.x*2e-7;
    float sum=0.;
    [loop] for(uint i=0u;i<24u;++i){
        if(i>=count)break;
        float a=(float)i*2.39996323;
        float2 q=uv+float2(cos(a),sin(a))*extent*sqrt(((float)i+.65)/(float)count);
        if(any(q<texels.xy*.5)||any(q>1.-texels.xy*.5))continue;
        float3 delta=depthPoint(q)-p;float d=length(delta);
        if(d<radius*1.6&&d>max(radius*.025,precisionStep)){
            float h=dot(normal,delta)-precisionStep;
            sum+=max(0.,h/d-.14)*(1.-smoothstep(radius*.25,radius*1.6,d));
        }
    }
    return clamp(sum/(float)count*1.55,0.,.30);
}
float4 postPS(PostVertex input) : SV_Target0 {
    float2 uv=input.uv;
    float3 center=colorAt(uv),result=center;
    bool supersampled=all(texels.zw>texels.xy*1.01);
    if(supersampled){
        float2 d=texels.zw*.25;
        result=.25*(colorAt(uv+d)+colorAt(uv-d)+colorAt(uv+float2(-d.x,d.y))+colorAt(uv+float2(d.x,-d.y)));
    }
    if(texels.z<texels.x*.999){
        float3 n=colorAt(uv+float2(0.,texels.y)),s=colorAt(uv-float2(0.,texels.y));
        float3 e=colorAt(uv+float2(texels.x,0.)),w=colorAt(uv-float2(texels.x,0.));
        float3 average=.25*(n+s+e+w);
        float contrast=saturate((max(abs(luma(e)-luma(w)),abs(luma(n)-luma(s)))-.015)*5.);
        result=clamp(center+(center-average)*(.22*contrast),min(center,min(min(n,s),min(e,w))),max(center,max(max(n,s),max(e,w))));
    }
    if(mode.x==1u||mode.x==5u){
        float a=luma(colorAt(uv+texels.xy*float2(-1,1))),b=luma(colorAt(uv+texels.xy*float2(1,1)));
        float c=luma(colorAt(uv+texels.xy*float2(-1,-1))),d=luma(colorAt(uv+texels.xy*float2(1,-1)));
        float m=luma(center),low=min(m,min(min(a,b),min(c,d))),high=max(m,max(max(a,b),max(c,d)));
        if(high-low>max(.020,high*.10)){
            float2 direction=float2(-((a+b)-(c+d)),(a+c)-(b+d));
            float reduce=max((a+b+c+d)*.03125,.0078125);
            direction=clamp(direction/(min(abs(direction.x),abs(direction.y))+reduce),-6.,6.)*texels.xy;
            float3 inside=.5*(colorAt(uv-direction/6.)+colorAt(uv+direction/6.));
            float edgeWeight=smoothstep(.020,.16,high-low);
            float3 filtered=lerp(center,inside,lerp(.45,.90,edgeWeight));
            result=supersampled?lerp(result,filtered,.25):filtered;
        }
    }
    [branch] if(depth.x!=0u&&depth.z>0u){
        float focus=depthAt(float2(.5,.5)),current=depthAt(uv);
        if(focus<projection.y*.98&&current<projection.y*.98){
            float separation=abs(log2(max(current,projection.x)/max(focus,projection.x)));
            float radius=clamp(separation*(float)depth.z*.95,0.,3.2);
            if(radius>.38){
                float3 sum=result;float mass=1.;
                [unroll] for(int i=0;i<6;++i){
                    float a=(float)i*1.04719755;
                    float2 q=clamp(uv+float2(cos(a),sin(a))*texels.zw*radius,texels.xy*.5,1.-texels.xy*.5);
                    if(abs(depthAt(q)-current)<=max(current*.08,projection.x*5.)){sum+=colorAt(q);mass+=1.;}
                }
                result=lerp(result,sum/mass,clamp(radius/3.2,0.,.72));
            }
        }
    }
    if(tone.y>0u){
        float3 n=colorAt(uv+float2(0.,texels.y)),s=colorAt(uv-float2(0.,texels.y));
        float3 e=colorAt(uv+float2(texels.x,0.)),w=colorAt(uv-float2(texels.x,0.));
        result=clamp(result+(result-(n+s+e+w)*.25)*(float)tone.y*.065,min(min(n,s),min(e,w)),max(max(n,s),max(e,w)));
    }
    [branch] if(depth.x!=0u&&depth.y>0u&&effects.x>0.)result*=1.-ambientOcclusion(uv)*effects.x;
    [branch] if(effects.w>.5&&depth.x!=0u){
        float4 reflection=screenReflection(uv);
        result=lerp(result,reflection.rgb,saturate(reflection.a));
    }
    if(mode.y>0u&&light.z>0.){
        uint count=mode.z==0u?4u:mode.z==1u?8u:16u;
        float3 glow=0.;float total=0.;
        [loop] for(uint i=0u;i<16u;++i){
            if(i>=count)break;
            float a=(float)i*6.2831853/(float)count;
            float2 d=float2(cos(a),sin(a))*texels.xy*light.w;
            glow+=bright(colorAt(uv+d*3.))*.65+bright(colorAt(uv+d*8.))*.35;
            if(mode.z==2u){glow+=bright(colorAt(uv+d*16.))*.25;total+=.25;}
            total+=1.;
        }
        result+=glow/total*(float)mode.y*.10*light.z;
    }
    if(tone.x!=0u){
        float3 x=max(result*light.x,0.);
        if(mode.w==0u)result=x/(1.+x);
        else if(mode.w==2u)result=1.-exp(-x);
        else result=(x*(2.51*x+.03))/(x*(2.43*x+.59)+.14);
    }
    if(grade.y!=1.)result=(result-.5)*grade.y+.5;
    if(grade.x!=1.)result=lerp(luma(result).xxx,result,grade.x);
    if(grade.w!=0.)result*=float3(1.+grade.w,1.,1.-grade.w);
    if(grade.z!=1.)result=pow(max(result,0.),1./grade.z);
    if(tone.w>0u){
        float2 centered=uv*2.-1.;
        result*=1.-smoothstep(.35,1.65,dot(centered,centered))*(float)tone.w*.065;
    }
    if(tone.z>0u||depth.w>0u){
        float2 pixel=floor(uv/texels.zw);
        float stable=frac(sin(dot(pixel,float2(12.9898,78.233)))*43758.5453)-.5;
        float moving=frac(sin(dot(pixel+float2(effects.z*1.37,effects.z*.73),float2(39.346,11.135)))*47453.5453)-.5;
        result+=moving*(float)tone.z*.006+stable*(float)depth.w*.0015;
    }
    return float4(saturate(result),1.);
}
 )HLSL";

// Deterministic temporal spatial upscaling before filmic grading or HUD.
// The caller supplies real motion, material reaction, predicted previous
// depth and ping-pong history. History can never be sampled across a reset.
inline constexpr char TemporalHlsl[]=R"HLSL(
Texture2D<float2> temporalMotion : register(t5);
Texture2D<float2> temporalReactive : register(t6);
Texture2D<float4> temporalHistory : register(t7);
Texture2D<float> temporalHistoryDepth : register(t8);
struct TemporalOutput {float4 color : SV_Target0;float depthValue : SV_Target1;};
float physicalDepth(float d){
    if(d>=1.)return projection.y;
    return depth.x==2u?projection.x*exp2(d*log2(projection.y/projection.x)):
        projection.x/(1.-d+d*(projection.x/projection.y));
}
TemporalOutput temporalPS(PostVertex input){
    TemporalOutput r;
    float2 uv=clamp(input.uv+temporal.xy*texels.xy,texels.xy*.5,1.-texels.xy*.5);
    int2 pixel=int2(floor(depthCenter(uv)/texels.xy));
    float3 current=colorAt(uv);
    if(effects.w>.5&&depth.x!=0u){
        float4 reflectColor=screenReflection(uv);
        current=lerp(current,reflectColor.rgb,saturate(reflectColor.a));
    }
    r.depthValue=postDepth.Load(int3(pixel,0));
    float3 result=current;
    [branch] if(temporal.z>.5){
        float2 velocity=temporalMotion.Load(int3(pixel,0));
        float2 material=temporalReactive.Load(int3(pixel,0));
        float2 past=input.uv+velocity;
        if(all(past>=texels.zw*.5)&&all(past<=1.-texels.zw*.5)&&material.x<.99&&r.depthValue<1.){
            int2 prevPixel=int2(floor(past/texels.zw));
            float previous=physicalDepth(temporalHistoryDepth.Load(int3(prevPixel,0)));
            float expected=physicalDepth(material.y);
            float depthDifference=abs(previous-expected);
            float gate=1.-smoothstep(max(projection.x*.15,expected*.012),
                max(projection.x*.7,expected*.05),depthDifference);
            float3 lo=current,hi=current;
            [unroll] for(int y=-1;y<=1;++y)
                [unroll] for(int x=-1;x<=1;++x){
                    float3 c=colorAt(uv+float2(x,y)*texels.xy);lo=min(lo,c);hi=max(hi,c);
                }
            float3 old=temporalHistory.SampleLevel(linearClamp,past,0).rgb;
            old=clamp(old,lo-.012,hi+.012);
            float movement=length(velocity/texels.xy);
            float weight=saturate(temporal.w*gate*(1.-material.x)/(1.+.12*movement));
            result=lerp(current,old,weight);
        }
    }
    r.color=float4(max(result,0.),1.);
    return r;
}
)HLSL";

// Separate single-sample R32 depth target. Device and logarithmic depth in
// this renderer both map nearer values to smaller numbers; nearest coverage
// prevents background/sky leaking into real foreground AA edges.
inline constexpr char DepthResolveHlsl[]=R"HLSL(
Texture2DMS<float> multisampleDepth : register(t2);
float resolveDepthPS(PostVertex input) : SV_Target0 {
    uint width,height,count;
    multisampleDepth.GetDimensions(width,height,count);
    int2 pixel=int2(input.pos.xy);
    if(any(pixel<0)||pixel.x>=int(width)||pixel.y>=int(height))return 1.;
    float resolved=1.;
    [loop] for(uint i=0u;i<8u;++i){
        if(i>=count)break;
        resolved=min(resolved,multisampleDepth.Load(pixel,int(i)));
    }
    return resolved;
}
Texture2DMS<float4> multisampleReflectiveSurface : register(t4);
struct DepthSurface {float depthValue : SV_Target0;float4 surface : SV_Target1;};
DepthSurface resolveDepthSurfacePS(PostVertex input){
    uint w,h,count;multisampleDepth.GetDimensions(w,h,count);
    int2 pixel=int2(input.pos.xy);
    DepthSurface outValue;outValue.depthValue=1.;outValue.surface=float4(.5,.5,.5,0.);
    if(all(pixel>=0)&&pixel.x<int(w)&&pixel.y<int(h)){
        [loop] for(uint i=0u;i<8u;++i){
            if(i>=count)break;
            float value=multisampleDepth.Load(pixel,int(i));
            if(value<outValue.depthValue){
                outValue.depthValue=value;
                outValue.surface=multisampleReflectiveSurface.Load(pixel,int(i));
            }
        }
    }
    return outValue;
}
)HLSL";

} // namespace dxpost

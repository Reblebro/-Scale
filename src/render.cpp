#include "dx-geology-volume.hpp"
#include "thin-material-scatter.hpp"
#include "world-material-textures.hpp"
#include <cstring>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif
#include "render.hpp"
#include "render-command-packet.hpp"
#include "water-frame.hpp"
#include "fractal-rootheart-art.hpp"
#include "shore-waterline.hpp"
#include "terrain-normals.hpp"
#include "horizon-performance.hpp"
#include "platform.hpp"
#include "world.hpp"
#include "natural-world.hpp"
#include <array>
#include <atomic>
#include <fstream>
#include <iostream>
#include <new>
#include <stdexcept>
#include <string>
#include <utility>
#include <unordered_map>

namespace {
using U=unsigned;
using I=int;
using F=float;
using B=unsigned char;
using P=std::ptrdiff_t;
using S=void*;
using U64=std::uint64_t;
#define GL_API(X) \
    X(void,Viewport,I,I,I,I) X(void,ClearColor,F,F,F,F) X(void,Clear,U) X(void,Enable,U) \
    X(void,Disable,U) X(void,DepthFunc,U) X(void,DepthMask,B) X(void,BlendFunc,U,U) X(U,CreateShader,U) \
    X(void,ShaderSource,U,I,const char* const*,const I*) X(void,CompileShader,U) \
    X(void,GetShaderiv,U,U,I*) X(void,GetShaderInfoLog,U,I,I*,char*) X(void,DeleteShader,U) \
    X(U,CreateProgram) X(void,AttachShader,U,U) X(void,LinkProgram,U) X(void,GetProgramiv,U,U,I*) \
    X(void,GetProgramInfoLog,U,I,I*,char*) X(void,DeleteProgram,U) X(void,UseProgram,U) \
    X(void,GenVertexArrays,I,U*) X(void,BindVertexArray,U) X(void,DeleteVertexArrays,I,const U*) \
    X(void,GenBuffers,I,U*) X(void,BindBuffer,U,U) X(void,BufferData,U,P,const void*,U) \
    X(void,BufferSubData,U,P,P,const void*) X(void,DeleteBuffers,I,const U*) X(void,EnableVertexAttribArray,U) \
    X(void,VertexAttribPointer,U,I,U,B,I,const void*) X(void,DrawArrays,U,I,I) X(void,DrawElements,U,I,U,const void*) \
    X(I,GetUniformLocation,U,const char*) X(void,Uniform1i,I,I) X(void,Uniform1f,I,F) \
    X(void,Uniform2f,I,F,F) X(void,Uniform3f,I,F,F,F) X(void,Uniform3fv,I,I,const F*) X(void,Uniform4fv,I,I,const F*) \
    X(void,ActiveTexture,U) X(void,GenTextures,I,U*) X(void,BindTexture,U,U) \
    X(void,GetIntegerv,U,I*) X(void,GetFloatv,U,F*) X(U,GetError) X(const B*,GetStringi,U,U) X(void,TexParameterf,U,U,F) X(void,TexParameteri,U,U,I) X(void,PixelStorei,U,I) X(void,GenerateMipmap,U) \
    X(void,TexImage2D,U,I,I,I,I,I,U,U,const void*) X(void,TexImage3D,U,I,I,I,I,I,I,U,U,const void*) \
    X(void,DeleteTextures,I,const U*) X(void,GenFramebuffers,I,U*) X(void,BindFramebuffer,U,U) \
    X(void,DeleteFramebuffers,I,const U*) X(U,CheckFramebufferStatus,U) \
    X(void,FramebufferTexture2D,U,U,U,U,I) X(void,DrawBuffer,U) X(void,ReadBuffer,U) \
    X(void,GenRenderbuffers,I,U*) X(void,BindRenderbuffer,U,U) X(void,DeleteRenderbuffers,I,const U*) \
    X(void,RenderbufferStorageMultisample,U,I,U,I,I) X(void,RenderbufferStorage,U,U,I,I) X(void,FramebufferRenderbuffer,U,U,U,U) \
    X(void,BlitFramebuffer,I,I,I,I,I,I,I,I,U,U) X(void,ReadPixels,I,I,I,I,U,U,void*) \
    X(S,FenceSync,U,U) X(U,ClientWaitSync,S,U,U64) X(void,DeleteSync,S) X(void,Finish)
#define DECL(R,N,...) R(*gl##N)(__VA_ARGS__)=nullptr;
GL_API(DECL)
#undef DECL
void loadGL() {
#define LOAD(R,N,...) gl##N=reinterpret_cast<decltype(gl##N)>(SDL_GL_GetProcAddress("gl" #N)); if(!gl##N) throw std::runtime_error("Missing graphics function gl" #N);
    GL_API(LOAD)
#undef LOAD
}
constexpr U Framebuffer=0x8d40,ReadFramebuffer=0x8ca8,DrawFramebuffer=0x8ca9,
    Renderbuffer=0x8d41,ColorAttachment=0x8ce0,DepthAttachment=0x8d00,Complete=0x8cd5;
constexpr U ArrayBuffer=0x8892, Static=0x88e4, Stream=0x88e0, Float=0x1406, Byte=0x1401,
    Texture=0x0de1, Layers=0x8c1a, Triangles=4, Depth=0x0b71, Blend=0x0be2, CullFace=0x0b44,
    RGB=0x1907, Red=0x1903, FilterMin=0x2801, FilterMag=0x2800, Linear=0x2601, Edge=0x812f,
    WrapS=0x2802,WrapT=0x2803;
void attribute(U slot,I size,I stride,std::size_t offset) {
    glEnableVertexAttribArray(slot);
    glVertexAttribPointer(slot,size,Float,0,stride,reinterpret_cast<const void*>(offset));
}
U compile(U type,const char* source) {
    U handle=glCreateShader(type);
    glShaderSource(handle,1,&source,nullptr);
    glCompileShader(handle);
    I okay;
    glGetShaderiv(handle,0x8b81,&okay);
    if (!okay) {
        char log[2048]{};
        glGetShaderInfoLog(handle,sizeof(log),nullptr,log);
        glDeleteShader(handle);
        throw std::runtime_error(std::string("Graphics shader: ")+log);
    }
    return handle;
}
U program(const char* vertex,const char* fragment) {
    const U a=compile(0x8b31,vertex),b=compile(0x8b30,fragment);
    const U result=glCreateProgram();
    glAttachShader(result,a); glAttachShader(result,b); glLinkProgram(result);
    glDeleteShader(a);glDeleteShader(b);
    I okay;
    glGetProgramiv(result,0x8b82,&okay);
    if(!okay) {
        char log[2048]{};
        glGetProgramInfoLog(result,sizeof(log),nullptr,log);
        glDeleteProgram(result);
        throw std::runtime_error(std::string("Graphics link: ")+log);
    }
    return result;
}
// A small depth-only atlas for the nearby forest. Direction matches the sky.


Vec shadowRight(Vec sun){
    return unit(cross(std::abs(sun.y)>.98?Vec{0,0,1}:Vec{0,1,0},sun));
}
constexpr const char* canopyVertex=R"GLSL(#version 330 core
layout(location=0) in vec3 position;
uniform vec3 offset,sunDir,sunRight,sunUp;
uniform float shadowRadius,shadowDepthRange,modelScale;
uniform vec2 modelYaw,modelPitch;
void main(){
    mat3 rot=mat3(modelYaw.x,0,-modelYaw.y,0,1,0,modelYaw.y,0,modelYaw.x);
    mat3 inc=mat3(1,0,0,0,modelPitch.x,-modelPitch.y,0,modelPitch.y,modelPitch.x);
    vec3 p=rot*inc*position*modelScale+offset;
    gl_Position=vec4(dot(p,sunRight)/shadowRadius,dot(p,sunUp)/shadowRadius,-dot(p,sunDir)/shadowDepthRange,1.0);
}
)GLSL";
constexpr const char* canopyFragment=R"GLSL(#version 330 core
void main(){}
)GLSL";
// Shared by opaque and sky shaders. Camera-relative coordinates retain
// precision and make the same light volume continuous across chunk seams.
constexpr const char* canopyLighting=R"GLSL(
uniform bool canopyActive;
uniform sampler2DShadow canopyMap;
uniform sampler2DShadow creatureMap;
uniform bool creatureActive;
uniform vec3 creatureOffset;
uniform float creatureRadius,creatureDepthRange;
uniform vec3 shadowOffset,sunDir,sunRight,sunUp;
uniform float shadowRadius;
uniform int canopySteps,shadowFilter;
uniform float shadowWeight,solarTwilight;
// Optical density, eye height above sea, fog horizon range, cloud cover.
uniform vec4 fieldWeather;
uniform vec4 mistPhase; // advected x/z phase, daylight, solar elevation
vec3 weatherAir(vec3 color,vec3 ray,float travel){
    if(fieldWeather.x<=0. || travel<=.01)return color;
    // Integrate only inside the shallow coastal/valley slab; sky, terrain
    // and water use the same camera-relative world phase and far endpoint.
    float y=fieldWeather.y,dy=ray.y;
    const float low=-.3,high=10.8;
    float start=0.,end=min(travel,fieldWeather.z);
    if(abs(dy)>1e-4){
        float a=(low-y)/dy,b=(high-y)/dy;
        start=max(start,min(a,b));end=min(end,max(a,b));
    }else if(y<=low||y>=high)return color;
    float span=end-start;
    if(span<=0.)return color;
    float a=start+span*.23,b=start+span*.71;
    vec2 q=vec2(dot(ray.xz,vec2(.092,.048)),dot(ray.xz,vec2(-.041,.083)));
    vec2 phase=q*vec2(a,b)+mistPhase.xy;
    float left=smoothstep(low,low+1.3,y+a*dy)*(1.-smoothstep(2.4,high,y+a*dy));
    float right=smoothstep(low,low+1.3,y+b*dy)*(1.-smoothstep(2.4,high,y+b*dy));
    float mass=span*(left*(.64+.27*sin(phase.x))+right*(.64+.27*sin(phase.y)))*.5;
    float blend=min(.61,1.-exp2(-fieldWeather.x*mass*.12));
    float face=pow(max(0.,dot(ray,sunDir)),3.);
    vec3 colorDay=mix(vec3(.54,.65,.67),vec3(.84,.65,.45),solarTwilight*(.16+.59*face));
    vec3 tint=mix(vec3(.060,.100,.147),colorDay,mistPhase.z);
    return mix(color,tint,blend);
}
vec3 canopyCoord(vec3 point){
    vec3 p=point+shadowOffset;
    return vec3(vec2(dot(p,sunRight),dot(p,sunUp))/(2.0*shadowRadius)+.5,
        .5-dot(p,sunDir)/200.0);
}
float shadowTap(vec3 uv,vec2 delta,float bias){
    return texture(canopyMap,vec3(uv.xy+delta,uv.z-bias));
}
float mapEdge(vec3 uv){
    return 1.0-smoothstep(.43,.49,max(abs(uv.x-.5),abs(uv.y-.5)));
}
// Receiver-plane depth correction: compare each tap against its own
// projected receiver depth. Material relief must not affect shadow bias.
vec2 receiverSlope(vec3 normal,float radius,float depthRange){
    float nz=dot(normal,sunDir);
    float safe=(nz<0.?-1.:1.)*max(abs(nz),.15);
    return vec2(dot(normal,sunRight),dot(normal,sunUp))*(radius/depthRange)/safe;
}
float compareShadow(sampler2DShadow map,vec3 uv,vec2 delta,vec2 slope,float bias){
    return texture(map,vec3(uv.xy+delta,uv.z+dot(slope,delta)-bias));
}
float filteredShadow(sampler2DShadow map,vec3 uv,vec3 normal,float radius,float depthRange,int quality){
    float edge=mapEdge(uv);
    if(edge<=0. || uv.z<=0. || uv.z>=1.)return 1.;
    vec2 texel=1./vec2(textureSize(map,0));
    vec2 slope=receiverSlope(normal,radius,depthRange);
    // Cover the hardware bilinear footprint and residual depth quantization.
    float bias=1.05*dot(abs(slope),texel)+max(4./16777216.,.18*radius*texel.x/depthRange);
    float sum=0.,weight=0.;
    if(quality==0)sum=compareShadow(map,uv,vec2(0),slope,bias);
    else if(quality==1){
        sum=.25*(compareShadow(map,uv,texel*vec2(-.65,-.65),slope,bias)
            +compareShadow(map,uv,texel*vec2(.65,-.65),slope,bias)
            +compareShadow(map,uv,texel*vec2(-.65,.65),slope,bias)
            +compareShadow(map,uv,texel*vec2(.65,.65),slope,bias));
    }else{
        int k=quality>=3?2:1;
        for(int y=-k;y<=k;++y)for(int x=-k;x<=k;++x){
            float w=1./(1.+float(x*x+y*y)*.35);
            sum+=w*compareShadow(map,uv,texel*vec2(x,y),slope,bias);weight+=w;
        }
        sum/=weight;
    }
    return mix(1.,sum,edge);
}
float treeSun(vec3 point,vec3 normal){
    return filteredShadow(canopyMap,canopyCoord(point),normal,shadowRadius,100.,shadowFilter);
}
float canopySun(vec3 point,vec3 normal){
    float tree=treeSun(point,normal);
    if(!creatureActive || tree<=0.0)return tree;
    vec3 p=point+creatureOffset;
    vec3 uv=vec3(vec2(dot(p,sunRight),dot(p,sunUp))/(2.*creatureRadius)+.5,.5-dot(p,sunDir)/(2.*creatureDepthRange));
    float creature=filteredShadow(creatureMap,uv,normal,creatureRadius,creatureDepthRange,min(shadowFilter,1));
    return min(tree,creature);
}
// Ten fixed-cost hardware-filtered samples of occluded sunlight along the eye ray.
// No scattering beyond an opaque surface; no ray/triangle intersection work.
vec3 canopyAir(vec3 ray,float travel){
    if(!canopyActive || canopySteps<=0 || travel<.15 || shadowWeight<.001)return vec3(0.0);
    float limit=min(travel,45.0);
    // Maintain the requested spatial sample density instead of doing all 32
    // taps even for a nearby opaque surface. Full-range rays retain quality.
    int steps=min(canopySteps,max(2,int(ceil(float(canopySteps)*limit/45.0))));
    float stepLength=limit/float(steps);
    float sum=0.0;
    // Interleaved screen-space jitter trades visible slices for fine grain.
    float jitter=fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))));
    // Project the ray once; the atlas transform is affine. The attenuation
    // is a geometric progression, with the same jitter and sample positions.
    float first=(.20+.60*jitter)*stepLength;
    vec3 uv=canopyCoord(ray*first);
    vec3 increment=vec3(dot(ray,sunRight)/(2.0*shadowRadius),
        dot(ray,sunUp)/(2.0*shadowRadius),-dot(ray,sunDir)/200.0)*stepLength;
    float attenuation=exp(-first*.032),decay=exp(-stepLength*.032);
    // All sample positions form a line in atlas space. The inner .43
    // rectangle has exactly unit edge weight, so when the whole segment
    // lies safely inside it we can remove the repeated edge/depth tests.
    // Keep a margin for FP accumulation; border rays retain the full path.
    vec3 last=uv+increment*float(steps-1);
    vec3 lo=min(uv,last),hi=max(uv,last);
    bool interior=all(greaterThan(lo,vec3(.0701,.0701,.0001))) &&
                  all(lessThan(hi,vec3(.9299,.9299,.9999)));
    for(int i=0;i<steps;i++,uv+=increment,attenuation*=decay){
        float edge=1.0;
        if(!interior){
            edge=mapEdge(uv);
            if(edge<=0.0 || uv.z<=0.0 || uv.z>=1.0)continue;
        }
        sum+=shadowTap(uv,vec2(0.0),.0008)*edge*attenuation;
    }
    float phase=.43+.57*pow(max(dot(ray,sunDir),0.0),3.0);
    float brightness=.025;
    if(fieldWeather.x>0.){
        // Retain the original canopy visibility samples and multiply only
        // real sunlight. Wet low sun makes the occlusion shafts more legible.
        float lowSun=smoothstep(.075,.23,mistPhase.w)*(1.-smoothstep(.27,.52,mistPhase.w));
        brightness*=1.+2.5*lowSun*fieldWeather.x*(1.-.66*fieldWeather.w);
    }
    return mix(vec3(1.0,.81,.48),vec3(1.0,.46,.20),solarTwilight)*sum*stepLength*brightness*phase*shadowWeight;
}
)GLSL";
std::string withCanopy(const char* shader){
    std::string source(shader);
    source.insert(source.find('\n')+1,canopyLighting);
    return source;
}
static_assert(Water==14, "campaign water layer in the field shader");
constexpr const char* fieldVertex=R"GLSL(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in float material;
layout(location=4) in vec3 shade;
uniform vec3 origin, originRemainder, forward, right, up;
uniform vec2 rotation,tilt;
uniform float gait;
uniform vec3 rustleCenter;
uniform vec2 rustle;
uniform vec4 grassBreeze; // direction, world phase and bounded amplitude
uniform float scale, aspect, zNear, zFar, fov, ambient;
out vec3 surface,terrainPosition,n,sunlight;
flat out vec3 tint;
out vec3 skinTint;
uniform vec3 terrainOrigin,fractalGrainOrigin;
out vec3 fractalGrainPosition;
uniform vec3 fieldSun,sunTint;
out vec2 tex;
flat out int layer;
flat out float coastalReceiver;
out float distanceToEye;
void main() {
    mat3 rot=mat3(rotation.x,0,-rotation.y, 0,1,0, rotation.y,0,rotation.x);
    mat3 incline=mat3(1,0,0, 0,tilt.x,-tilt.y, 0,tilt.y,tilt.x);
    vec3 local=position;
    if(gait!=0.0)local.z+=gait*sign(local.x)*clamp((0.68-local.y)/0.68,0.0,1.0);
    vec3 oriented=rot*incline*local*scale;
    surface=(origin+oriented)+originRemainder;
    terrainPosition=terrainOrigin+oriented;
    // Ground-cover tags are intentionally below the .25 coastal/canopy marker.
    float blade=fract(material);
    if(rustle.y>0. && blade>0. && blade<.20){
        vec3 relative=surface-rustleCenter;
        float dist=length(relative.xz);
        float falloff=(1.-smoothstep(0.,rustle.x,dist))*
                      (1.-smoothstep(.60,1.30,abs(relative.y)));
        vec2 away=relative.xz/max(dist,.012);
        vec3 displacement=vec3(away.x,-.42,away.y)*(blade*8.*rustle.y*falloff);
        surface+=displacement;terrainPosition+=displacement;
    }
    if(grassBreeze.w>0. && blade>0. && blade<.20){
        float distance2=dot(surface,surface);
        if(distance2<900.){
            float air=.55+.45*sin(dot(surface.xz,vec2(.64,.39))+grassBreeze.z);
            float tip=blade*8.;
            float amount=tip*tip*grassBreeze.w*air*(1.-smoothstep(230.,900.,distance2));
            vec3 bend=vec3(grassBreeze.x,-.23,grassBreeze.y)*amount;
            surface+=bend;terrainPosition+=bend;
        }
    }
    float d=dot(surface,forward);
    gl_Position=vec4(dot(surface,right)*fov/aspect,dot(surface,up)*fov,
        (zFar+zNear)/(zFar-zNear)*d-(2*zFar*zNear)/(zFar-zNear),d);
    // World phase modulo one metre, before camera or wind displacement.
    fractalGrainPosition=fractalGrainOrigin+oriented;
    n=rot*incline*normal; tint=shade; skinTint=shade; tex=uv; layer=int(material); coastalReceiver=fract(material);
    float sun=max(dot(n,fieldSun),0.0);
    vec3 bounce=mix(vec3(0.68,0.59,0.51),vec3(0.80,0.88,0.98),0.5+0.5*n.y);
    sunlight=ambient*(bounce+vec3(0.41,0.36,0.29)*sunTint*sun);
    distanceToEye=d;
}
)GLSL";
const std::string fieldFragmentStorage =
    std::string(R"GLSL(#version 330 core
in vec3 surface,terrainPosition,n,sunlight;
in vec3 fractalGrainPosition;
flat in vec3 tint;
in vec3 skinTint;
uniform bool terrainSurface,twoSidedLeaf,ultraRootReceiver;
uniform sampler3D geology;
uniform vec3 detailPhase0,detailPhase1,woodPhase0,woodPhase1;
uniform float detailFrequency,detailBlend,detailAmount,detailInvBody;
uniform int surfaceQuality;

in vec2 tex;
flat in int layer;
flat in float coastalReceiver;
in float distanceToEye;
uniform sampler2DArray materials;
uniform sampler2D northSkin;
uniform vec3 sky;
uniform vec4 lamps[8];
uniform vec3 lampTint[8];
uniform float trailRadius;
uniform int lightCount;
uniform vec4 rootheartSap[2];
uniform int rootheartSapCount;
uniform vec4 fractalLight; // xyz camera-relative, w radius; zero for macro/legacy
uniform vec4 fractalCracks[2]; // local roof opening, w projected penumbra radius
uniform float fractalCrackStrength;
uniform vec4 fractalHost; // xyz camera-relative, w coverage
uniform int fractalHostMode;
uniform vec4 groundContacts[8]; // camera-relative world positions, W = footprint radius
uniform int groundContactCount;
uniform float materialDaylight;
uniform vec3 gateLights[2];
uniform int gateLightCount;
uniform float effectTime;
uniform vec3 waterEyePhase;
uniform bool organicOcean;
uniform vec3 oceanCurlPhase;
uniform vec4 oceanChopPhase;
uniform vec2 oceanFinePhase;
uniform vec4 rippleEyePhase;
uniform float rippleFrequency,rippleBlend,rippleAmount;
uniform bool submerged;
uniform vec3 waterExtinction;
uniform bool stratifiedWater;
uniform vec2 causticEyePhase;
uniform vec2 coastOptics; // enabled, sea plane relative to the eye
uniform vec3 beamDirection;
uniform float beamReach;
uniform bool microBeam;
#ifdef CLIPPED
uniform vec3 cutLo,cutHi;
uniform int cut;
uniform float cutOwnerInset;
#endif
uniform float fog,emissive,cellGrid,lodBias;
uniform float ambient;
uniform vec3 fieldSun,sunTint;
uniform vec4 fieldLunar; // sky moon direction and night contribution
#ifdef LOG_DEPTH
uniform float depthNear,depthNormalization;
#endif
out vec4 pixel;
)GLSL") + thinscatter::Shader + std::string(R"GLSL(
// The noise is a volume in world units. A newly cut wall samples the same
// folded beds as its floor and neighboring chunks, at every mesh resolution.
vec3 groundColor(vec3 p,vec3 normal,out float relief){
    if(layer==8){
        // These are continuous absolute-world fields, not face UV tiles.
        // The bole stretches its fibers vertically. On rising root shoulders,
        // extend the same bands outward along the grain instead of exposing a
        // round transverse noise cross section. Slope only blends fields; it
        // never selects between two coordinate systems at a voxel boundary.
        vec3 q=p/64.;
        float bend=texture(geology,q*vec3(2.,.33,2.)+vec3(.23,.17,.62)).r-.5;
        vec3 w=q+vec3(bend,0.,-bend)*.004;
        vec3 along=vec3(10.,.32,10.);
        float grain=texture(geology,w*along).r;
        float fine=surfaceQuality>=2?texture(geology,w*along*4.2+vec3(.29,.21,.68)).r:grain;
        float shoulder=smoothstep(.24,.83,normal.y);
        if(shoulder>0.){
            vec2 radial=normal.xz*normal.xz+vec2(.04);
            float acrossX=radial.y/(radial.x+radial.y);
            float x=texture(geology,w*vec3(1.5,.61,13.)+vec3(.18,.54,.11)).r;
            float z=texture(geology,w*vec3(13.,.61,1.5)+vec3(.18,.54,.11)).r;
            float root=mix(x,z,acrossX);
            grain=mix(grain,root,shoulder*.93);
            float rootFibers=root;
            if(surfaceQuality>=2){
                // Keep the fine octave elongated on the flare too, rather
                // than washing it out with the broad root octave.
                float xf=texture(geology,w*vec3(5.,1.5,44.)+vec3(.69,.12,.39)).r;
                float zf=texture(geology,w*vec3(44.,1.5,5.)+vec3(.69,.12,.39)).r;
                rootFibers=mix(xf,zf,acrossX);
            }
            fine=mix(fine,rootFibers,shoulder*.88);
        }
        float split=grain+.15*(fine-.5);
        float plate=smoothstep(.27,.72,split);
        float crease=1.-smoothstep(.22,.37,split);
        float edge=smoothstep(.38,.48,split)*(1.-smoothstep(.48,.62,split));
        float resolved=1.-smoothstep(.065,.24,fwidth(split));
        vec3 bark=mix(vec3(.235,.154,.109),vec3(.434,.310,.220),plate);
        float fiberContrast=(fine-.5)*(1.-smoothstep(.08,.29,fwidth(fine)))*(surfaceQuality>=2?1.35:1.);
        bark+=fiberContrast*vec3(.142,.104,.073);
        bark*=1.-crease*resolved*(surfaceQuality>=2?.42:.18);
        bark+=edge*resolved*vec3(.029,.019,.013);
        relief=.64*plate+.23*fiberContrast+.13*edge*resolved;
        if(surfaceQuality>=2)relief+=resolved*(.17*edge-.26*crease);
        // No low-frequency green paste on the root flare. Moss, where wanted,
        // belongs to discrete growth/ground-cover art, not a slope color mask.
        return bark*(1.+bend*.07);
    }
    float drift=texture(geology,p*(1.8/64.0)).r;
    if(layer==9){
        // Deep forest greens, fresh tips, small clusters and fine veins.
        float mass=texture(geology,p*vec3(.76,1.1,.76)/64.0).r;
        float sprays=texture(geology,p*vec3(4.8,6.5,4.8)/64.0+vec3(.1,.48,.23)).r;
        float blades=texture(geology,p*vec3(17.5,22.0,17.5)/64.0).r;
        float veins=surfaceQuality>=2?texture(geology,p*vec3(52.0,61.0,52.0)/64.0).r:blades;
        float value=.25*mass+.50*sprays+.25*blades;
        vec3 deep=vec3(.035,.105,.032),middle=vec3(.13,.28,.060),tip=vec3(.32,.47,.15);
        vec3 pigment=mix(deep,middle,smoothstep(.19,.55,value));
        pigment=mix(pigment,tip,smoothstep(.52,.83,value));
        pigment*=.74+.28*veins+.06*max(0.0,normal.y);
        relief=.20*sprays+.55*blades+.25*veins;
        return pigment;
    }
    vec3 folded=p+vec3(0.18,0.32,-0.13)*(drift-0.5);
    float body=texture(geology,folded*(5.0/64.0)).r;
    float fleck=texture(geology,folded*((surfaceQuality==2?96.0:24.0)/64.0)).r;
    // Standard reuses one fine-band sample for grain and micro relief.
    // High retains the separate medium and sand octaves.
    float sand=surfaceQuality>=3?texture(geology,p*(92.0/64.0)).r:fleck;
    relief=.20*body+.48*fleck+.32*sand;
    // Geological veins follow warped *three-dimensional* strata. The prior
    // cosine of x/y/z painted broad concentric rings on horizontal dirt.
    float bed=0.0;
    vec3 stone=vec3(0.0);
    if(layer==3 || layer==4 || layer==5 || layer==6 || layer==7 || layer==13 || layer==15){
        float strata=texture(geology,vec3(folded.x*0.07+body*4.0,
            folded.y*0.52+drift*1.9,folded.z*0.07+body*3.0)).r;
        bed=smoothstep(0.63,0.77,strata);
        float seam=(1.0-smoothstep(0.34,0.72,abs(body-fleck)))*(0.18+0.43*bed);
        stone=mix(vec3(0.30,0.32,0.33),vec3(0.55,0.55,0.51),0.58*body+0.42*drift);
        stone+=vec3(0.043,0.039,0.032)*seam;
    }
    vec3 pigment=stone;
    if(layer==4 || layer==5 || layer==6 || layer==7 || layer==13){
        float lens=texture(geology,(p*vec3(3.0,7.0,3.5)+vec3(2.3,5.1,1.7)*drift)/64.0).r;
        float ore=smoothstep(0.35,0.71,0.58*lens+0.23*body+0.12*fleck+0.07*bed);
        vec3 mineral=layer==4?vec3(0.65,0.39,0.19):layer==5?vec3(0.64,0.31,0.15):
            layer==6?vec3(0.12,0.14,0.15):layer==7?vec3(0.24,0.26,0.33):vec3(0.83,0.80,0.74);
        pigment=mix(stone,mineral,ore);
    }else if(layer==1 || layer==42){
        vec3 soil=mix(vec3(0.29,0.19,0.125),vec3(0.49,0.34,0.21),body);
        // Cooler hillside greens and small mottled patches, using the existing
        // noise samples rather than extra texture lookups or a new atlas.
        float meadow=smoothstep(.25,.78,drift);
        vec3 turf=mix(vec3(.105,.19,.055),vec3(.36,.43,.16),.65*body+.35*drift);
        turf=mix(turf,turf*vec3(.94,1.07,.91),meadow*.65);
        turf*=.77+.26*fleck+.15*sand;
        if(surfaceQuality>=2)turf*=.88+.20*smoothstep(.28,.74,sand);
        // Grass retreats from nearly vertical banks and exposed cut faces.
        float green=smoothstep(0.26,0.83,normal.y+0.07*(fleck-0.5));
        pigment=mix(soil,turf,green);
        if(layer==42){
            // Irregular worn earth with small gravel and grass intrusions.
            // tex.x is the continuous signed path edge sampled on the roof.
            float irregular=texture(geology,p*vec3(.21,.11,.21)+vec3(.27,.61,.42)).r;
            float edge=tex.x+(irregular-.5)*.55;
            float worn=smoothstep(-.50,.42,edge);
            float grit=texture(geology,p*vec3(1.1,.30,1.1)).r;
            float gravel=smoothstep(.64,.85,grit)*smoothstep(.38,.70,fleck);
            vec3 earth=mix(vec3(.29,.225,.155),vec3(.48,.385,.26),.62*body+.38*fleck);
            earth=mix(earth,vec3(.59,.54,.43),gravel*.60);
            earth*=.87+.24*grit;
            pigment=mix(pigment,earth,worn);
            relief=mix(relief,.45*grit+.35*fleck+.20*sand,worn);
        }
    }else if(layer==2){
        float grain=texture(geology,(p*vec3(11.0,3.1,10.8)+vec3(body*2.7))/64.0).r;
        pigment=mix(vec3(0.31,0.21,0.145),vec3(0.51,0.37,0.25),0.55*body+0.45*grain);
    }
    else if(layer==10)pigment=mix(vec3(0.45,0.28,0.22),vec3(0.64,0.43,0.32),body);
    else if(layer==12)pigment=mix(vec3(0.63,0.53,0.36),vec3(0.82,0.74,0.54),body);
    else if(layer==15)pigment=stone*0.64;
    if(surfaceQuality>=2 && (layer==1||layer==2||layer==42||layer==3||layer==4||layer==5||layer==6||layer==7||layer==13||layer==15)){
        // Reuse the fine sample already acquired for pigment and height.
        // Fade with the actual sample footprint to suppress distant shimmer.
        float resolved=(1.-smoothstep(.045,.19,fwidth(sand)))*
                       (1.-smoothstep(.018,.075,max(length(dFdx(p)),length(dFdy(p)))));
        float grains=(sand-.5)*resolved;
        pigment*=1.+grains*(surfaceQuality==2?.43:.26);
        relief+=grains*(surfaceQuality==2?.42:.24);
    }
    return pigment*(0.82+0.22*fleck+0.17*sand);
}
// Stable world-space microstructure. Frequency changes only by fixed powers
// of four; the fractional zoom blends adjacent bands rather than stretching
// a texture with the camera. CPU phase retains precision at microscopic tiers.
vec3 microstructure(vec3 pigment,out float microHeight,out float microInfluence){
    microHeight=.5;microInfluence=0.;
    if(detailAmount<=0.0)return pigment;
    float distanceFade=1.0-smoothstep(5.0,24.0,length(surface)*detailInvBody);
    vec3 anisotropy=layer==8?vec3(1.0,.125,1.0):vec3(1.0);
    vec3 phase0=layer==8?woodPhase0:detailPhase0;
    vec3 phase1=layer==8?woodPhase1:detailPhase1;
    vec3 q=surface*anisotropy*detailFrequency;
    // Explicit gradients keep the volume mip filter stable near transitions.
    vec3 dx=dFdx(surface)*anisotropy*detailFrequency;
    vec3 dy=dFdy(surface)*anisotropy*detailFrequency;
    if(distanceFade<=0.0)return pigment;
    float coarse=textureGrad(geology,q+phase0,dx,dy).r;
    float fine=textureGrad(geology,q*4.0+phase1,dx*4.0,dy*4.0).r;
    float grain=mix(coarse,fine,detailBlend);
    microHeight=grain;
    microInfluence=detailAmount*distanceFade;
    float contrast=layer==1 || layer==9?.72:layer==8?.87:1.0;
    float amount=detailAmount*distanceFade*contrast;
    // At human size the shaped cracks own bark color. Preserve finer
    // world-phase detail on scaled-down inspection, not macro stipple.
    if(layer==8)amount*=mix(.28,1.,smoothstep(5.,24.,detailInvBody));
    float relief=(grain-.5)*1.10;
    vec3 shade=vec3(relief*.95,relief,relief*1.05);
    if(layer==1 || layer==9)shade+=vec3(.06,.12,-.035)*(grain-.5);
    return max(vec3(0.0),pigment*(vec3(1.0)+amount*shade));
}
// Meter-space mineral chips and vegetation. Two independently displaced
// granular bands instead of screen-space noise; their mip and shape masks
// fade out as they pass Nyquist. The existing microstructure owns zoom.
vec4 groundGrit(vec3 p,vec3 grainAxis){
    vec3 q=p*grainAxis;
    vec3 dx=dFdx(surface)*grainAxis,dy=dFdy(surface)*grainAxis;
    float footprint=max(length(dx),length(dy));
    float visible=1.-smoothstep(.011,.043,footprint);
    vec3 coarseQ=q*.43;
    float coarse=textureGrad(geology,coarseQ+vec3(.24,.72,.39),dx*.43,dy*.43).r;
    float fine=textureGrad(geology,q+vec3(.63,.19,.48),dx,dy).r;
    float spark=textureGrad(geology,q*2.12+vec3(.15,.47,.86),dx*2.12,dy*2.12).r;
    return vec4(coarse,fine,spark,visible);
}
// Screen-space derivatives create relief without extra collision geometry.
// Derivative fade keeps the grain stable as the player walks away.
vec3 materialNormal(vec3 p,vec3 normal,float height,float strength){
    // Scale derivatives to PLAYER units. Fixed world-space determinant
    // thresholds made the relief disappear around microscopic tiers 5-8.
    vec3 relative=p*detailInvBody;
    vec3 dx=dFdx(relative),dy=dFdy(relative);
    vec3 a=cross(dy,normal),b=cross(normal,dx);
    float det=dot(dx,a);
    float footprint=max(length(dx),length(dy));
    if(abs(det)<1e-12)return )GLSL") +
    std::string(R"GLSL(normal;
    vec3 gradient=sign(det)*(dFdx(height)*a+dFdy(height)*b);
    float fade=1.0-smoothstep(.028,.22,footprint);
    vec3 slope=strength*fade*gradient/max(abs(det),1e-12);
    slope*=min(1.,.65/max(length(slope),1e-6));
    return normalize(normal-slope*.75);
}

// These wave vectors are uploaded with a modulo-2pi eye offset. Working
// in camera-relative coordinates retains ripples far from the world origin.
// The octave has bounded slope (rather than height) so shrinking cannot
// grow the normals without limit. Derivatives suppress unsampled bands.
vec2 capillarySlope(float frequency,vec2 phase,vec2 dx,vec2 dy){
    vec2 k0=vec2(6.1,3.7)*frequency,k1=vec2(-3.9,7.2)*frequency;
    vec2 fx=vec2(dot(dx,k0),dot(dx,k1)),fy=vec2(dot(dy,k0),dot(dy,k1));
    vec2 fade=1.-smoothstep(vec2(.45),vec2(2.25),max(abs(fx),abs(fy)));
    vec2 slopes=cos(vec2(dot(surface.xz,k0),dot(surface.xz,k1))+phase)*fade;
    // Constant directions (k0 and k1 share a positive scalar frequency).
    return vec2(.855004,.518622)*slopes.x*.105+vec2(-.476283,.879291)*slopes.y*.075;
}
// Sequential perpendicular shears sculpt an aperiodic-looking patchwork
// without folding the domain. Transform the pixel footprint after each
// octave, then transform the final slope back by the chain rule.
void oceanShear(inout vec2 p,inout mat2 J,vec2 dx,vec2 dy,vec2 k,float phase,float amplitude){
    float footprint=max(abs(dot(k,J*dx)),abs(dot(k,J*dy)));
    float retain=1.-smoothstep(.38,1.90,footprint);
    vec2 sideways=vec2(-k.y,k.x)*(amplitude/length(k));
    float t=dot(k,p)+phase;
    p+=sideways*(sin(t)*retain);
    J=(mat2(1.)+outerProduct(sideways,k)*(cos(t)*retain))*J;
}
vec2 oceanChop(vec2 p,vec2 dx,vec2 dy,out vec4 crest,out vec2 micro){
    mat2 J=mat2(1.);
    oceanShear(p,J,dx,dy,vec2(.36,.19),oceanCurlPhase.x,2.12);
    oceanShear(p,J,dx,dy,vec2(-.31,.57),oceanCurlPhase.y,1.36);
    oceanShear(p,J,dx,dy,vec2(.79,-.49),oceanCurlPhase.z,.58);
    vec2 fx=J*dx,fy=J*dy;
    // Directions step by about 180/phi degrees with staggered bearings,
    // and wave-number magnitude grows by phi^0.60 rather than doubling.
    const vec4 kx=vec4(.9550,-.9899,-.7464,2.3169),kz=vec4(.3288,.9151,-1.6372,-.6322);
    const vec2 sx=vec2(-.6656,-3.0657),sz=vec2(3.1356,-2.9844);
    vec4 window=1.-smoothstep(vec4(.43),vec4(2.14),max(abs(kx*fx.x+kz*fx.y),abs(kx*fy.x+kz*fy.y)));
    vec2 fineWindow=1.-smoothstep(vec2(.42),vec2(2.13),max(abs(sx*fx.x+sz*fx.y),abs(sx*fy.x+sz*fy.y)));
    vec4 phase=kx*p.x+kz*p.y+oceanChopPhase;
    vec2 fine=sx*p.x+sz*p.y+oceanFinePhase;
    crest=sin(phase)*window;
    micro=sin(fine)*fineWindow;
    vec4 harmonicWindow=1.-smoothstep(vec4(.43),vec4(2.14),2.*max(abs(kx*fx.x+kz*fx.y),abs(kx*fy.x+kz*fy.y)));
    vec4 coarseSlope=cos(phase)*window*vec4(.055,.063,.058,.038)
        +cos(2.*phase+.37)*harmonicWindow*vec4(.012,.009,.014,.007);
    // Physically motivated shorter capillary bands, attached to the same
    // continuously wrapped world phases. Filter each harmonic independently
    // before adding slope: no camera-relative shimmer or distant grain.
    vec2 footprint=max(abs(sx*fx.x+sz*fx.y),abs(sx*fy.x+sz*fy.y));
    vec2 cap2=1.-smoothstep(vec2(.42),vec2(2.13),2.*footprint);
    vec2 cap3=1.-smoothstep(vec2(.42),vec2(2.13),3.*footprint);
    vec2 fineSlope=cos(fine)*fineWindow*vec2(.044,.037)
        +cos(2.*fine+vec2(.41,-.28))*cap2*vec2(.052,.043)
        +cos(3.*fine+vec2(.83,.17))*cap3*vec2(.026,.021);
    vec2 slope=transpose(J)*vec2(
        dot(coarseSlope,vec4(.94552,-.73428,-.41482,.96473))+dot(fineSlope,vec2(-.20765,-.71654)),
        dot(coarseSlope,vec4(.32557,.67885,-.90991,-.26323))+dot(fineSlope,vec2(.97820,-.69755)));
    return slope/(1.+2.25*dot(slope,slope));
}
vec3 underwaterColumn(vec3 radiance,float path){
    vec3 extinction=waterExtinction;
    vec3 scattered=sky;
    if(stratifiedWater){
        float a=max(0.,coastOptics.y),b=max(0.,coastOptics.y-surface.y);
        float depth=(smoothstep(.55,7.5,a)+4.*smoothstep(.55,7.5,.5*(a+b))+smoothstep(.55,7.5,b))/6.;
        extinction=mix(vec3(.198,.080,.055),vec3(.285,.159,.104),depth);
        float deeper=clamp(depth-smoothstep(.55,7.5,a),-.7,.7);
        scattered=mix(sky,max(vec3(.004,.010,.023),sky*vec3(.35,.27,.70)),max(0.,deeper));
        scattered+=vec3(.011,.044,.041)*max(0.,-deeper)*ambient;
    }
    vec3 transmission=exp2(-path*extinction);
    // Blend to identical clear-color radiance before the finite render
    // horizon; distant geometry cannot leave a hard edge against the medium.
    return mix(mix(scattered,radiance,transmission),sky,smoothstep(fog*.80,fog,path));
}
vec3 waterColor(vec3 geometry,vec3 eye,vec2 dx,vec2 dy){
    vec3 N=geometry;
    vec4 crest=vec4(0.);vec2 micro=vec2(0.);
    bool organic=organicOcean && abs(geometry.y)>.65;
    if(abs(geometry.y)>.65){
        vec2 slope;
        if(organic){
            slope=oceanChop(surface.xz,dx,dy,crest,micro);
        }else{
            vec3 phases=vec3(dot(surface.xz,vec2(.67,.39)),
                dot(surface.xz,vec2(-1.37,1.75)),dot(surface.xz,vec2(5.7,2.8)))
                +waterEyePhase;
            vec3 fx=vec3(dot(dx,vec2(.67,.39)),dot(dx,vec2(-1.37,1.75)),dot(dx,vec2(5.7,2.8)));
            vec3 fy=vec3(dot(dy,vec2(.67,.39)),dot(dy,vec2(-1.37,1.75)),dot(dy,vec2(5.7,2.8)));
            // Remove wave bands that cannot be sampled at the current pixel scale.
            vec3 filtered=1.-smoothstep(vec3(.45),vec3(2.25),max(abs(fx),abs(fy)));
            vec3 slopes=cos(phases)*filtered*vec3(.10,.035,.009);
            slope=vec2(dot(slopes,vec3(.67,-1.37,5.7)),dot(slopes,vec3(.39,1.75,2.8)));
        }
        if(rippleAmount>0.){
            vec2 ripples=capillarySlope(rippleFrequency,rippleEyePhase.xy,dx,dy);
            if(rippleBlend>0.)ripples=mix(ripples,
                capillarySlope(rippleFrequency*4.,rippleEyePhase.zw,dx,dy),rippleBlend);
            slope+=ripples*rippleAmount;
        }
        N=normalize(vec3(-slope.x,1.,-slope.y));
    }
    float facing=abs(dot(N,eye));
    float grazing=1.-facing, grazing2=grazing*grazing;
    float fresnel=.0204+.9796*grazing2*grazing2*grazing;
    if(submerged){
        float window=smoothstep(.60,.71,facing);
        vec3 water=mix(vec3(.015,.12,.18),vec3(.26,.51,.55),window)*(.36+.64*ambient);
        // Surface transmission shimmer, not projected caustic geometry.
        return water*(.94+.12*window);
    }
    float reflectionY=abs(reflect(-eye,N).y);
    vec3 skyReflection=mix(sky,sky*vec3(.39,.63,.83),smoothstep(0.,.70,reflectionY));
    if(organic){
        // Give the shallow low-angle reflection a restrained horizon glow,
        // not a mirrored landscape the renderer doesn't actually sample.
        float horizon=(1.-smoothstep(.035,.52,reflectionY))*fresnel;
        skyReflection=mix(skyReflection,sky*vec3(1.12,1.07,1.015),horizon*.70);
    }
    vec3 body=mix(vec3(.009,.058,.087),vec3(.035,.28,.325),clamp(ambient,0.,1.));
    // A broad glint survives low-quality settings; omit the bright lobe at night.
    vec3 halfVector=normalize(eye+normalize(fieldSun)+vec3(1e-6));
    float lit=smoothstep(.02,.27,fieldSun.y)*smoothstep(.32,.65,ambient);
    float glint=pow(max(0.,dot(N,halfVector)),organic?86.:56.)*lit;
    if(tex.y<-120. && geometry.y>.65){
        float bed=clamp((tex.y+128.-.0001)/.9999,0.,1.);
        // Visual hint of confirmed shallow bed, never a claim of transparency.
        if(bed>0.)body=mix(body,vec3(.16,.24,.19)*(.18+.82*ambient),bed*.67);
        if(organic && bed>0.){
            // Faint refracted light on confirmed shallows, not fake depth or
            // an invented terrain reflection. Crossings form moving cells.
            float focus=clamp(.39+dot(crest,vec4(.18,.22,.16,.11))+dot(micro,vec2(.11,.09)),0.,1.);
            focus*=focus;focus*=focus;
            body+=vec3(.105,.132,.095)*focus*bed*lit*(1.-fresnel)*.48;
        }
    }
    vec3 color=mix(body,skyReflection,fresnel)+sunTint*glint*.55;
    if(organic){
        // Broken crested microfacets produce restrained silver lines instead
        // of broad airbrushed bands. The existing Fresnel/solar response
        // supplies the energy; no invented landscape reflection.
        float ridge=smoothstep(.26,.89,crest.x*.34+crest.y*.27+crest.z*.24+crest.w*.15);
        float lace=smoothstep(.12,.83,abs(micro.x*micro.y));
        color+=skyReflection*(.025+.12*ridge)*lace*(.36+.64*fresnel)*lit;
    }
    if(fieldLunar.w>0. && geometry.y>.65){
        // A subdued blue specular path, aligned with the sky moon rather
        // than the hidden sun, follows the same anti-aliased wave normal.
        vec3 lunarHalf=normalize(eye+fieldLunar.xyz+vec3(1e-6));
        float shine=max(0.,dot(N,lunarHalf));
        shine*=shine;shine*=shine;shine*=shine;
        color+=vec3(.12,.20,.34)*fieldLunar.w*shine*shine*(.42+.58*fresnel);
    }
    // The daytime sun dominates; the light loop is reserved for dusk/night.
    if(geometry.y>.65 && ambient<.72 && lightCount>0){
        float dusk=1.-smoothstep(.45,.72,ambient);
        for(int i=0;i<lightCount;i++){
            vec3 delta=lamps[i].xyz-surface;
            float d2=dot(delta,delta);
            float radius2=lamps[i].w<0.?trailRadius*trailRadius:30.303;
            if(delta.y<=0.||d2>=radius2||d2<.0001)continue;
            vec3 L=delta*inversesqrt(d2);
            vec3 H=normalize(L+eye+vec3(1e-6));
            float fall=1.-d2/radius2;
            float power=abs(lamps[i].w)*fall*fall/(1.+.12*d2);
            float spec=max(0.,dot(N,H));spec*=spec;spec*=spec;spec*=spec;
            color+=lampTint[i]*min(power,1.5)*spec*spec*spec*.75*dusk;
        }
    }
    if(tex.y<-120. && tex.x>0. && geometry.y>.65){
        // Only the bank-contact signal produces swash, even on shallow tagged faces.
        // Interpolation fades the effect to the unmodified water on shared
        // edges. No extra draw, texture fetch, or physical sea displacement.
        const vec2 roll=vec2(.67,.39),flecks=vec2(5.7,2.8);
        float bands=dot(surface.xz,roll)+waterEyePhase.x;
        float detail=dot(surface.xz,flecks)+waterEyePhase.z;
        float drift=sin(bands);
        float width=max(abs(dot(dx,flecks)),abs(dot(dy,flecks)));
        float textureFade=1.-smoothstep(.55,1.80,width);
        float scatter=mix(.45,.5+.5*sin(detail+drift*.9),textureFade);
        float shore=clamp(tex.x,0.,1.);
        float swash=smoothstep(.65+.10*drift,.94+.035*drift,shore);
        float viewFade=1.-smoothstep(.07,.32,max(length(dx),length(dy)));
        if(organic){
            // Narrow filigree follows the mapped bank and cross-crest
            // interference; no foam is generated over open/deep faces.
            // Irregular reef-side swash is a filtered, multi-directional
            // envelope, not a single bright crest glued to a voxel edge.
            float pulse=dot(crest,vec4(.31,.24,.22,.13))+dot(micro,vec2(.06,.04));
            float broken=clamp(.48+.19*crest.x*crest.z+.19*crest.y+.12*crest.w+dot(micro,vec2(.15,-.14)),0.,1.);
            float shoreWidth=max(.035,fwidth(shore));
            swash=smoothstep(.46+.057*pulse-shoreWidth,.92+.014*pulse+shoreWidth,shore);
            scatter=clamp(.28+.66*broken+.09*pulse,0.,1.);
            // Optical coverage of the verified shallow sand/bed signal.
            // Fade into the bed without changing opaque geometry, collision,
            // or introducing an unverified scene-color transparency pass.
            float bed=clamp((tex.y+128.-.0001)/.9999,0.,1.);
            float feather=smoothstep(.64,.98,bed)*smoothstep(.35,.94,shore);
            vec3 sand=mix(vec3(.065,.085,.078),vec3(.36,.35,.25),smoothstep(.18,.95,ambient));
            color=mix(color,sand,feather*.78*(1.-.60*fresnel));
            swash*=1.-.64*feather;
        }
        float foam=swash*(.18+.68*smoothstep(.22,.88,scatter))*viewFade;
        vec3 fizz=mix(vec3(.081,.13,.16),vec3(.62,.81,.78),smoothstep(.18,.92,ambient));
        if(organic)fizz=mix(fizz,vec3(.56,.58,.48)*(.20+.80*ambient),.55);
        color=mix(color,fizz,foam*.74);
    }
    return color;
}

)GLSL") +
    std::string(R"GLSL(void main() {
    // The duplicate reversed leaf triangles previously provided exactly this
    // normal. The canopy shell and all other geometry remain single sided.
    vec3 faceNormal=twoSidedLeaf && !gl_FrontFacing?-n:n;
    // Evaluate before material-dependent branching; use the true receiver plane.
    vec3 surfaceDx=dFdx(surface),surfaceDy=dFdy(surface);
    vec3 plane=cross(surfaceDx,surfaceDy);
    vec3 geometricNormal=normalize(faceNormal);
    float planeLength=length(plane);
    if(planeLength>1e-20){plane/=planeLength;geometricNormal=dot(plane,geometricNormal)<0.?-plane:plane;}
#ifdef CLIPPED
    // Classify the solid cell behind the face, including faces on the cut plane.
    vec3 owner=surface-faceNormal*cutOwnerInset;
    bool inside=all(greaterThanEqual(owner,cutLo)) && all(lessThan(owner,cutHi));
    if((cut==1 && inside) || (cut==2 && !inside)) discard;
#endif
    if(surfaceQuality==3&&fractalHostMode!=0&&coastalReceiver>.20&&coastalReceiver<.226){
        vec3 delta=surface-fractalHost.xyz;
        // Decorative host-only metadata and disjoint seed footprints. No
        // terrain/root/player-built material can enter this branch.
        bool selected=coastalReceiver>.21&&all(lessThan(abs(delta),vec3(.63,.95,.63)));
        if(fractalHostMode==2&&!selected)discard;
        if(selected){
            if(fractalHostMode==2 && abs(delta.x)<.23 && abs(delta.z)<.23 &&
               delta.y>-.015 && delta.y<.15)discard;
            vec3 piece=floor(delta*vec3(153.,181.,157.));
            float grain=fract(sin(dot(piece,vec3(12.9898,78.233,39.425)))*43758.5453);
            if(grain<fractalHost.w)discard;
        }
    }
#ifdef LOG_DEPTH
    gl_FragDepth=clamp(log2(max(distanceToEye/depthNear,1.0))*depthNormalization,0.0,1.0);
#endif
    // Trail glass is a dedicated front-facing transparent pass after the
    // opaque world and sky. It never writes depth or covers the wick opaquely.
    if(layer==72){
        float facing=abs(dot(geometricNormal,normalize(-surface)));
        float rim=pow(1.-clamp(facing,0.,1.),3.);
        float fade=1.-smoothstep(26.,40.,distanceToEye);
        vec3 reflection=mix(tint*(.20+.40*ambient),sky*.70+vec3(.13,.095,.064),rim);
        pixel=vec4(reflection,mix(.10,.28,rim)*fade);return;
    }
    if(distanceToEye>=fog){
        vec3 farRay=normalize(surface);
        float scatter=max(0.,dot(farRay,fieldSun));scatter*=scatter;scatter*=scatter;
        vec3 air=submerged?vec3(0.):canopyAir(farRay,45.0)+vec3(.16,.064,.022)*solarTwilight*scatter;
        vec3 farColor=sky+air;
        if(!submerged)farColor=weatherAir(farColor,farRay,fieldWeather.z);
        pixel=vec4(farColor,1);return;
    }
    if(layer==14){ // Material::Water, shared by near, far and clipped terrain
        // Verified internal water faces are artifacts of the voxel fill,
        // not real curtains. Reveal the continuous terrain roof through
        // the original depth-attenuated water column; leave dry-side
        // shoreline and all real/edited boundaries alone.
        if(surfaceQuality>=2 && submerged && tex.y<=-63.5 && tex.y>=-64.5)discard;
        float travel=length(surface);
        vec3 color=waterColor(geometricNormal,-surface/max(travel,.0001),surfaceDx.xz,surfaceDy.xz);
        float fogAmount=smoothstep(fog*.44,fog,distanceToEye);
        if(submerged)color=underwaterColumn(color,travel);
        else{
            vec3 farColor=sky;
            vec3 ray=surface/max(travel,.0001);
            if(fieldWeather.x>0. && fogAmount>0.){
                float scatter=pow(max(0.,dot(ray,fieldSun)),4.);
                farColor+=canopyAir(ray,45.)+vec3(.16,.064,.022)*solarTwilight*scatter;
            }
            color=weatherAir(mix(color,farColor,fogAmount),ray,mix(travel,fieldWeather.z,fogAmount));
        }
        pixel=vec4(color,1.);
        return;
    }
    if(layer==74){pixel=vec4(tint*(.80+.20*ambient),1.);return;}
    if(layer==75){
        float radial=length(tex-.5)*2.;
        float coverage=(1.-smoothstep(.16,.99,radial))*(1.-smoothstep(.72,1.,radial));
        pixel=vec4(tint*(.40+.48*ambient),coverage*clamp(emissive,0.,1.)*.44);
        return;
    }
    // Dedicated first-person artwork materials. Only the rifle uses these
    // layers; they do not alter the world atlas or the environmental shaders.
    if(layer==48){
        float rim=pow(1.-abs(dot(normalize(faceNormal),normalize(-surface))),3.);
        pixel=vec4(mix(tint*.40,sky*.36+vec3(.03,.05,.05),rim),.075+.16*rim);return;
    }
    if((layer>=45 && layer<=47) || (layer>=49 && layer<=52)){
        if(layer==52){pixel=vec4(tint*1.35,1.0);return;}
        if(layer==46){pixel=vec4(tint*(1.25+1.25*emissive),1.0);return;}
        vec3 N=normalize(faceNormal),V=normalize(-surface);
        float broad=texture(geology,vec3(tex*.46,.39)).r;
        float grain=texture(geology,vec3(tex*4.7,.71)).r;
        float scratches=texture(geology,vec3(tex*vec2(1.8,12.0),.17)).r;
        float facing=abs(dot(N,V));
        float key=.35+.48*max(0.,dot(N,normalize(fieldSun)))+.17*max(N.y,0.);
        float wear=smoothstep(.64,.91,scratches)*.11;
        vec3 base=tint*(.73+.31*broad+.15*grain);
        if(layer==45){
            // Roughness varies with the brushed grain. A resolved highlight
            // runs along each chamfer; grazing reflection stays bounded.
            float rough=mix(.42,.69,smoothstep(.20,.80,grain));
            float fresnel=.16+.84*pow(1.-facing,5.);
            float sheen=fresnel*(.12+.65*pow(max(0.,dot(N,normalize(V+fieldSun))),2./(rough*rough)-1.));
            float streak=(scratches-.5)*(1.-smoothstep(.07,.30,fwidth(scratches)));
            base=base*(.40+key*1.05)+vec3(.67,.72,.78)*(sheen+wear*.45+streak*.045)*(.4+.6*ambient);
        }else if(layer==47){
            base*=.55+.65*key+.12*grain;
            base+=vec3(.032,.023,.016)*smoothstep(.48,.85,scratches);
        }else if(layer==49){
            // Technical woven textile: mip-friendly alternating diagonal yarns.
            vec2 uv=tex*115.0;
            float filterWidth=max(length(dFdx(uv)),length(dFdy(uv)));
            float braid=sin((uv.x+uv.y)*6.283185)*sin((uv.x-uv.y)*6.283185);
            braid*=1.-smoothstep(.23,.85,filterWidth);
            base=tint*(.66+.37*key+.18*broad+.14*braid);
            base+=vec3(.035,.04,.052)*pow(1.-facing,3.)*.50;
        }else if(layer==50){
            // Satin black ceramic, not metallic rifle wear. Tight specular
            // response and subtle micrograin articulate each armored panel.
            float spec=pow(max(0.,dot(N,normalize(V+normalize(fieldSun)))),32.);
            base=tint*(.44+.80*key+.15*grain)+vec3(.12,.14,.19)*(spec*.46+pow(1.-facing,3.)*.28);
        }else{
            // Flexible grip pads and finger articulation bellows.
            base=tint*(.64+.45*key+.25*grain)+vec3(.022,.025,.033)*pow(1.-facing,3.);
        }
        // Keep the artwork legible under its own accent lights, but respond
        // to the surrounding day/night lighting and nearby trail lanterns.
        vec3 illumination=vec3(.40+.60*ambient);
        for(int i=0;i<lightCount;++i){
            vec3 delta=lamps[i].xyz-surface;float d2=dot(delta,delta);
            if(lamps[i].w<0.0){
                float a=max(0.,1.-d2/(trailRadius*trailRadius));
                illumination+=vec3(1.,.67,.32)*(-lamps[i].w)*a*a*.40;
            }else if(d2<30.303)illumination+=vec3(1.,.79,.49)*lamps[i].w*(1.-d2*.033)/(1.+d2*.4)*.45;
        }
        pixel=vec4(base*illumination,1.0);return;
    }
    if(layer==67){
        // Continuous animated portal interior with coherent coordinates.
        vec2 p=tex;float r=length(p),a=atan(p.y,p.x);float t=effectTime;
        float warp=texture(geology,vec3(p*1.8,t*.035)).r;
        float foggy=texture(geology,vec3(p*3.4+vec2(.08,-.12)*t,warp)).r;
        float flow=texture(geology,vec3(p*1.2+vec2(-.031,.023)*t,.32+t*.009)).r;
        float wavy=texture(geology,vec3(p*2.8+vec2(.032,-.040)*t,flow*.35)).r;
        float fil=sin(11.*r-2.*a+t*.75+5.*flow+1.2*sin(a*3.+r*5.));
        float filament=pow(max(0.,fil),5.)*(.25+.75*foggy)*(.45+.55*wavy);
        float cloud=smoothstep(.24,.78,.64*foggy+.36*flow);
        float rim=smoothstep(.72,.99,r);
        float sparks=pow(max(0.,sin(a*19.+t*.7+warp*5.)),28.)*rim;
        vec3 cold=tint*vec3(.74,1.,1.1);
        vec3 rgb=cold*(.055+.25*cloud+.55*filament+rim*.86+sparks*.55)+vec3(.19,.035,.29)*flow*(1.-rim)*(.35+.65*cloud);
        pixel=vec4(mix(rgb,sky,smoothstep(fog*.46,fog,distanceToEye)),1.);return;
    }
    vec3 albedo;
    float materialMicro=.5,groundRoughnessBias=0.;
    // The authored tag, not scale alone, distinguishes miniature masonry
    // from terrain, coast host dissolve, player builds and wind-blown leaves.
    bool fractalSurface=surfaceQuality==3&&!terrainSurface&&
        coastalReceiver>.229&&coastalReceiver<.24;
)GLSL") +
    std::string(R"GLSL(
    bool weatheredHost=surfaceQuality==3&&terrainSurface&&layer==3&&
        coastalReceiver>.21&&coastalReceiver<.226&&tex.y<=-96.&&tex.y>=-97.;
    if(weatheredHost){
        float height=clamp(-96.-tex.y,0.,1.);
        vec3 p=fractalGrainPosition;
        float pixelWorld=max(length(surfaceDx),length(surfaceDy));
        vec3 q=p*2.+vec3(.32,.71,.09);
        float stoneCloud=textureGrad(geology,q,surfaceDx*2.,surfaceDy*2.).r;
        float grit=textureGrad(geology,q*6.+vec3(.57,.18,.48),surfaceDx*12.,surfaceDy*12.).r-.5;
        grit*=1.-smoothstep(.45,1.6,pixelWorld*768.);
        // Inclined bedding, warped by the low frequency mineral field.
        // Integral world periods match the one-metre grain phase wrap.
        // Fractures are world anchored, with integer periodic normals so the
        // existing modulo-metre phase remains continuous. The main normal has
        // a 27-degree tilt (sqrt(6^2+3^2)/13); conjugate faces cut the beds.
        vec3 stripe=vec3(6.,13.,-3.)*6.2831853;
        vec3 jointA=vec3(11.,1.,7.)*6.2831853,jointB=vec3(-7.,2.,13.)*6.2831853;
        float strata=sin(dot(p,stripe)+3.4*stoneCloud+1.2*grit);
        float joint0=sin(dot(p,jointA)+3.7*stoneCloud),joint1=sin(dot(p,jointB)-2.8*stoneCloud);
        float aaJ0=max(.045,max(abs(dot(surfaceDx,jointA)),abs(dot(surfaceDy,jointA))));
        float aaJ1=max(.045,max(abs(dot(surfaceDx,jointB)),abs(dot(surfaceDy,jointB))));
        float crack0=(1.-smoothstep(.045,.080+aaJ0,abs(joint0)))*(1.-smoothstep(.35,1.8,aaJ0));
        float crack1=(1.-smoothstep(.040,.070+aaJ1,abs(joint1)))*(1.-smoothstep(.35,1.8,aaJ1));
        float fractures=max(crack0*.65,crack1*.74)*smoothstep(.26,.63,stoneCloud+grit*.13);
        float blockTone=.54+.28*smoothstep(-.32,.32,joint0)+.18*smoothstep(-.28,.28,joint1);
        float band=(smoothstep(.22,.84,strata)-.5)*(1.-smoothstep(.58,2.7,max(abs(dot(surfaceDx,stripe)),abs(dot(surfaceDy,stripe)))));
        // The rock breaks into overlapping tilted mineral domains, not complete rings.
        float interruption=smoothstep(.24,.64,stoneCloud+.16*joint0-.10*joint1);
        band*=.28+.72*interruption;
        vec3 granite=mix(vec3(.27,.28,.27),vec3(.55,.55,.50),stoneCloud);
        granite*=.82+.32*blockTone+band*.20+grit*.24-fractures*.25;
        float shelter=1.-smoothstep(.38,.93,geometricNormal.y);
        float moss=(1.-smoothstep(.10,.52,height))*smoothstep(.28,.70,stoneCloud+grit*.30+.11*joint1)*(.55+.45*shelter);
        albedo=mix(granite*tint,vec3(.18,.25,.105)*(.65+.62*stoneCloud),moss*.87);
        // A narrow mineral seam with a restrained moving sun reflection.
        // Filter the width itself rather than making a one-pixel glowing line.
        float line=height-.55+(stoneCloud-.5)*.23;
        float aa=max(.002,fwidth(line));
        float continuity=smoothstep(.35,.59,stoneCloud)*smoothstep(-.16,.65,joint0);
        float cut=(1.-smoothstep(.007,.013+aa,abs(line)))*continuity*
            (1.-smoothstep(.012,.041,aa));
        vec3 N=normalize(mix(faceNormal,geometricNormal,.51));
        vec3 H=normalize(fieldSun-surface/max(length(surface),1e-6)+vec3(1e-6));
        float glint=pow(max(0.,dot(N,H)),36.)*max(0.,dot(N,fieldSun))*ambient;
        albedo*=1.-cut*.29;
        albedo+=vec3(.19,.17,.12)*cut*glint;
        faceNormal=materialNormal(surface,N,stoneCloud*.43+band*.21+blockTone*.18+grit*.12-fractures*.15,.010);
    }else if(fractalSurface){
        bool stone=layer==3,wood=layer==8,brine=layer==13,amber=layer==18,marker=layer==28;
        vec3 q=fractalGrainPosition;
        vec3 axis=wood?vec3(3.,1.,3.):marker?vec3(2.,1.,2.):vec3(1.);
        vec3 dx=surfaceDx*axis,dy=surfaceDy*axis;
        q*=axis;
        float pixelWidth=max(length(dx),length(dy));
        // These world-fixed octaves share the same 64^3 mipmapped volume.
        // Isotropic finest grain has 704 texels/m (~1.42 mm); finer bands
        // contribute only as their texels become resolvable, never hard-switch.
        float broad=textureGrad(geology,q+vec3(.54,.33,.81),dx,dy).r-.5;
        float body=textureGrad(geology,q*3.+vec3(.17,.64,.28),dx*3.,dy*3.).r-.5;
        float fine=textureGrad(geology,q*11.+vec3(.37,.21,.53),dx*11.,dy*11.).r-.5;
        broad*=1.-smoothstep(.5,1.55,pixelWidth*64.);
        body*=1.-smoothstep(.5,1.55,pixelWidth*192.);
        fine*=1.-smoothstep(.5,1.55,pixelWidth*704.);
        // The 1.46mm player still resolves surface structure much finer
        // than one body height at contact. Two extra sub-mm octaves fade by
        // footprint, so no crawl/alias is introduced at parent or macro size.
        float minute=textureGrad(geology,q*89.+vec3(.21,.03,.77),dx*89.,dy*89.).r-.5;
        float dust=textureGrad(geology,q*353.+vec3(.67,.33,.15),dx*353.,dy*353.).r-.5;
        minute*=1.-smoothstep(.5,1.55,pixelWidth*5696.);
        dust*=1.-smoothstep(.5,1.55,pixelWidth*22592.);
        float relief=broad*.43+body*.27+fine*.15+minute*.10+dust*.05;
        float strength=.0052;
        albedo=tint;
        if(stone){
            float quartzFleck=smoothstep(.13,.29,body+fine*.44);
            albedo*=vec3(.64,.66,.67)*(1.+broad*.36+body*.24+fine*.14);
            albedo+=vec3(.080,.066,.042)*quartzFleck;
        }else if(brine){
            float deposit=smoothstep(.03,.24,broad+.68*body);
            albedo*=mix(vec3(.31,.49,.48),vec3(.60,.85,.75),deposit);
            albedo*=1.+fine*.13;
            strength=.0025;
        }else if(amber){
            albedo*=vec3(.81,.59,.31)*(1.+.40*broad+.22*body+.10*fine);
            strength=.0028;
        }else if(marker){
            float fleck=smoothstep(.12,.28,body+fine*.35);
            albedo*=vec3(.55,.67,.76)*(1.+.26*broad+.18*body);
            albedo+=vec3(.073,.081,.071)*fleck;
        }else if(wood){
            albedo*=vec3(.61,.52,.40)*(1.+.54*broad+.35*body+.16*fine);
        }else{
            albedo*=.83+.29*broad+.18*body+.09*fine;
            strength=.003;
        }
        albedo*=1.+minute*.28+dust*.15;
        // Preserve small angular highlights on mineral flecks without large
        // feature-scale plastic gloss.
        if(stone||brine||marker)albedo+=vec3(.055,.063,.060)*
            smoothstep(.09,.22,minute+dust*.55);
        vec3 viewRay=-surface/max(length(surface),1e-8);
        float grazing=1.-clamp(abs(dot(geometricNormal,viewRay)),0.,1.);
        // Optical edge lift for brine glass/amber; granite has a dry edge.
        // No fake transparent layer, geometry, bevel or extra depth pass.
        float edge=grazing*grazing*grazing;
        albedo+=edge*(brine?vec3(.10,.17,.14):amber?vec3(.16,.075,.022):
                       marker?vec3(.036,.055,.067):vec3(.021,.024,.026))*
                       (.48+.52*ambient);
        faceNormal=materialNormal(surface,normalize(faceNormal),relief,strength);
        if(coastalReceiver>.236){
            // Authored box UVs now locate each real face edge, rather than
            // an arbitrary texture repeat. Tiny eased bevel/edge occlusion
            // remains physically sized and filtered at both scale tiers.
            vec2 uv=clamp(tex,vec2(0.),vec2(1.));
            vec2 edgeUV=min(uv,1.-uv);
            float d=min(edgeUV.x,edgeUV.y);
            float footprint=max(length(dFdx(uv)),length(dFdy(uv)));
            float aa=min(footprint,.035);
            float ao=1.-smoothstep(.004-aa,.045+aa,d);
            float ridge=smoothstep(.006-aa,.020+aa,d)*(1.-smoothstep(.023-aa,.052+aa,d));
            albedo*=1.-.16*ao+.10*ridge;
            float faceMetres=clamp(max(length(surfaceDx),length(surfaceDy))/max(footprint,1e-7),1e-5,.5);
            faceNormal=materialNormal(surface,normalize(faceNormal),smoothstep(0.,.050,d),faceMetres*.018);
        }
    }
    else if(terrainSurface && ((layer>=1 && layer<=13 && layer!=11) || layer==15 || layer==42)){
        float relief,microHeight,microInfluence;
        albedo=microstructure(groundColor(terrainPosition,normalize(faceNormal),relief),
                             microHeight,microInfluence);
        // The same zoom-stable grain already sampled for albedo also gives
        // Standard/High modes visible small-scale surface relief.
        if(surfaceQuality>0){
            float microBlend=smoothstep(4.,64.,detailInvBody)*
                             clamp(microInfluence,0.,1.)*.70;
            relief=mix(relief,microHeight,microBlend);
        }
        // Reuse pigment samples for normal relief rather than duplicate bark fetches.
        if(surfaceQuality==3 && layer!=8){
            // At full size, preserve the existing geological fine texture.
            // At very small sizes, reuse camera-relative microHeight rather
            // than sampling a nearly constant metre-scale geology volume.
            float grit=microHeight;
            if(detailInvBody<64.){
                vec3 axis=vec3(2.5);
                vec3 q=terrainPosition*axis;
                vec3 qx=dFdx(surface)*axis,qy=dFdy(surface)*axis;
                float macroGrain=textureGrad(geology,q+vec3(.19,.37,.67),qx,qy).r;
                grit=mix(macroGrain,microHeight,
                         smoothstep(4.,64.,detailInvBody));
            }
            float footprint=max(length(dFdx(surface)*detailInvBody),
                                length(dFdy(surface)*detailInvBody));
            float fade=1.-smoothstep(.025,.12,footprint);
            albedo*=1.+(grit-.5)*.34*fade;
            relief=mix(relief,grit,.22*fade);
        }
)GLSL") +
    std::string(R"GLSL(
        if(surfaceQuality>=2 && (layer==1 || layer==2 || layer==42 ||
           layer==3 || layer==4 || layer==5 || layer==6 || layer==7 || layer==13 || layer==15)){
            float distanceFade=1.-smoothstep(surfaceQuality==2?3.5:7.,surfaceQuality==2?10.:22.,distanceToEye);
            float scaleFade=1.-smoothstep(4.,16.,detailInvBody);
            float mask=distanceFade*scaleFade*(surfaceQuality==2?.58:1.);
            if(mask>0.){
                vec3 p=terrainPosition;
                bool mineral=layer==3||layer==4||layer==5||layer==6||layer==7||layer==13||layer==15;
                float wear=layer==42?smoothstep(-.43,.35,tex.x):0.;
                float turf=(layer==1||layer==42)?(1.-wear)*smoothstep(.40,.81,geometricNormal.y):0.;
                vec4 g=groundGrit(p,mineral?vec3(3.25,2.2,3.65):vec3(2.0,2.5,2.26));
                float reliefFade=mask*g.w;
                float grit=smoothstep(.58,.80,g.y)*smoothstep(.34,.68,g.x);
                float micro=(g.z-.5)*(1.-smoothstep(.04,.27,fwidth(g.z)));
                float dust=(g.x-.5)*.17+(g.y-.5)*.20;
                albedo*=1.+mask*dust;
                if(mineral){
                    float crystal=smoothstep(.66,.87,g.z)*smoothstep(.48,.67,g.x);
                    albedo*=1.+reliefFade*(micro*.24+grit*.26-.11);
                    albedo+=vec3(.19,.19,.17)*crystal*reliefFade*.68;
                    relief+=reliefFade*(.43*(grit-.42)+.29*micro);
                    groundRoughnessBias+=reliefFade*(.08-.21*crystal);
                }else{
                    // Flatten worn dirt without leveling the actual roof.
                    // Foot traffic compacts the shoulders of wheel tracks.
                    float flecks=grit*smoothstep(.34,.63,g.z);
                    float rut=layer==42?(.38+.55*g.x)*(1.-smoothstep(.12,.44,abs(tex.x-.79+(g.x-.5)*.32))):0.;
                    float wet=layer==42?smoothstep(.47,.69,g.x)*
                        (1.-smoothstep(.18,.67,abs(tex.x+.04))):0.;
                    float earth=(1.-turf)*reliefFade;
                    vec3 chipTint=mix(vec3(.41,.34,.27),vec3(.64,.58,.47),g.x);
                    albedo=mix(albedo,chipTint,flecks*earth*.47);
                    albedo*=1.-mask*(.14*rut+.24*wet)*(1.-turf*.38);
                    float clover=smoothstep(.57,.77,g.x)*smoothstep(.40,.66,g.y);
                    float velvet=smoothstep(.29,.70,g.z);
                    albedo=mix(albedo,albedo*vec3(.79,1.16,.69)+vec3(.009,.016,.003),
                        turf*reliefFade*clover*.70);
                    relief+=earth*(.52*(flecks-.10)+.19*micro-.14*rut-.10*wet)
                        +turf*reliefFade*(.30*clover+.21*velvet-.22);
                    groundRoughnessBias+=mask*(.08*flecks-.22*wet-.06*rut+.08*turf*clover);
                }
            }
        }
        if(surfaceQuality>0){
            float strength=layer==8?.028:layer==9?.018:layer==1?.016:.025;
            faceNormal=materialNormal(surface,normalize(faceNormal),relief,strength*(surfaceQuality==3?1.45:1.));
        }
        materialMicro=relief;
    }
    else if(layer==38 || layer==39){
        float patina=texture(northSkin,tex*0.38,lodBias).r;
        if(layer==38)albedo=vec3(0.72,0.75,0.80)*mix(0.58,1.13,patina)*tint;
        else {
            float sinew=texture(northSkin,tex*vec2(0.053,0.31),lodBias).r;
            // Witness skin is ashen and mottled, unlike North's metal.
            albedo=vec3(.76,.75,.70)*mix(.43,1.24,patina*sinew)*skinTint;
        }
    }else if(layer==58 || layer==59 || layer==65 || layer==68){
        albedo=tint;
    }else if(layer>=69 && layer<=71){
        // Original procedural city materials reuse the existing geology map:
        // no external textures, new allocations or per-frame texture uploads.
        vec2 uv=tex;
        float footprint=max(length(dFdx(uv)),length(dFdy(uv)));
        float broad=texture(geology,vec3(uv*.71,.29)).r;
        float grit=texture(geology,vec3(uv*5.6,.43)).r;
        float fine=surfaceQuality>=2?texture(geology,vec3(uv*19.2,.61)).r:grit;
        float relief=.5;
        if(layer==69){
            // Real cell facing joints: intermittent recessed mortar along
            // weathered contact edges, never a uniform black brick grid.
            float chip=smoothstep(.73,.90,grit);
            vec3 limestone=vec3(.82,.81,.78);
            vec2 cellEdge=min(fract(uv),1.-fract(uv));
            float contact=min(cellEdge.x,cellEdge.y);
            float thickness=.012+.035*broad+.012*(grit-.5);
            float recess=(1.-smoothstep(thickness,thickness+.035,contact))*
                (.29+.71*smoothstep(.28,.73,broad+.19*grit));
            recess*=1.-smoothstep(.08,.32,footprint);
            albedo=tint*limestone*(.74+.28*broad+.11*grit+.07*fine);
            albedo*=1.-.045*chip;
            albedo=mix(albedo,albedo*vec3(.44,.48,.49),recess*.77);
            relief=.32+.40*grit+.28*fine-.42*recess;
        }else if(layer==70){
            // Long oak grain, knots and naturally dark saw-cut edges.
            float sweep=uv.x*3.8+.35*sin(uv.y*4.4+broad*2.8);
            float rings=.5+.5*cos(sweep*18.0+grit*5.5);
            float knot=smoothstep(.78,.93,broad)*.18;
            float cut=1.-smoothstep(.025,.075,min(fract(uv.x*2.3),
                                                  1.-fract(uv.x*2.3)));
            albedo=tint*vec3(1.06,.94,.78)*(.57+.31*broad+.17*rings+.11*fine);
            albedo*=1.-.20*cut-.16*knot;
            relief=.26+.40*rings+.34*grit;
        }else{
            // Fitted slate shingles with staggered joints and light weathering.
            vec2 tile=uv*vec2(1.75,2.85);
            tile.x+=mod(floor(tile.y),2.)*.5;
            vec2 edge=min(fract(tile),1.-fract(tile));
            float grout=1.-smoothstep(.015,.075,min(edge.x,edge.y));
            float id=fract(sin(dot(floor(tile),vec2(223.6,163.9)))*39487.16);
            float scratch=.5+.5*sin((uv.x+grit*.035)*92.);
            albedo=tint*vec3(.71,.78,.85)*(.75+.23*broad+.09*fine+.05*scratch);
            albedo*=mix(.77,1.12,id);
            albedo=mix(albedo,albedo*.32,grout*.88);
            if(surfaceQuality>=2)albedo+=vec3(.02,.045,.028)*smoothstep(.75,.95,broad);
            relief=(.3+.40*grit+.30*fine)*(1.-.65*grout);
        }
        if(surfaceQuality>=2 && footprint<.38)
            faceNormal=materialNormal(surface,normalize(faceNormal),relief,.005);
    }else if(layer==73){
        vec3 p=vec3(tex,tex.x*.31-tex.y*.19);
        float fleck=texture(geology,p*5.1+vec3(.21,.17,.62)).r;
        float ridge=texture(geology,p*vec3(3.1,14.2,4.7)).r;
        albedo=skinTint*(.60+.29*fleck+.22*ridge);
        float grazing=pow(1.-abs(dot(normalize(faceNormal),normalize(-surface))),3.);
        albedo+=vec3(.10,.17,.22)*grazing*.32;
    }else if(layer>=53 && layer<=57){
        // Character-local procedural materials. Unlike the first-person rifle,
        // these use normal world lighting, including the canopy and lanterns.
        vec3 p=vec3(tex,tex.x*.31-tex.y*.19);
        float grain=texture(geology,p*1.7+vec3(.14,.31,.52)).r;
        float fine=texture(geology,p*9.5+vec3(.39,.11,.27)).r;
        float broad=texture(geology,p*.43).r;
        albedo=tint*(.76+.34*broad+.10*fine);
        if(layer==53){
            float pores=texture(geology,p*32.+vec3(.51,.22,.08)).r;
            float resolved=1.-smoothstep(.018,.062,max(length(dFdx(tex)),length(dFdy(tex))));
            float pit=(1.-smoothstep(.21,.47,pores))*resolved;
            albedo=skinTint*(.72+.26*broad+.14*fine-.19*pit);
            albedo=mix(albedo,albedo*vec3(.87,.74,.68),smoothstep(.57,.82,grain)*.28);
            if(surfaceQuality>=2)faceNormal=materialNormal(surface,normalize(faceNormal),fine*.38+pores*.62,.0017);
        }
        if(layer==54){float strand=texture(geology,p*vec3(19.,1.8,2.)).r;float filaments=.5+.5*sin(tex.x*155.+grain*3.);filaments=mix(filaments,.5,smoothstep(.025,.10,fwidth(tex.x)));albedo=tint*(.53+.29*strand+.17*grain+.16*filaments);}
        if(layer==55){
            float crease=pow(1.-abs(2.*grain-1.),5.);
            albedo=tint*(.52+.40*broad+.20*fine-.14*crease);
        }
        if(layer==56){
            float tarnish=smoothstep(.58,.82,broad)*smoothstep(.34,.66,grain);
            albedo=mix(tint*(.53+.37*grain+.16*fine),tint*.54+vec3(.082,.045,.026),tarnish*.72);
        }
        if(layer==57){float weave=sin(tex.x*430.)*sin(tex.y*330.);weave*=1.-smoothstep(.05,.15,max(length(dFdx(tex)),length(dFdy(tex))));albedo=tint*(.72+.30*broad+.11*weave);}
    }else if(layer>=62 && layer<=68){
        vec3 p=vec3(tex,tex.x*.31-tex.y*.19);
        float coarse=texture(geology,p*.52).r,grain=texture(geology,p*3.2).r,fine)GLSL") +
    std::string(R"GLSL(=texture(geology,p*11.7).r;
        albedo=tint*(.61+.43*coarse+.20*grain+.09*fine);
        if(layer==62){
            float fissure=smoothstep(.76,.90,texture(geology,p*vec3(2.,7.,3.)).r);
            albedo*=1.-.52*fissure;
            if(surfaceQuality>=2){
                float grain2=texture(northSkin,tex*.68,lodBias).r;
                float relief=grain*.54+fine*.30+grain2*.16;
                albedo*=.88+.24*grain2;
                faceNormal=materialNormal(surface,normalize(faceNormal),relief,.009);
            }
        }
        if(layer==64){float thread=sin(tex.x*550.)*sin(tex.y*410.);thread*=1.-smoothstep(.05,.18,max(length(dFdx(tex)),length(dFdy(tex))));albedo*=.79+.19*grain+.09*thread;}
        if(layer==66)albedo*=.85+.30*coarse;
    }else if(layer==60){
        vec3 p=vec3(tex,tex.x*.31-tex.y*.19);
        float broad=texture(geology,p*.83).r;
        float hair=texture(geology,p*vec3(24.,4.,6.)).r;
        float fine=texture(geology,p*vec3(41.,11.,8.)).r;
        float lod=smoothstep(.012,.055,max(length(dFdx(tex)),length(dFdy(tex))));
        albedo=skinTint*(.77+.28*broad+.26*mix(hair,.5,lod)+.10*mix(fine,.5,lod));
    }else if(layer==61){
        float mottled=texture(geology,vec3(tex,tex.x*.31)*9.).r;
        albedo=tint*(.62+.51*mottled);
    }else if(layer==44){
        vec3 uvw=vec3(tex*vec2(1.6,.85),.37);
        float worn=texture(geology,uvw*.53).r;
        float nap=texture(geology,uvw*vec3(2.7,.24,1)).r;
        albedo=skinTint*(.58+.30*worn+.23*nap);
    }else if(layer==43){
        // Smooth interpolation keeps the iris from becoming a polygon mosaic.
        albedo=skinTint;
    }else if(layer==40 || layer==41){
        // Independent bone material, sampled in head-local coordinates.
        // Mipmapped volume noise gives dry mineral grain instead of sinew.
        if(layer==40){
            vec3 p=vec3(tex,tex.x*.31-tex.y*.19);
            float weather=texture(geology,p*.30+vec3(.17,.38,.51)).r;
            float grain=texture(geology,p*1.30+vec3(.36,.10,.29)).r;
            float pores=texture(geology,p*5.8+vec3(.08,.63,.32)).r;
            float pit=1.0-smoothstep(.19,.44,pores);
            float dirt=smoothstep(.52,.80,weather)*.46;
            vec3 bone=skinTint*(.57+.55*weather+.24*grain-.14*pit);
            albedo=mix(bone,bone*vec3(.54,.48,.40),dirt);
            // Very shallow relief, using derivatives and existing mipmaps.
            // This modulates diffuse lighting, not vertex silhouette or gloss.
            vec3 normal=normalize(faceNormal);
            vec3 dx=dFdx(surface),dy=dFdy(surface);
            vec3 a=cross(dy,normal),b=cross(normal,dx);
            float det=dot(dx,a);
            float uvStep=max(length(dFdx(tex)),length(dFdy(tex)));
            float worldStep=max(length(dx),length(dy));
            float unitScale=worldStep/max(uvStep,1e-6);
            float micrograin=surfaceQuality>=2?texture(geology,p*16.0+vec3(.31,.11,.43)).r:pores;
            float height=grain*.54+pores*.34+micrograin*.12;
            albedo*=1.-.095*(1.-smoothstep(.19,.42,micrograin))*(1.-smoothstep(.003,.015,uvStep));
            if(abs(det)>1e-14){
                vec3 gradient=sign(det)*(dFdx(height)*a+dFdy(height)*b);
                vec3 slope=.0030*unitScale*gradient/max(abs(det),1e-14);
                slope*=min(1.,.48/max(length(slope),1e-6));
                vec3 relief=normalize(normal-slope);
                faceNormal=normalize(mix(normal,relief,.85*(1.0-smoothstep(.006,.025,uvStep))));
            }
        }else albedo=tint*vec3(.95,.90,.83);
    }else albedo=texture(materials,vec3(tex,float(layer)),lodBias).rgb*tint;
    if(terrainSurface && (layer==9 || (layer==8 && coastalReceiver>.25)))albedo*=tint;
    // Sand is reused only as a dry blade pigment in the two-sided foliage
    // draw. Ordinary sandy terrain must retain its own original color.
    if(terrainSurface && twoSidedLeaf && layer==12)
        albedo*=tint*vec3(.60,.58,.50);
    if(cellGrid>0.0 && !terrainSurface) {
        vec2 uv=fract(tex);
        vec2 range=min(uv,1-uv);
        float distanceToEdge=min(range.x,range.y);
        float sharpness=1.0-clamp(max(fwidth(tex.x),fwidth(tex.y))*1.2,0.0,1.0);
        albedo*=1.0-cellGrid*sharpness*(1-smoothstep(0.005,0.055,distanceToEdge));
    }
    float depth=coastOptics.y-surface.y;
    bool coast=coastOptics.x>.5 && coastalReceiver>.25 && layer!=8 && layer!=9;
    if(coast && depth>=-.35 && depth<=.25){
        float damp=(1.-smoothstep(.02,.35,-depth))*(1.-smoothstep(0.,.25,depth));
        albedo*=mix(vec3(1.),vec3(.65,.73,.77),damp*.75);
    }
    vec3 light=sunlight;
    if(layer==40 || layer==43 || fractalSurface){
        vec3 normal=normalize(faceNormal);
        vec3 bounce=mix(vec3(.68,.59,.51),vec3(.80,.88,.98),.5+.5*normal.y);
        light=ambient*(bounce+vec3(.41,.36,.29)*sunTint*max(dot(normal,fieldSun),0.0));
    }
    if(terrainSurface && ((layer>=1 && layer<=13 && layer!=11) || layer==15 || layer==42)){
        vec3 normal=normalize(faceNormal);
        vec3 sun=fieldSun;
        float diffuse=max(dot(normal,sun),0.0);
        vec3 bounce=mix(vec3(.68,.59,.51),vec3(.80,.88,.98),.5+.5*normal.y);
        light=ambient*(bounce+vec3(.41,.36,.29)*sunTint*diffuse);
        if(layer==9)light+=ambient*vec3(.12,.17,.055)*max(dot(-normal,sun),0.0);
    }
    float directLight=1.0;
    if(canopyActive){
        vec3 receiver=geometricNormal;
        if(ultraRootReceiver && terrainSurface && layer==8 && coastalReceiver<.125){
            // PCF receives the actual shadow map, but individual plane
            // slopes jump across triangles on the gently rounded timber.
            // Use a bounded part of the shared pre-relief vertex slope at
            // the rising collar only, not on the bole or authored parts.
            vec3 smoothNormal=normalize(n);
            float collar=smoothstep(.055,.42,smoothNormal.y)*(1.-smoothstep(.72,.96,smoothNormal.y));
            float aligned=smoothstep(.58,.88,dot(geometricNormal,smoothNormal));
            receiver=normalize(mix(receiver,smoothNormal,.52*collar*aligned));
        }
        float direct=canopySun(surface,receiver);
        directLight=mix(1.0,direct,shadowWeight);
        // Retain cool sky bounce in shadow; warm direct light only through
        // openings. Local lamps and the torch are added afterwards.
        light*=mix(vec3(1.0),mix(vec3(.25,.32,.38),vec3(1.04,1.00,.93),direct),shadowWeight);
    }
    bool sap=layer==13&&!terrainSurface&&abs(coastalReceiver-.2275390625)<.0001;
    bool leafScatter=surfaceQuality>=2&&terrainSurface&&twoSidedLeaf&&(layer==9||layer==12);
    bool amberScatter=surfaceQuality>=2&&!terrainSurface&&(sap||(layer==18&&coastalReceiver>.229&&coastalReceiver<.240));
    bool thinScatter=leafScatter||amberScatter;
    vec3 scatterView=-surface/max(length(surface),1.e-8);
    vec3 scatterNormal=geometricNormal;
    float opticalDepth=mix(amberScatter?.88:.59,amberScatter?.26:.13,clamp(dot(albedo,vec3(.30,.59,.11)),0.,1.));
    if(leafScatter&&coastalReceiver>.25)opticalDepth*=.28;
    vec3 scatterTint=amberScatter?vec3(1.35,.58,.12):layer==12?vec3(.85,.55,.20):vec3(1.08,1.18,.34);
    float scatterNV=dot(scatterNormal,scatterView);
    if(leafScatter && !submerged){
        float response=thinMaterialScatter(dot(scatterNormal,fieldSun),scatterNV,dot(scatterView,fieldSun),opticalDepth);
        light+=scatterTint*sunTint*response*2.25*ambient*mix(.22,1.,directLight)*smoothstep(.015,.22,fieldSun.y);
    }
    // Preserve the inexpensive earlier leaf path for the low quality tier.
    // Ultra's marked thin leaf cards transmit a little warm green light
    // toward the observer. No alpha blend; sky holes are actual geometry.
    if(!leafScatter && layer==9 && twoSidedLeaf && coastalReceiver>.25 && fieldSun.y>.03 && !submerged){
        float back=max(0.,dot(-geometricNormal,fieldSun));
        float toward=max(0.,dot(normalize(surface),fieldSun));
        float transmit=back*mix(.38,1.,toward)*mix(.34,1.,directLight)*smoothstep(.03,.22,fieldSun.y);
        light+=vec3(.31,.41,.08)*transmit*ambient;
    }
    if(fieldLunar.w>0. && !submerged && terrainSurface){
        // Use the same moon direction as the sky. Keep solar shadow maps and
        // daytime lighting unchanged; this is soft unshadowed night bounce.
        float lunarFacing=max(0.,dot(geometricNormal,fieldLunar.xyz));
        light+=vec3(.14,.22,.36)*fieldLunar.w*(.18+.82*lunarFacing);
    }
    if(coast && submerged && depth>0. && depth<8. && fieldSun.y>.06){
        // Camera-relative projection of the same world-anchored surface
        // waves. Derivatives attenuate bands beyond the pixel footprint.
        vec2 tilt=fieldSun.xz*(.55/max(.25,fieldSun.y));
        vec2 p=surface.xz+depth*tilt;
        vec2 dx=surfaceDx.xz-surfaceDx.y*tilt,dy=surfaceDy.xz-surfaceDy.y*tilt;
        const vec2 a=vec2(4.1,2.7),b=vec2(-3.6,4.9);
        vec2 extent=max(abs(vec2(dot(dx,a),dot(dx,b))),abs(vec2(dot(dy,a),dot(dy,b))));
        vec2 fade=1.-smoothstep(vec2(.45),vec2(2.25),extent);
        vec2 wave=cos(vec2(dot(p,a),dot(p,b))+causticEyePhase);
        float crest=clamp(.5+.25*dot(fade,wave),0.,1.);
        if(organicOcean){
            vec4 crossing;vec2 fine;
            oceanChop(p,dx,dy,crossing,fine);
            crest=clamp(.46+dot(crossing,vec4(.17,.20,.18,.13))+dot(fine,vec2(.11,.09)),0.,1.);
        }
        float focus=crest*crest;focus*=focus;
        if(organicOcean)focus=mix(focus,pow(smoothstep(.29,.88,crest),2.4),.76);
        float gain=(1.-smoothstep(0.,8.,depth))*smoothstep(.06,.40,fieldSun.y);
        gain*=max(0.,dot(geometricNormal,fieldSun))*ambient*directLight;
        light+=vec3(.49,.72,.64)*focus*gain*.82;
    }
    bool footMaterial=layer==1 || layer==2 || layer==3 || layer==42 || layer==12;
    // Local geometric contact, not screen AO. Two small world-space bounds
    // restrict it to ground next to a supported stem or post. Max, not sum,
    // avoids over-darkening where multiple exposed root samples overlap.
    if(groundContactCount>0 && terrainSurface && footMaterial &&
       geometricNormal.y>.22 && distanceToEye<14.){
        float contact=0.;
        for(int i=0;i<groundContactCount;++i){
            vec3 d=surface-groundContacts[i].xyz;
            float radius=groundContacts[i].w;
            float radial=dot(d.xz,d.xz)/(radius*radius);
            if(radial>=1. || abs(d.y)>.45)continue;
            float shape=(1.-smoothstep(.16,1.,radial))*(1.-smoothstep(.10,.45,abs(d.y)));
            contact=max(contact,shape);
        }
        albedo*=1.-.22*contact*smoothstep(.22,.62,geometricNormal.y);
    }
    bool castMetal=layer==19 || layer==29 || layer==35; // Iron, Steel, BrassTexture
    bool vegetation=layer==1 || layer==9;
    bool groundGloss=terrainSurface&&(vegetation || layer==2 || layer==42 ||
        (surfaceQuality==3&&layer==3&&groundRoughnessBias!=0.));
    bool materialGloss=surfaceQuality==3&&!submerged&&distanceToEye<26.&&(castMetal||groundGloss);
    vec3 glossNormal=materialGloss?normalize(faceNormal):vec3(0.);
    vec3 glossLampRay=vec3(0.),glossLampColor=vec3(0.);
    float glossLampPower=0.;
    for(int i=0;i<lightCount;i++) {
        vec3 delta=lamps[i].xyz-surface;
        float d2=dot(delta,delta),power=0.;
        // Use identical diffuse and sheen falloff on the actual light slots.
        if(lamps[i].w<0.0){
            if(d2>=trailRadius*trailRadius)continue;
            float fall=1.0-d2/(trailRadius*trailRadius);
            float facing=.48+.52*max(0.0,dot(normalize(faceNormal),delta/max(sqrt(d2),.001)));
            power=(-lamps[i].w)*fall*fall;
            light+=lampTint[i]*(-lamps[i].w)*fall*fall*facing;
        }else if(d2<30.303){
            power=lamps[i].w*(1.0-d2*0.033)/(1.0+d2*0.4);
            light+=lampTint[i]*lamps[i].w*(1.0-d2*0.033)/(1.0+d2*0.4);
        }
        if(thinScatter&&power>0.&&d2>1.e-16){
            vec3 L=delta*inversesqrt(d2);
            light+=scatterTint*lampTint[i]*min(power,2.5)*thinMaterialScatter(dot(scatterNormal,L),scatterNV,dot(scatterView,L),opticalDepth);
        }
        // Only the strongest front-side lamp gets a sheen evaluation.
        if(materialGloss && power>glossLampPower && d2>.0001 && dot(glossNormal,delta)>0.){
            glossLampPower=power;glossLampRay=delta*inversesqrt(d2);glossLampColor=lampTint[i];
        }
    }
    if(fractalSurface||sap)for(int i=0;i<rootheartSapCount;++i){
        vec3 d=rootheartSap[i].xyz-surface;
        float fall=max(0.,1.-dot(d,d)/rootheartSap[i].w);
        if(fall>0.){
            float facing=.25+.75*max(dot(normalize(faceNormal),d/max(length(d),.00015)),0.);
            light+=vec3(1.03,.49,.13)*(.78*fall*fall*facing);
            if(amberScatter&&dot(d,d)>1.e-16){
                vec3 L=d/length(d);
                light+=scatterTint*vec3(1.03,.49,.13)*2.15*fall*fall*thinMaterialScatter(dot(scatterNormal,L),scatterNV,dot(scatterView,L),opticalDepth);
            }
        }
    }
    if(fractalLight.w>0.){
        vec3 delta=fractalLight.xyz-surface;float d2=dot(delta,delta);
        float r2=fractalLight.w*fractalLight.w;
        if(d2<r2){
            float fall=1.-d2/r2;
            float facing=.28+.72*max(0.,dot(normalize(faceNormal),delta/max(sqrt(d2),.0001)));
            light+=vec3(.28,.83,.76)*fall*fall*facing*.85;
        }
    }
)GLSL") +
    std::string(R"GLSL(    if((fractalSurface||amberScatter)&&fractalCrackStrength>0.){
        for(int i=0;i<2;i++){
            vec3 delta=fractalCracks[i].xyz-surface;
            float radius=fractalCracks[i].w;
            if(radius<=0. || delta.y<=0.)continue;
            // Two roof openings project oblique feathered slit pools. Bound
            // the depth and penumbra in host metres, not camera distance.
            vec2 drift=delta.xz-vec2(.27,-.18)*delta.y;
            float lateral=length(drift)/radius;
            float reach=1.-smoothstep(radius*.85,radius*2.5,delta.y);
            float dapple=1.-smoothstep(.14,.85,lateral);
            float facing=.18+.82*max(0.,dot(normalize(faceNormal),normalize(delta)));
            light+=vec3(1.,.84,.57)*fractalCrackStrength*dapple*dapple*reach*facing;
            if(amberScatter){
                vec3 L=normalize(delta);
                light+=scatterTint*vec3(1.,.84,.57)*fractalCrackStrength*1.6*dapple*dapple*reach*thinMaterialScatter(dot(scatterNormal,L),scatterNV,dot(scatterView,L),opticalDepth);
            }
        }
    }
    for(int i=0;i<gateLightCount;i++){
        vec3 delta=gateLights[i]-surface;float d2=dot(delta,delta);
        if(d2<30.){float fall=1.-d2/30.;float facing=.32+.68*max(0.,dot(normalize(faceNormal),delta/max(sqrt(d2),.001)));
            light+=vec3(.13,.65,.81)*fall*fall*facing*(1.0+.09*sin(effectTime*2.1));}
    }
    float microWeight=0.0;
    if(microBeam && beamReach>0.0){
        // Normalize by reach before measuring distance: the smallest chambers
        // must not inherit a fixed world-unit lower bound. Sample derivatives
        // outside the per-fragment range cutoff so the terminal band is stable.
        vec3 scaled=surface/beamReach;
        float radius=length(scaled);
        vec3 ray=scaled/max(radius,1e-5);
        float alignment=dot(ray,beamDirection);
        float pixelWidth=clamp(.5*fwidth(alignment),0.0,.018);
        float edge=smoothstep(.78-pixelWidth,.975+pixelWidth,alignment);
        float tail=1.0-smoothstep(.46,1.0,radius);
        microWeight=edge*tail*(1.0-.30*min(radius*radius,1.0));
        light+=vec3(1.18,1.08,0.90)*microWeight*(0.24+0.76*max(dot(faceNormal,-ray),0.0));
    }else if(beamReach>0.0){
        float d2=dot(surface,surface);
        if(d2<beamReach*beamReach && d2>1e-16){
            vec3 ray=surface*inversesqrt(d2);
            float edge=smoothstep(0.84,0.965,dot(ray,beamDirection));
            float fall=1.0-d2/(beamReach*beamReach);
            light+=vec3(1.18,1.08,0.90)*edge*fall*(0.24+0.76*max(dot(faceNormal,-ray),0.0));
        }
    }
    float haze=smoothstep(fog*0.46,fog,distanceToEye);
    vec3 lit=albedo*max(light,vec3(emissive));
    if(sap){
        // The translucent-looking crystal facets retain their normal
        // lighting, with an amber floor rather than a uniform neon block.
        lit=mix(lit,tint*(.56+.16*max(faceNormal.y,0.)),.66);
    }
    if(layer==43){
        vec3 eyeNormal=normalize(faceNormal),v=normalize(-surface);
        vec3 halfSum=v+fieldSun;
        vec3 halfVector=halfSum/max(length(halfSum),.0001);
        float direct=directLight;
        float glint=pow(max(0.0,dot(halfVector,eyeNormal)),160.0)*ambient*direct*.42;
        if(microBeam){
            glint+=pow(max(0.0,dot(v,eyeNormal)),110.0)*microWeight*.32;
        }else if(beamReach>0.0){
            float d2=dot(surface,surface);
            if(d2>1e-16 && d2<beamReach*beamReach){
                float cone=smoothstep(.84,.965,dot(-v,beamDirection));
                glint+=pow(max(0.0,dot(v,eyeNormal)),110.0)*cone*(1.0-d2/(beamReach*beamReach))*.32;
            }
        }
        lit+=vec3(.80,.78,.66)*glint;
    }
    if(layer==73){
        vec3 N=normalize(faceNormal),V=normalize(-surface),H=normalize(V+fieldSun);
        float fresnel=.08+.92*pow(1.-abs(dot(N,V)),5.);
        float shine=pow(max(0.,dot(N,H)),32.)*ambient*directLight;
        lit+=vec3(.34,.51,.63)*fresnel*(.15+.80*shine);
    }
    if(layer==53 || layer==54 || layer==56 || layer==59){
        vec3 N=normalize(faceNormal),V=normalize(-surface),H=normalize(V+fieldSun);
        float shine=pow(max(0.,dot(N,H)),layer==59?65.:layer==56?22.:layer==53?32.:13.);
        float direct=directLight;
        lit+=vec3(1.,.72,.42)*shine*ambient*direct*(layer==56?.40:layer==59?.15:layer==53?.055:.085);
    }
    if(layer==56){
        // Bronze edge highlights respond to the actual nearby lamps as well
        // as the sun, without making the armor itself an emissive surface.
        vec3 N=normalize(faceNormal),V=normalize(-surface);
        float rim=pow(1.-abs(dot(N,V)),3.);
        lit+=albedo*rim*ambient*.12;
        for(int i=0;i<lightCount;i++){
           )GLSL") +
    std::string(R"GLSL( vec3 delta=lamps[i].xyz-surface;float d2=dot(delta,delta);
            if(d2<.0001 || d2>trailRadius*trailRadius)continue;
            vec3 H=normalize(V+delta/sqrt(d2));float spec=pow(max(dot(N,H),0.),26.);
            float power=lamps[i].w<0.?-lamps[i].w*pow(max(0.,1.-d2/(trailRadius*trailRadius)),2.):max(0.,lamps[i].w)/(1.+d2*.4);
            lit+=vec3(.70,.43,.20)*spec*power*.18;
        }
    }
    if(layer==60 || layer==61){
        vec3 N=normalize(faceNormal),V=normalize(-surface);
        vec3 H=normalize(V+fieldSun);
        float direct=directLight;
        float highlight=pow(max(dot(N,H),0.),layer==61?32.:7.);
        lit+=vec3(.74,.51,.35)*highlight*ambient*direct*(layer==61?.16:.035);
    }
    if(layer==63 || layer==66){
        vec3 N=normalize(faceNormal),V=normalize(-surface),H=normalize(V+fieldSun);
        lit+=vec3(.55,.42,.28)*pow(max(dot(N,H),0.),28.)*ambient*.15;
    }
    if(materialGloss){
        vec3 V=-surface*inversesqrt(max(dot(surface,surface),1e-8));
        // Dampness comes only from the admitted coastal receiver mask.
        float damp=coast?smoothstep(-.35,-.06,depth)*(1.-smoothstep(.0,.07,depth)):0.;
        float micro=castMetal?clamp(dot(albedo,vec3(.30,.59,.11)),0.,1.):clamp(materialMicro,0.,1.);
        float rough=castMetal?mix(.69,.46,micro):
            vegetation?mix(.73,.55,micro):mix(.87,.68,micro);
        if(groundRoughnessBias!=0.)rough=clamp(rough+groundRoughnessBias,.38,.96);
        rough*=1.-.23*damp;
        float p=clamp(2./(rough*rough)-2.,2.5,36.);
        float grazing=1.-max(0.,dot(glossNormal,V));
        float g2=grazing*grazing;
        float f0=castMetal?.23:vegetation?.034:.045;
        float fresnel=f0+(1.-f0)*g2*g2*grazing;
        vec3 halfSun=V+fieldSun;
        halfSun*=inversesqrt(max(dot(halfSun,halfSun),1e-8));
        float ndl=max(0.,dot(glossNormal,fieldSun));
        float sun=pow(max(dot(glossNormal,halfSun),0.),p)*ndl*directLight*materialDaylight;
        vec3 reflectTint=castMetal?mix(vec3(.83,.88,.95),albedo,.35):vec3(.88,.95,.87);
        vec3 sheen=sunTint*sun;
        if(glossLampPower>0.){
            vec3 halfLamp=V+glossLampRay;
            halfLamp*=inversesqrt(max(dot(halfLamp,halfLamp),1e-8));
            float lamp=pow(max(dot(glossNormal,halfLamp),0.),p)*max(0.,dot(glossNormal,glossLampRay));
            sheen+=glossLampColor*(lamp*min(glossLampPower,2.5));
        }
        lit+=reflectTint*min(vec3(.19),sheen*fresnel*(castMetal?.76:.57));
    }
    // Existing rough response for the remaining materials.
    if(surfaceQuality==3 && !materialGloss && (terrainSurface || layer==40 || layer==62 || layer==66)){
        vec3 N=normalize(faceNormal),V=normalize(-surface),L=normalize(fieldSun);
        vec3 H=normalize(V+L+vec3(1e-6));
        float rough=layer==40?.64:layer==8?.82:layer==9?.76:layer==66?.83:.91;
        float nh=max(0.,dot(N,H)),nv=max(.04,dot(N,V)),nl=max(0.,dot(N,L));
        float a2=pow(rough,4.0),d=nh*nh*(a2-1.)+1.;
        float distribution=a2/(3.14159*d*d),k=(rough+1.)*(rough+1.)*.125;
        float visibility=(nv/(nv*(1.-k)+k))*(nl/(nl*(1.-k)+k));
        float fresnel=.035+.965*pow(1.-clamp(dot(V,H),0.,1.),5.);
        float spec=min(.16,distribution*visibility*fresnel/max(4.*nv*nl,.04));
        lit+=vec3(1.,.88,.70)*spec*nl*ambient*directLight*.72;
    }
    if(!leafScatter && surfaceQuality==3 && terrainSurface && layer==9){
        // Grass blades and canopy leaves keep their existing thin-surface
        // transmission in addition to the bounded cuticle sheen.
        vec3 V=-surface*inversesqrt(max(dot(surface,surface),1e-8));
        lit+=albedo*vec3(.58,.78,.19)*pow(max(0.,dot(-V,normalize(fieldSun))),3.)*ambient*directLight*.28;
    }
    if(layer==65)lit=max(lit,tint*(.70+.20*sin(effectTime*2.3+tex.y*4.)));
    if(layer==68)lit=max(lit,tint*(1.05+.30*sin(effectTime*1.8+tex.x*3.)));
    if(layer==58)lit=max(lit,tint*1.15);
    // Compress washed-out diffuse highlights while leaving emissive materials bright.
    float peak=max(lit.r,max(lit.g,lit.b));
    vec3 graded=lit*(vec3(1.06,1.04,1.025)-0.08*min(lit,1.0));
    if(emissive<.8 && layer!=58 && layer!=65 && layer!=68)
        graded/=1.+.40*max(0.,peak-.80);
    vec3 airSky=sky;
    if(!submerged && solarTwilight>0. && haze>0.){
        float forwardScatter=max(0.,dot(normalize(surface),fieldSun));
        forwardScatter*=forwardScatter;forwardScatter*=forwardScatter;
        airSky+=vec3(.16,.064,.022)*solarTwilight*forwardScatter;
    }
    vec3 color=mix(graded,airSky,haze);
    if(submerged){
        color=underwaterColumn(graded,length(surface));
    }else if(canopyActive){
        float travel=length(surface);
        vec3 air=canopyAir(surface/max(travel,.001),travel);
        color+=air;
    }
    if(!submerged && fieldWeather.x>0.){
        float travel=length(surface);
        color=weatherAir(color,surface/max(travel,.001),mix(travel,fieldWeather.z,haze));
    }
    float clothAlpha=1.;
    if(layer==44&&abs(coastalReceiver-.245)<.003){
        float edge=1.-tex.y;
        // Drape and sleeve silhouettes use continuous coverage rather than
        // pixel-sized hard cutouts. Opaque fiber body retains normal lighting.
        float width=clamp(max(fwidth(tex.y)*1.3,.055),.055,.18);
        clothAlpha=smoothstep(0.,width,edge);
    }
    pixel=vec4(color,clothAlpha);
}
)GLSL");
const char* fieldFragment=fieldFragmentStorage.c_str();
constexpr const char* skyVertex=R"GLSL(#version 330 core
out vec2 screen;
void main(){
    screen=vec2(gl_VertexID==1?3.0:-1.0,gl_VertexID==2?3.0:-1.0);
    gl_Position=vec4(screen,1.0,1.0);
}
)GLSL";
constexpr const char* postFragment=R"GLSL(#version 330 core
in vec2 screen;
out vec4 pixel;
uniform sampler2D scene,sceneDepth;
uniform vec2 texel;
uniform int aa,bloom,occlusion,logDepth,hdr,bloomQuality;
uniform float exposure,bloomThreshold;
uniform float bloomIntensity,bloomSpread,aoStrength,aoScale;
uniform float saturationScale,contrastScale,gammaScale,warmShift,framePhase;
uniform int sharpenMode,grainMode,vignetteMode,dofMode,debandMode,toneMode;
uniform vec2 outputTexel;
uniform float nearPlane,farPlane,aspect,fov;
float depthAt(vec2 uv){
    float z=texture(sceneDepth,uv).r;
    if(z>=1.)return farPlane;
    return logDepth!=0?nearPlane*exp2(z*log2(farPlane/nearPlane)):
        nearPlane/(1.-z+z*(nearPlane/farPlane));
}
vec3 viewPoint(vec2 uv,float z){return vec3((uv*2.-1.)*vec2(aspect,1.)*z/fov,z);}
vec2 depthCenter(vec2 uv){return (floor(uv/texel)+.5)*texel;}
vec3 depthPoint(vec2 uv){uv=clamp(depthCenter(uv),texel*.5,1.-texel*.5);return viewPoint(uv,depthAt(uv));}
float ambientOcclusion(vec2 uv){
    uv=clamp(depthCenter(uv),texel*.5,1.-texel*.5);
    float z=depthAt(uv);
    if(z>=farPlane*.98)return 0.;
    vec3 p=viewPoint(uv,z);
    // One-sided gradients on the real depth texel grid, avoiding derivatives
    // across silhouettes and repeated depth values at non-native resolution.
    vec3 left=p-depthPoint(uv-vec2(texel.x,0.)),right=depthPoint(uv+vec2(texel.x,0.))-p;
    vec3 down=p-depthPoint(uv-vec2(0.,texel.y)),up=depthPoint(uv+vec2(0.,texel.y))-p;
    vec3 dx=abs(left.z)<abs(right.z)?left:right,dy=abs(down.z)<abs(up.z)?down:up;
    if(abs(dx.z)>z*.12 || abs(dy.z)>z*.12)return 0.;
    vec3 crossNormal=cross(dy,dx);float normalLength=length(crossNormal);
    if(normalLength<1e-20)return 0.;
    vec3 normal=crossNormal/normalLength;
    float radius=clamp(z*.035,nearPlane*4.,max(nearPlane*4.,1.6*max(nearPlane/.025,.001)));
    vec2 extent=vec2(fov/aspect,fov)*radius/(2.*z)*aoScale;
    extent=clamp(extent,texel*2.,texel*24.);
    float sum=0.;int count=occlusion==1?4:occlusion==2?8:occlusion==3?12:24;
    float precisionStep=logDepth!=0?z*log(farPlane/nearPlane)*2e-7:z*z/nearPlane*2e-7;
    for(int i=0;i<24;++i){
        if(i>=count)break;
        float a=float(i)*2.39996323;
        vec2 q=uv+vec2(cos(a),sin(a))*extent*sqrt((float(i)+.65)/float(count));
        if(any(lessThan(q,texel*.5)) || any(greaterThan(q,1.-texel*.5)))continue;
        vec3 delta=depthPoint(q)-p;
        float d=length(delta);
        if(d<radius*1.6 && d>max(radius*.025,precisionStep)){
            float height=dot(normal,delta)-precisionStep;
            sum+=max(0.,height/d-.14)*(1.-smoothstep(radius*.25,radius*1.6,d));
        }
    }
    return clamp(sum/float(count)*1.55,0.,.30);
}
float luma(vec3 c){return dot(c,vec3(.299,.587,.114));}
vec3 bright(vec3 c){return c*smoothstep(bloomThreshold,bloomThreshold+.34,max(c.r,max(c.g,c.b)));}
void main(){
    vec2 uv=screen*.5+.5;
    vec3 center=texture(scene,uv).rgb;
    vec3 result=center;
    // Four stratified samples cover the destination pixel at supersampled
    // resolutions. Default native resolution is untouched.
    bool supersampled=outputTexel.x>texel.x*1.01 && outputTexel.y>texel.y*1.01;
    if(supersampled){
        vec2 d=outputTexel*.25;
        result=.25*(texture(scene,uv+vec2(d.x,d.y)).rgb+texture(scene,uv+vec2(-d.x,d.y)).rgb+
            texture(scene,uv+vec2(d.x,-d.y)).rgb+texture(scene,uv-d).rgb);
    }
    // Edge-aware spatial sharpening for the OpenGL resolution scaler.
    // This is NOT NVIDIA DLSS: no neural inference or motion-history inputs.
    if(outputTexel.x<texel.x*.999){
        vec3 n=texture(scene,uv+vec2(0.,texel.y)).rgb;
        vec3 s=texture(scene,uv-vec2(0.,texel.y)).rgb;
        vec3 e=texture(scene,uv+vec2(texel.x,0.)).rgb;
        vec3 w=texture(scene,uv-vec2(texel.x,0.)).rgb;
        vec3 average=(n+s+e+w)*.25;
        float gradient=max(max(abs(luma(e)-luma(w)),abs(luma(n)-luma(s))),.0001);
        float contrast=clamp((gradient-.015)*5.,0.,1.);
        vec3 lo=min(min(n,s),min(e,w));lo=min(lo,center);
        vec3 hi=max(max(n,s),max(e,w));hi=max(hi,center);
        result=clamp(center+(center-average)*(.22*contrast),lo,hi);
    }
    if(aa==1 || aa==5){
        vec3 nw=texture(scene,uv+texel*vec2(-1,1)).rgb;
        vec3 ne=texture(scene,uv+texel*vec2(1,1)).rgb;
        vec3 sw=texture(scene,uv+texel*vec2(-1,-1)).rgb;
        vec3 se=texture(scene,uv+texel*vec2(1,-1)).rgb;
        float a=luma(nw),b=luma(ne),c=luma(sw),d=luma(se),m=luma(center);
        float low=min(m,min(min(a,b),min(c,d))),high=max(m,max(max(a,b),max(c,d)));
        if(high-low>max(.020,high*.10)){
            vec2 direction=vec2(-((a+b)-(c+d)),(a+c)-(b+d));
            float reduce=max((a+b+c+d)*.03125,.0078125);
            direction=clamp(direction/(min(abs(direction.x),abs(direction.y))+reduce),vec2(-6),vec2(6))*texel;
            vec3 inner=.5*(texture(scene,uv-direction/6.0).rgb+texture(scene,uv+direction/6.0).rgb);
            // Two fewer dependent texture taps; gently retain the center
            // on shallow edges so fine fabric/leaf detail stays legible.
            float edgeWeight=smoothstep(.020,.16,high-low);
            vec3 filtered=mix(center,inner,mix(.45,.90,edgeWeight));
            // Keep the four-sample reconstruction even if FXAA is enabled
            // (or the requested MSAA target was unavailable).
            result=supersampled?mix(result,filtered,.25):filtered;
        }
    }
    // Bounded focus-plane depth blur. The aim point at screen center remains
    // sharp; optional out-of-focus surroundings sample only 6 directions.
    if(dofMode>0){
        float focus=depthAt(vec2(.5));
        float depth=depthAt(uv);
        if(focus<farPlane*.98 && depth<farPlane*.98){
            float separation=abs(log2(max(depth,nearPlane)/max(focus,nearPlane)));
            float radius=clamp(separation*float(dofMode)*.95,0.,3.2);
            if(radius>.38){
                vec3 sum=result;
                float mass=1.;
                for(int i=0;i<6;i++){
                    float a=float(i)*1.04719755;
                    vec2 offset=vec2(cos(a),sin(a))*outputTexel*radius;
                    vec2 sampleUv=clamp(uv+offset,texel*.5,1.-texel*.5);
                    float sampleDepth=depthAt(sampleUv);
                    if(abs(sampleDepth-depth)>max(depth*.08,nearPlane*5.))continue;
                    sum+=texture(scene,sampleUv).rgb;
                    mass+=1.;
                }
                result=mix(result,sum/mass,clamp(radius/3.2,0.,.72));
            }
        }
    }
    if(sharpenMode>0){
        vec3 n=texture(scene,uv+vec2(0.,texel.y)).rgb;
        vec3 s=texture(scene,uv-vec2(0.,texel.y)).rgb;
        vec3 e=texture(scene,uv+vec2(texel.x,0.)).rgb;
        vec3 w=texture(scene,uv-vec2(texel.x,0.)).rgb;
        vec3 average=(n+s+e+w)*.25;
        vec3 low=min(min(n,s),min(e,w)),high=max(max(n,s),max(e,w));
        result=clamp(result+(result-average)*float(sharpenMode)*.065,low,high);
    }
    if(occlusion>0 && aoStrength>0.)result*=1.-ambientOcclusion(uv)*aoStrength;
    if(bloom>0 && bloomIntensity>0.){
        vec3 glow=vec3(0);float total=0.;
        // Fixed, bounded screen-space glow; no motion history or blur of the scene.
        int directions=bloomQuality==0?4:bloomQuality==1?8:16;
        for(int i=0;i<16;i++){
            if(i>=directions)break;
            float a=float(i)*6.2831853/float(directions);vec2 d=vec2(cos(a),sin(a))*texel*bloomSpread;
            glow+=bright(texture(scene,uv+d*3.0).rgb)*.65;
            glow+=bright(texture(scene,uv+d*8.0).rgb)*.35;
            if(bloomQuality==2){glow+=bright(texture(scene,uv+d*16.0).rgb)*.25;total+=.25;}
            total+=1.;
        }
        result+=glow/total*float(bloom)*.10*bloomIntensity;
    }
    if(hdr!=0){
        // Established filmic map stays exactly unchanged on its default.
        vec3 x=max(result*exposure,vec3(0));
        if(toneMode==0)result=x/(1.+x);
        else if(toneMode==2)result=1.-exp(-x);
        else result=(x*(2.51*x+.03))/(x*(2.43*x+.59)+.14);
    }
    // Color grading only when non-neutral: exact existing imagery remains
    // unchanged after loading a v4 settings file.
    // Preserve non-neutral grading while avoiding identity transforms.
    if(contrastScale!=1.)result=(result-.5)*contrastScale+.5;
    if(saturationScale!=1.)result=mix(vec3(luma(result)),result,saturationScale);
    if(warmShift!=0.)result*=vec3(1.+warmShift,1.0,1.-warmShift);
    if(gammaScale!=1.)result=pow(max(result,vec3(0.)),vec3(1./gammaScale));
    if(vignetteMode>0){
        vec2 centered=uv*2.-1.;
        float edge=smoothstep(.35,1.65,dot(centered,centered));
        result*=1.-edge*float(vignetteMode)*.065;
    }
    if(grainMode>0 || debandMode>0){
        // Film grain changes frame to frame. Debanding uses stable pixel
        // dithering, with lower amplitude, to reduce color banding.
        vec2 pixel= floor(uv/outputTexel);
        float stable=fract(sin(dot(pixel,vec2(12.9898,78.233)))*43758.5453)-.5;
        float moving=fract(sin(dot(pixel+vec2(framePhase*1.37,framePhase*.73),
                                         vec2(39.346,11.135)))*47453.5453)-.5;
        result+=moving*float(grainMode)*.006+stable*float(debandMode)*.0015;
    }
    pixel=vec4(clamp(result,0.,1.),1);
}
)GLSL";
// Keep individual literals well below the MSVC budget as sky art grows.
const std::string skyFragmentStorage = std::string(R"GLSL(#version 330 core
in vec2 screen;
out vec4 pixel;
uniform vec3 forward,right,up,sky;
uniform float aspect,fov;
uniform int mode;
uniform bool dayCycle;
uniform float daylight;
uniform vec3 skySun;
uniform int skyWeatherDetail;
uniform vec4 skyWeatherPhase;
uniform sampler3D geology;
vec3 hash(vec2 p){
    vec3 q=fract(vec3(p.xyx)*vec3(0.1031,0.1030,0.0973));
    q+=dot(q,q.yxz+33.33);
    return fract((q.xxy+q.yzz)*q.zyx);
}
float stars(vec2 coordinate,float frequency,float rarity){
    vec2 site=coordinate*frequency;
    vec3 attributes=hash(floor(site));
    if(attributes.z<rarity)return 0.0;
    vec2 center=0.20+0.60*attributes.xy;
    float d=length(fract(site)-center);
    float feather=clamp(max(fwidth(site.x),fwidth(site.y)),0.018,0.108);
    return (1.0-smoothstep(0.025,0.045+feather,d))*attributes.z;
}
// Two thin, projected strata sample the existing mipmapped 3D noise.
// Integer octave multipliers respect the repeating tile at phase wrapping.
float skyCloudNoise(vec2 uv,float layer){
    return texture(geology,vec3(uv,layer)).r;
}
vec3 weatherSky(vec3 color,vec3 ray,vec3 sun,float day,float facing,out float transmittance){
    transmittance=1.;
    if(skyWeatherDetail==0 || ray.y<=.006)return color;
    const vec3 moonFallback=vec3(-.474,.449,-.757);
    vec3 moon=dayCycle?-sun:moonFallback;
    float horizonFade=smoothstep(.065,.17,ray.y);
    float air=exp(-ray.y*5.);
    float haze=smoothstep(-.11,.13,sun.y)*(1.-smoothstep(.14,.48,sun.y));
    // Cirrus flows faster and is stretched across the wind, above cumulus.
    vec2 high=ray.xz*(.058/max(ray.y,.068))*vec2(.54,1.8)+skyWeatherPhase.zw;
    float highNoise=.78*skyCloudNoise(high,.61)+.22*skyCloudNoise(high*3.,.43);
    float cirrus=smoothstep(.45,.79,highNoise)*horizonFade*.38;
    vec3 nightInk=vec3(.038,.055,.090)+vec3(.11,.14,.22)*pow(max(0.,dot(ray,moon)),12.);
    vec3 highInk=mix(vec3(.73,.81,.90),vec3(.95,.52,.30),haze*(.45+.55*facing));
    float cirrusAlpha=cirrus*(.6+.4*day);
    transmittance=1.-cirrusAlpha;
    color=mix(color,mix(nightInk,highInk,day),cirrusAlpha);
    if(skyWeatherDetail==1)return color;
    // Sample a bounded thickness of cloud, not a single projected sheet.
    // A smooth spherical-shell-like denominator keeps grazing rays finite.
    vec2 p=ray.xz*(.044/sqrt(ray.y*ray.y+.0049));
    vec2 key=mix(moon.xz,sun.xz,smoothstep(.15,.55,day))*.010;
    float transmission=1.;
    vec3 scattered=vec3(0.);
    int layers=skyWeatherDetail>=3?5:3;
    for(int i=0;i<5;++i){
        if(i>=layers)break;
        float t=(float(i)+.5)/float(layers);
        vec2 q=p*mix(.72,1.32,t)+skyWeatherPhase.xy;
        float layer=.15+.18*t;
        float broad=skyCloudNoise(q,layer);
        float folds=skyCloudNoise(q*3.,.33+.10*t);
        float shape=.72*broad+.28*folds;
        if(skyWeatherDetail>=3)shape=.89*shape+.11*skyCloudNoise(q*7.,.70+.12*t);
        float profile=sin(t*3.14159265);
        float density=smoothstep(.42-.12*fieldWeather.w,.65-.09*fieldWeather.w,shape)*profile;
        float ahead=skyCloudNoise(q+key,layer);
        float rim=clamp(.48+(broad-ahead)*2.9,0.,1.);
        float silver=(1.-smoothstep(.48,.69,shape))*pow(facing,5.);
        float body=clamp(.12+.62*rim+.50*silver,0.,1.);
        vec3 lowInk=mix(vec3(.17,.25,.37),vec3(.98,.96,.91),body);
        lowInk=mix(lowInk,vec3(1.,.49,.23)*(.43+.57*body),haze*(.40+.60*facing));
        lowInk=mix(lowInk,vec3(.62,.73,.79),air*.20*(1.-haze));
        lowInk=mix(lowInk,vec3(.39,.48,.57)*(.83+.17*rim),fieldWeather.w*.69);
        vec3 cloudNight=nightInk*(.38+.62*rim);
        float optical=density*horizonFade*(1.10+2.10*fieldWeather.w+.42*air)/float(layers);
        float alpha=1.-exp(-optical);
        scattered+=transmission*alpha*mix(cloudNight,lowInk,day);
        transmission*=1.-alpha;
    }
    transmittance*=transmission;
    // A broad forward lobe and warm silver lining survive gaps between
    // cloud volumes, with no temporal noise or motion blur.
    vec3 shaft=mix(vec3(.09,.13,.20),vec3(.48,.30,.12),haze);
    scattered+=shaft*pow(facing,12.)*(1.-transmission)*transmission*day*.42;
    return color*transmission+scattered;
}
// Seeded piecewise-linear fault instead of the smooth wavy ribbon.
float riftNoise(float y){
    float i=floor(y),f=fract(y);
    return mix(hash(vec2(i,77.)).x,hash(vec2(i+1.,77.)).x,f);
}
float riftEdge(float y){return (riftNoise(y*6.3+14.)-.5)*.36+(riftNoise(y*19.+8.)-.5)*.12+(riftNoise(y*47.+31.)-.5)*.035;}
vec3 planetCrust(vec3 p,vec3 key){
    vec3 q=p+vec3(.23,.41,.12);
    float rock=texture(geology,q*.16).r;
    float ridges=texture(geology,q*.73+vec3(.11,rock*.07,.29)).r;
    float grit=texture(geology,q*2.7).r;
    float coarse=.57*rock+.31*ridges+.12*grit;
    float relief=1.;vec3 n=normalize(p);
    for(int i=0;i<7;++i){
        vec3 h=hash(vec2(float(i)+8.,37.));
        vec3 c=normalize(vec3(h.xy*2.-1.,.38+.70*h.z));
        float radius=.078+.12*h.z;
        float d=length(p-c)/radius;
        if(d<1.3){
            float bowl=1.-smoothstep(.15,.94,d);
            float rim=1.-smoothstep(.035,.22,abs(d-1.));
            relief*=1.-.37*bowl;relief+=.20*rim;
            n=normalize(n+(c-p)*(.42*bowl/radius-.26*rim/radius));
        }
    }
    vec3 normal=normalize(n+vec3((ridges-.5)*.23,(grit-.5)*.15,0.));
    float sun=max(0.,dot(normal,key));
    vec3 stone=mix(vec3(.20,.16,.15),vec3(.64,.42,.30),smoothstep(.23,.77,coarse));
    return stone*(.07+1.10*sun)*relief+vec3(.019,.026,.042)*(1.-sun)+vec3(.22,.11,.045)*pow(1.-max(0.,n.z),4.)*sun;
}
)GLSL")+R"GLSL(void main(){
    vec3 ray=normalize(forward+(screen.x*aspect*right+screen.y*up)/fov);
    float h=clamp(ray.y,0.0,1.0);
    vec3 outputColor=sky;
    float day=dayCycle?daylight:(mode==1?1.0:0.0);
    vec3 solar=dayCycle?skySun:normalize(vec3(.42,.61,.67));
    float sun=max(dot(ray,solar),0.0);
    // Keep the tangent horizon tied to distant terrain fog. Warmth begins
    // just above the meeting line and gradually rolls into the zenith.
    float horizon=smoothstep(0.,.115,h)*(1.-smoothstep(.12,.58,h));
    float sunset=dayCycle?(1.-smoothstep(.06,.47,abs(solar.y))):0.;
    vec3 blueZenith=mix(vec3(.075,.24,.45),vec3(.12,.27,.49),sunset);
    vec3 warmLine=mix(vec3(.46,.61,.70),vec3(.93,.45,.23),sunset*(.24+.76*sun*sun));
    vec3 daySky=mix(mix(sky,blueZenith,smoothstep(0.,.82,h)),warmLine,horizon*(.18+.65*sunset));
    float aerial=solarTwilight*pow(sun,4.0);
    vec3 airVeil=vec3(.16,.064,.022)*aerial;
    daySky+=mix(airVeil,mix(vec3(.23,.14,.03),vec3(.56,.17,.035),solarTwilight)*
        pow(sun,12.0),smoothstep(0.,.12,h));
    daySky+=vec3(1.0,.79,.44)*smoothstep(.9992,.9998,sun)*smoothstep(-.06,.04,solar.y);
    vec3 nightSky=mix(sky,vec3(.004,.011,.032),smoothstep(0.0,.80,h))+airVeil*(1.-smoothstep(0.,.12,h));
    float starVisibility=1.-smoothstep(.095,.48,day);
    if(ray.y>0.0 && day<.999){
        float galactic=abs(dot(ray,normalize(vec3(.56,.55,-.65))));
        float band=1.0-smoothstep(.024,.35,galactic);
        float dust=1.;
        if(skyWeatherDetail>=2 && band>.04){
            float stained=texture(geology,ray*.12+vec3(.26,.37,.51)).r;
            float knots=texture(geology,ray*.42+vec3(.39,.13,.19)).r;
            dust=.35+1.15*smoothstep(.25,.78,.72*stained+.28*knots);
        }
        nightSky+=vec3(.046,.051,.079)*band*band*dust*smoothstep(0.,.19,h)*starVisibility;
        vec2 coordinates=vec2(atan(ray.z,ray.x)/6.283185+.5,asin(ray.y)/3.141593+.5);
        float field=stars(coordinates,270.0,.91)*.62;
        field+=stars(coordinates+vec2(.13,-.04),850.0,.960-band*.021)*(.19+.35*band);
        nightSky+=vec3(.76,.87,1.0)*field*smoothstep(0.0,.14,h)*starVisibility;
        vec3 moon=dayCycle?-solar:vec3(-.474,.449,-.757);
        float proximity=dot(ray,moon);
        float disk=smoothstep(.99910,.99922,proximity);
        float shade=smoothstep(-.009,.006,dot(ray-moon,vec3(-.44,.22,.74)));
        nightSky+=vec3(.12,.16,.24)*pow(max(proximity,0.0),100.0);
        nightSky=mix(nightSky,vec3(.64,.69,.75)*(.28+.72*shade),disk);
    }
    outputColor=mix(nightSky,daySky,day);
    // Independent intersections with two displaced pieces of a sphere.
    // The missing wedge reveals sky and the inclined fault has real depth.
    const vec3 planet=vec3(0.4833,0.4214,-0.7674);
    vec3 celestialDelta=vec3(0.);
    bool celestialHit=false;
    float front=dot(ray,planet);
    if(front>.70 && ray.y>0.){
        vec3 side=normalize(cross(vec3(0,1,0),planet));
        vec3 vertical=cross(planet,side);
        vec2 p=vec2(dot(ray,side),dot(ray,vertical))/(skyWeatherDetail==0?.405:.442*max(front,.01));
        vec3 rockColor=vec3(0.);float closest=-10.;
        const vec3 key=vec3(.81,.44,.38);
        for(int plate=0;plate<2;++plate){
            float signPlate=plate==0?-1.:1.;
            vec3 offset=plate==0?vec3(-.13,.065,.025):vec3(.16,-.095,-.16);
            vec2 q=p-offset.xy;
            float r2=dot(q,q);
            if(r2>=1.)continue;
            float extent=sqrt(1.-r2);
            float boundary=riftEdge(q.y);
            float gap=.085+.055*riftNoise(q.y*4.8+9.);
            float cut=(boundary+signPlate*gap-q.x-.74*q.y)/.52;
            float lo=-extent,hi=extent;
            if(plate==0)hi=min(hi,cut);else lo=max(lo,cut);
            if(hi<=lo || hi+offset.z<=closest)continue;
            vec3 hit=vec3(q,hi);
            bool inner=plate==0 && cut<extent;
            if(inner){
                float slope=(riftEdge(q.y+.002)-riftEdge(q.y-.002))/.004;
                vec3 normal=normalize(vec3(1.,.74-slope,.52));
                float direct=max(0.,dot(normal,key));
                float depth=max(0.,1.-length(hit));
                vec3 strata=hit*vec3(4.1,8.2,3.6);
                float coarse=texture(geology,strata*.28+vec3(.17,.39,.53)).r;
                float grit=texture(geology,strata*.95).r;
                float seam=1.-smoothstep(.022,.070,abs(texture(geology,strata*.66).r-.5));
                float molten=exp(-depth*13.)*(.24+.76*smoothstep(.32,.77,coarse));
                float lava=molten*(.25+.60*seam)+.44*exp(-depth*62.);
                rockColor=mix(vec3(.022,.032,.047),vec3(.16,.12,.09),coarse)*(.32+.30*direct)*(.65+.55*grit);
                rockColor+=vec3(1.,.19,.022)*lava*1.25+vec3(.85,.46,.08)*pow(lava,2.)*.72;
            }else{
                rockColor=planetCrust(hit,key);
                float fault=abs(q.x+.74*q.y+.52*hi-boundary)-gap;
                float lip=exp(-max(0.,fault)*64.);
                float vein=(1.-smoothstep(.012,.045,abs(texture(geology,hit*2.6).r-.5)))*exp(-max(0.,fault)*7.);
                rockColor+=vec3(1.,.23,.035)*(lip*.76+vein*.24);
            }
            closest=hi+offset.z;
        }
        // Depth-ordered convex debris, not tiled diamonds on the sky.
        for(int i=0;i<16;++i){
            vec3 h=hash(vec2(float(i)+14.,72.));
            float direction=i<9?-1.:1.;
            float y=direction*(.38+.99*h.x);
            vec2 center=vec2(-.74*y+riftEdge(y)+(.35+float(i%3)*.12)*(h.y-.5)*2.,y);
            float size=i<4?.075+.055*h.z:.021+.045*h.z;
            if(i<2){center=vec2(i==0?-.94:1.12,i==0?.86:-.28);size=.105+.04*h.z;}
            if(i==2){center=vec2(1.29,.39);size=.066;}
            if(i==3){center=vec2(1.46,.06);size=.047;}
            if(i==4){center=vec2(1.18,-.55);size=.055;}
            if(i==5){center=vec2(1.41,-.38);size=.030;}
            vec2 d=(p-center)/size;
            if(dot(d,d)>2.3)continue;
            float angle=h.y*6.2831853;
            mat2 turn=mat2(cos(angle),sin(angle),-sin(angle),cos(angle));
            vec2 a=turn*d;
            float low=-1.2,high=1.2;vec3 n=vec3(0,0,1);
            for(int j=0;j<10;++j){
                float az=float(j)*2.39996323+h.z*2.;
                float nz=j<5?.43+.11*float(j%3):-.47-.09*float(j%3);
                vec3 plane=vec3(cos(az),sin(az),nz);
                float reach=.72+.20*hash(vec2(float(i),float(j))).x;
                float z=(reach-dot(plane.xy,a))/nz;
                if(nz>0.){if(z<high){high=z;n=normalize(plane);}}
                else low=max(low,z);
            }
            float z=high*size+.23+.22*h.x;
            if(low<high && z>closest){
                vec3 normal=normalize(vec3(transpose(turn)*n.xy,n.z));
                float lit=max(0.,dot(normal,key));
                float grit=texture(geology,vec3(a,high)*.35+h).r;
                float coarse=texture(geology,vec3(a,high)*.13+h*.7).r;
                rockColor=mix(vec3(.041,.046,.059),vec3(.49,.31,.21),lit)*(.54+.30*grit+.37*coarse);
                if(i<4)rockColor+=vec3(.52,.10,.012)*pow(max(0.,-normal.y),4.);
                closest=z;
            }
        }
        if(closest>-9.){
            // Twilight removes the full daylight key from the visible crust.
            // Leave cool reflected light and a restrained warm core signal;
            // keep the actual fault/debris silhouettes and daylight untouched.
            float nightSurface=1.-smoothstep(.09,.58,day);
            float reflected=dot(rockColor,vec3(.2126,.7152,.0722));
            float heat=clamp(rockColor.r-rockColor.g*1.45,0.,.8);
            vec3 nightRock=vec3(.022,.032,.053)+reflected*vec3(.17,.225,.31)+heat*vec3(.16,.033,.005);
            // Preserve illuminated fault heat above the dense tangent air.
            // The contribution is confined to fractured warm material and
            // vanishes at the horizon and at night.
            rockColor+=vec3(.14,.012,.002)*smoothstep(.055,.24,heat)*smoothstep(.30,.52,ray.y)*day;
            vec3 backdrop=outputColor;
            float opacity=mix(.99,skyWeatherDetail==0?.76:mix(.91,.30,fieldWeather.w),day)*smoothstep(0.,.075,ray.y);
            // The split world is distant celestial matter, not a foreground
            // saucer. At a daylight grazing ray, atmospheric path length
            // extinguishes its hard limb; looking high or at twilight still
            // reveals its authored fault and night silhouette.
            if(skyWeatherDetail>=2)opacity*=exp(-3.9*smoothstep(.45,.88,day)*(1.-smoothstep(.12,.37,ray.y)));
            outputColor=mix(outputColor,mix(rockColor,nightRock,nightSurface),opacity);
            celestialDelta=outputColor-backdrop;
            celestialHit=true;
        }
    }
    float skyTransmission;
    outputColor=weatherSky(outputColor,ray,solar,day,sun,skyTransmission);
    if(celestialHit && skyWeatherDetail>0 && day>.50){
        // Clouds and the illuminated overcast layer sit in front of the
        // split world. Extinguish the distant contrast, not the cloud ink:
        // this preserves the base sky, the clear-view geometry and night.
        float daylightScatter=smoothstep(.50,.86,day);
        float opticalDepth=daylightScatter*((1.-skyTransmission)*3.2+
            fieldWeather.w*2.7*smoothstep(.02,.24,h)+.08/max(.18,h));
        outputColor-=celestialDelta*(skyTransmission*(1.-exp(-opticalDepth)));
    }
    if(canopyActive)outputColor+=canopyAir(ray,45.0);
    pixel=vec4(weatherAir(outputColor,ray,fieldWeather.z),1.0);
}
)GLSL";
const char* skyFragment=skyFragmentStorage.c_str();
constexpr const char* hudVertex=R"GLSL(#version 330 core
layout(location=0) in vec2 pos;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 shade;
layout(location=3) in float font;
uniform vec2 size;
out vec2 tex;
out vec4 tint;
out float glyph;
void main(){ gl_Position=vec4(pos.x/size.x*2-1,1-pos.y/size.y*2,0,1); tex=uv;tint=shade;glyph=font; }
)GLSL";
constexpr const char* hudFragment=R"GLSL(#version 330 core
in vec2 tex;
in vec4 tint;
in float glyph;
uniform sampler2D atlas,menuAtlas;
out vec4 pixel;
float noiseAt(vec2 p){
    return fract(sin(dot(p,vec2(42.13,117.73)))*43758.53);
}
float cloud(vec2 p){
    vec2 tile=floor(p),f=fract(p);
    vec2 curve=f*f*(3.0-2.0*f);
    return mix(mix(noiseAt(tile),noiseAt(tile+vec2(1,0)),curve.x),
        mix(noiseAt(tile+vec2(0,1)),noiseAt(tile+1),curve.x),curve.y);
}
void main(){
    if(glyph>2.5){
        vec2 edge=min(tex,1.0-tex);
        float border=smoothstep(0.005,0.12,min(edge.x,edge.y));
        float fibers=cloud(tex*vec2(250,770))*0.025;
        float tone=0.77+border*0.12+cloud(tex*7)*0.075+cloud(tex*19)*0.035+fibers;
        pixel=vec4(tint.rgb*tone,tint.a);
        return;
    }
    float coverage=glyph>1.5?texture(menuAtlas,tex).r:glyph>0.5?texture(atlas,tex).r:1.0;
    pixel=vec4(tint.rgb,tint.a*coverage);
}
)GLSL";


}

void Geometry::triangle(Vec a,Vec b,Vec c,int material,Color shade,float repeat) {
    const Vec crossProduct=cross(b-a,c-a);
    const double area=length(crossProduct);
    if(area==0)return;
    const Vec n=crossProduct/area;
    int axis=0;
    if(std::abs(n.y)>std::abs(n.x))axis=1;
    if(std::abs(n.z)>std::abs(n[axis]))axis=2;
    const int u=(axis+1)%3,v=(axis+2)%3;
    const double phaseU=std::floor(a[u]*repeat),phaseV=std::floor(a[v]*repeat);
    for(Vec p:{a,b,c}) points.push_back({float(p.x),float(p.y),float(p.z),
        float(n.x),float(n.y),float(n.z),float(p[u]*repeat-phaseU),float(p[v]*repeat-phaseV),
        float(material),shade.r,shade.g,shade.b});
}
void Geometry::quad(Vec a,Vec b,Vec c,Vec d,int m,Color shade,float repeat) {
    triangle(a,b,c,m,shade,repeat);triangle(a,c,d,m,shade,repeat);
}
void Geometry::face(Vec o,double size,int side,int material,Color shade) {
    int axis=side/2,a=(axis+1)%3,b=(axis+2)%3;
    Vec p=o,q,r,s;
    if(side%2) p[axis]+=size;
    q=r=s=p; q[a]+=size; r[a]+=size; r[b]+=size; s[b]+=size;
    if(side%2) quad(p,q,r,s,material,shade,float(1/size));
    else quad(p,s,r,q,material,shade,float(1/size));
}
void Geometry::box(Vec lo,Vec hi,int material,Color shade) {
    for(int side=0;side<6;side++) {
        int axis=side/2,a=(axis+1)%3,b=(axis+2)%3;
        Vec p=lo,q,r,s;
        if(side%2)p[axis]=hi[axis];
        q=r=s=p; q[a]=hi[a];r[a]=hi[a];r[b]=hi[b];s[b]=hi[b];
        if(side%2) quad(p,q,r,s,material,shade,2);
        else quad(p,s,r,q,material,shade,2);
    }
}
void Geometry::tube(Vec from,Vec to,double radius,int material,Color shade,int sides) {
    if(sides<=0)return;
    const Vec dir=unit(to-from);
    if(length(dir)<0.5) return;
    const Vec x=unit(cross(dir,std::abs(dir.y)<0.85?Vec{0,1,0}:Vec{1,0,0}));
    const Vec y=cross(dir,x);
    const float repeat=float(0.8/radius);
    const auto edge=[&](int i){
        const double a=2*Pi*i/sides;
        return (x*std::cos(a)+y*std::sin(a))*radius;
    };
    auto p=edge(0);
    for(int i=0;i<sides;i++) {
        const auto q=edge(i+1);
        quad(from+p,from+q,to+q,to+p,material,shade,repeat);
        triangle(from,from+q,from+p,material,shade,repeat);
        triangle(to,to+p,to+q,material,shade,repeat);
        p=q;
    }
}
void Geometry::stone(Vec position,double radius,int material,Color shade,int rings,int sides) {
    if(rings<=0 || sides<=0)return;
    using Angle=std::array<double,2>;
    // Most detail meshes (including fish eyes) have only a handful of
    // sides. Keep those on the stack, while supporting larger model meshes.
    std::array<Angle,33> small;
    std::vector<Angle> extra;
    const auto sampleCount=std::size_t(sides)+1;
    Angle* azimuth=small.data();
    if(sampleCount>small.size()){extra.resize(sampleCount);azimuth=extra.data();}
    for(std::size_t i=0;i<sampleCount;++i){
        const double lon=2*Pi*double(i)/sides;
        azimuth[i]={std::cos(lon),std::sin(lon)};
    }
    const auto latitude=[&](int i){
        const double lat=Pi*i/rings;
        return Angle{std::sin(lat),std::cos(lat)};
    };
    const auto point=[&](const Angle& lat,const Angle& lon){
        return position+Vec{lat[0]*lon[0],lat[1],lat[0]*lon[1]}*radius;
    };
    const float repeat=float(0.7/radius);
    auto upper=latitude(0);
    for(int y=0;y<rings;++y){
        const auto lower=latitude(y+1);
        auto a=point(upper,azimuth[0]),b=point(lower,azimuth[0]);
        for(int x=0;x<sides;++x){
            const auto c=point(lower,azimuth[x+1]),d=point(upper,azimuth[x+1]);
            quad(a,b,c,d,material,shade,repeat);
            a=d;b=c;
        }
        upper=lower;
    }
}
// Indexed poses and streamed effects recalculate their culling bounds during
// uploads. Reduce the first three packed float coordinates together on x86;
// the generic implementation remains the reference on other platforms.
viewvisibility::Sphere meshBounds(const std::vector<Vertex>& points) {
#if defined(__SSE2__) || defined(_M_X64)
    if(points.empty())return {};
    const auto infinity=std::numeric_limits<float>::infinity();
    const auto sign=_mm_set1_ps(-0.f);
    const auto max=_mm_set1_ps(std::numeric_limits<float>::max());
    auto low=_mm_set1_ps(infinity),high=_mm_set1_ps(-infinity);
#if defined(__clang__)
    static_assert(__builtin_offsetof(Vertex,nx)==3*sizeof(float));
#else
    static_assert(offsetof(Vertex,nx)==3*sizeof(float));
#endif
    for(const auto& p:points){
        __m128 v;
        std::memcpy(&v,&p,sizeof(v));
        if((_mm_movemask_ps(_mm_cmple_ps(_mm_andnot_ps(sign,v),max))&7)!=7)return {};
        // On a tie the second operand wins, matching the scalar reduction.
        low=_mm_min_ps(v,low);
        high=_mm_max_ps(v,high);
    }
    alignas(16) float lows[4],highs[4];
    _mm_store_ps(lows,low);_mm_store_ps(highs,high);
    const Vec lo{lows[0],lows[1],lows[2]},hi{highs[0],highs[1],highs[2]};
    return {(lo+hi)*.5,length((hi-lo)*.5),true};
#else
    return viewvisibility::enclose(points);
#endif
}
namespace {
std::uint64_t nextPacketMesh(){
    static std::atomic<std::uint64_t> next{1};
    return next.fetch_add(1,std::memory_order_relaxed);
}
}
Mesh::Mesh(Mesh&& other) noexcept
    :vao(std::exchange(other.vao,0)),buffer(std::exchange(other.buffer,0)),
     indexBuffer(std::exchange(other.indexBuffer,0)),vertices(std::exchange(other.vertices,0)),
     localSphere(std::exchange(other.localSphere,{})),terrainSurface(std::exchange(other.terrainSurface,false)),
     twoSidedLeaf(std::exchange(other.twoSidedLeaf,false)),packetGeometry(std::move(other.packetGeometry)),
     packetIdentity(std::exchange(other.packetIdentity,0)) {}
Mesh& Mesh::operator=(Mesh&& other) noexcept {
    if(this!=&other){
        clear();
        vao=std::exchange(other.vao,0);buffer=std::exchange(other.buffer,0);
        indexBuffer=std::exchange(other.indexBuffer,0);vertices=std::exchange(other.vertices,0);
        localSphere=std::exchange(other.localSphere,{});
        terrainSurface=std::exchange(other.terrainSurface,false);
        twoSidedLeaf=std::exchange(other.twoSidedLeaf,false);
        packetGeometry=std::move(other.packetGeometry);
        packetIdentity=std::exchange(other.packetIdentity,0);
    }
    return *this;
}
Mesh::~Mesh(){clear();}
void Mesh::clear() {
    if(indexBuffer)glDeleteBuffers(1,&indexBuffer);
    if(buffer)glDeleteBuffers(1,&buffer);
    if(vao)glDeleteVertexArrays(1,&vao);
    indexBuffer=buffer=vao=0;vertices=0;localSphere={};terrainSurface=twoSidedLeaf=false;
    if(packetGeometry)packetGeometry.reset();
    packetIdentity=0;
}
void Mesh::uploadTerrain(Geometry& data){
    {
        horizon::Scope timing(horizon::TerrainNormals);
        horizon::smoothTerrainNormals(data.points);
    }
    {
        horizon::Scope timing(horizon::TerrainUpload);
        upload(data);
    }
    terrainSurface=true;
}
void Mesh::upload(const Geometry& data,bool stream) {
    terrainSurface=false;twoSidedLeaf=false;
    if(renderpacket::RetainGeometry::enabled()&&!packetIdentity)packetIdentity=nextPacketMesh();
    if(renderpacket::RetainGeometry::packetOnly()){
        if(vao||buffer||indexBuffer)throw std::logic_error("cannot upload a GL-owned mesh in packet-only mode");
        if(data.points.empty()){clear();return;}
        vertices=int(data.points.size());localSphere=meshBounds(data.points);
        packetGeometry=std::make_shared<const renderpacket::GeometryRevision>(renderpacket::GeometryRevision{data.points,{},stream});
        return;
    }
    if(indexBuffer){glDeleteBuffers(1,&indexBuffer);indexBuffer=0;}
    if(data.points.empty()){clear();return;}
    const bool fresh=!vao;
    if(fresh){glGenVertexArrays(1,&vao);glGenBuffers(1,&buffer);}
    vertices=int(data.points.size());
    localSphere=meshBounds(data.points);
    glBindVertexArray(vao);glBindBuffer(ArrayBuffer,buffer);
    glBufferData(ArrayBuffer,data.points.size()*sizeof(Vertex),data.points.data(),stream?Stream:Static);
    if(renderpacket::RetainGeometry::enabled())
        packetGeometry=std::make_shared<const renderpacket::GeometryRevision>(renderpacket::GeometryRevision{data.points,{},stream});
    else if(packetGeometry)packetGeometry.reset();
    if(!fresh)return;
    attribute(0,3,sizeof(Vertex),0);attribute(1,3,sizeof(Vertex),3*sizeof(float));
    attribute(2,2,sizeof(Vertex),6*sizeof(float));attribute(3,1,sizeof(Vertex),8*sizeof(float));attribute(4,3,sizeof(Vertex),9*sizeof(float));
}

void Mesh::uploadIndexed(const Geometry& data,const std::vector<unsigned>& indices){
    terrainSurface=false;twoSidedLeaf=false;
    if(renderpacket::RetainGeometry::enabled()&&!packetIdentity)packetIdentity=nextPacketMesh();
    if(renderpacket::RetainGeometry::packetOnly()){
        if(vao||buffer||indexBuffer)throw std::logic_error("cannot upload a GL-owned mesh in packet-only mode");
        if(data.points.empty()||indices.empty()){clear();return;}
        const auto& actual=packetGeometry&&packetGeometry->indices.size()==indices.size()?packetGeometry->indices:indices;
        packetGeometry=std::make_shared<const renderpacket::GeometryRevision>(renderpacket::GeometryRevision{data.points,actual,true});
        vertices=int(indices.size());localSphere=meshBounds(data.points);
        return;
    }
    if(data.points.empty() || indices.empty()){clear();return;}
    const bool fresh=!vao;
    if(fresh){glGenVertexArrays(1,&vao);glGenBuffers(1,&buffer);}
    glBindVertexArray(vao);glBindBuffer(ArrayBuffer,buffer);
    glBufferData(ArrayBuffer,data.points.size()*sizeof(Vertex),data.points.data(),Stream);
    // The rig's topology is immutable. Only positions/normals change per pose.
    const bool replaceIndices=!indexBuffer || vertices!=int(indices.size());
    if(replaceIndices){
        if(!indexBuffer)glGenBuffers(1,&indexBuffer);
        glBindBuffer(0x8893,indexBuffer);
        glBufferData(0x8893,indices.size()*sizeof(unsigned),indices.data(),Static);
    }
    if(renderpacket::RetainGeometry::enabled() && (replaceIndices||packetGeometry)){
        // The GPU keeps its prior topology for same-count reuploads. Never
        // report the new argument when it was not actually uploaded.
        const auto& actual=replaceIndices?indices:packetGeometry->indices;
        packetGeometry=std::make_shared<const renderpacket::GeometryRevision>(
            renderpacket::GeometryRevision{data.points,actual,true});
    }else if(packetGeometry)packetGeometry.reset();
    vertices=int(indices.size());
    localSphere=meshBounds(data.points);
    if(fresh){attribute(0,3,sizeof(Vertex),0);attribute(1,3,sizeof(Vertex),3*sizeof(float));
        attribute(2,2,sizeof(Vertex),6*sizeof(float));attribute(3,1,sizeof(Vertex),8*sizeof(float));attribute(4,3,sizeof(Vertex),9*sizeof(float));}
}

namespace {
constexpr std::array<int GraphicsOptions::*,GraphicsOptions::Count> options={
    &GraphicsOptions::resolution,&GraphicsOptions::aa,&GraphicsOptions::bloom,
    &GraphicsOptions::shadows,&GraphicsOptions::rays,&GraphicsOptions::distance,
    &GraphicsOptions::detail,&GraphicsOptions::foliage,&GraphicsOptions::vsync,&GraphicsOptions::fps,
    &GraphicsOptions::occlusion,&GraphicsOptions::shadowRange,&GraphicsOptions::anisotropy,
    &GraphicsOptions::shadowFilter,&GraphicsOptions::hdr,&GraphicsOptions::exposure,
    &GraphicsOptions::bloomThreshold,&GraphicsOptions::bloomQuality,&GraphicsOptions::backend,
    &GraphicsOptions::sharpen,&GraphicsOptions::saturation,&GraphicsOptions::contrast,
    &GraphicsOptions::gamma,&GraphicsOptions::temperature,&GraphicsOptions::grain,
    &GraphicsOptions::vignette,&GraphicsOptions::motionBlur,&GraphicsOptions::depthOfField,
    &GraphicsOptions::bloomPower,&GraphicsOptions::bloomRadius,
    &GraphicsOptions::aoPower,&GraphicsOptions::aoRadius,
    &GraphicsOptions::fovScale,&GraphicsOptions::deband,&GraphicsOptions::toneCurve,
    &GraphicsOptions::weaponFX};
constexpr std::array<int,GraphicsOptions::Count> low={
    25,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
constexpr std::array<int,GraphicsOptions::Count> high={
    200,5,3,5,4,3,3,4,1,4,4,3,4,3,1,4,4,2,3,
    4,4,4,4,4,3,3,0,3,4,3,4,4,4,3,2,3};
constexpr std::array<const char*,4> quality={"Off","Low","Standard","High"};
bool extraPost(const GraphicsOptions& g){
    return g.sharpen!=0 || g.saturation!=2 || g.contrast!=2 ||
        g.gamma!=2 || g.temperature!=2 || g.grain!=0 || g.vignette!=0 ||
        g.depthOfField!=0 || g.deband!=0;
}
bool needsPost(const GraphicsOptions& g){
    return g.resolution!=100 || g.aa || (g.bloom && g.bloomPower) ||
        (g.occlusion && g.aoPower) || g.hdr || extraPost(g);
}
}
int GraphicsOptions::value(int row) const{return row==26?upscaler:this->*options.at(row);}
void GraphicsOptions::adjust(int row,int direction){
    if(row<0 || row>=Count)return;
    if(row==26){motionBlur=0;upscaler=std::clamp(upscaler+direction,0,4);return;} // temporal AA/upscaling only
    auto& v=this->*options[row];
    v=std::clamp(v+direction*(row==0?10:1),low[row],high[row]);
}
std::string GraphicsOptions::label(int row) const{
    const int v=value(row);
    switch(row){
        case 0:return std::to_string(v)+"%";
        case 1:return std::array<const char*,6>{"Off","FXAA","2x MSAA","4x MSAA","8x MSAA","4x + FXAA"}[v];
        case 2:case 6:return quality[v];
        case 7:return v==4?"Ultra":quality[v];
        case 10:return v==4?"Ultra":quality[v];
        case 3:return v?std::to_string(graphicsbackend::CanopyAtlasSizes[v]):"Off";
        case 4:return v==4?"Ultra":quality[v];
        case 5:return std::array<const char*,4>{"Near","Reduced","Standard","Far"}[v];
        case 8:return v?"On":"Off";
        case 9:return std::array<const char*,5>{"Unlimited","30","45","60","120"}[v];
        case 11:return std::array<const char*,4>{"24 m","40 m","58 m","80 m"}[v];
        case 12:return std::array<const char*,5>{"Off","2x","4x","8x","16x"}[v];
        case 13:return std::array<const char*,4>{"Single","4 tap","9 tap","25 tap"}[v];
        case 14:return v?"Filmic SDR":"Off";
        case 15:return std::array<const char*,5>{"0.65x","0.8x","1.0x","1.25x","1.5x"}[v];
        case 16:return std::array<const char*,5>{"0.40","0.53","0.66","0.80","1.00"}[v];
        case 17:return std::array<const char*,3>{"Low","Standard","High"}[v];
        case 18:return std::array<const char*,4>{
            "OpenGL 3.3","Vulkan/Zink","DX11 preview","DX12 experimental"}[v];
        case 19:return std::array<const char*,5>{"Off","Subtle","Low","Medium","High"}[v];
        case 20:case 21:return std::to_string(100+(v-2)*15)+"%";
        case 22:return std::to_string(100+(v-2)*12)+"%";
        case 23:return std::array<const char*,5>{"Cooler","Cool","Neutral","Warm","Warmer"}[v];
        case 26:return std::array<const char*,5>{"Off","Quality","Balanced","Performance","DLAA"}[v];
        case 24:case 25:case 27:case 33:return quality[v];
        case 28:case 30:case 31:return std::to_string(v*50)+"%";
        case 29:return std::array<const char*,4>{"Tight","Default","Wide","Cinematic"}[v];
        case 32:return std::to_string(100+(v-2)*10)+"%";
        case 34:return std::array<const char*,3>{"Reinhard","Filmic","Neutral"}[v];
        case 35:return std::array<const char*,4>{"Minimal","Low","Detailed","Ultra"}[v];
    }
    return {};
}
void GraphicsOptions::preset(int level){
    if(level<0||level>=int(graphicsbackend::PresetRenderPercents.size()))return;
    // Keep eye comfort, presentation timing and the requested renderer.
    // Only the explicitly named PACE 120 preset changes the pacing knobs.
    const int savedBackend=backend,savedFov=fovScale,savedVsync=vsync,savedFps=fps,savedUpscaler=upscaler;
    *this=GraphicsOptions{};
    backend=savedBackend;fovScale=savedFov;vsync=savedVsync;fps=savedFps;upscaler=savedUpscaler;
    resolution=graphicsbackend::PresetRenderPercents[std::size_t(level)];
    if(level==0){aa=0;shadows=1;rays=0;distance=1;detail=1;foliage=1;shadowRange=1;shadowFilter=0;weaponFX=1;}
    if(level==2){
        aa=1;bloom=1;occlusion=1;shadows=3;rays=3;
        detail=3;foliage=3;anisotropy=3;shadowFilter=2;weaponFX=3;
    }
    if(level==3){aa=3;bloom=2;occlusion=4;shadows=5;rays=4;distance=3;detail=3;foliage=4;shadowRange=3;anisotropy=4;shadowFilter=3;hdr=1;bloomQuality=2;weaponFX=3;aoPower=3;aoRadius=3;bloomPower=3;bloomRadius=2;}
    // Keep normal view distance and character detail at a lower GPU budget.
    // 120 is a cap, not a claim about the player's display or hardware.
    if(level==4){aa=0;shadows=1;rays=0;foliage=1;shadowRange=1;shadowFilter=0;fps=4;vsync=0;}
    // Motion blur is permanently removed; depth of field and grain remain opt-in.
}
void GraphicsOptions::load(const std::filesystem::path& file){
    std::ifstream input(file);std::string magic;int version=0;
    if(!(input>>magic>>version) || magic!="SCALE_GRAPHICS" || (version<1 || version>5))return;
    GraphicsOptions candidate;
    for(int i=0;i<(version==1?12:version==2?18:version<=4?19:Count);i++){
        int v;if(!(input>>v))return;
        candidate.*options[i]=std::clamp(v,low[i],high[i]);
    }
    candidate.motionBlur=0;
    // v5's original 36 numbers remain readable by the stable release.
    // A named trailing extension is ignored by all prior versions.
    std::string extension;int extensionVersion=0,requested=0;
    if(input>>extension>>extensionVersion>>requested)
        if(extension=="SCALE_TEMPORAL"&&extensionVersion==1)
            candidate.upscaler=std::clamp(requested,0,4);
    *this=candidate;
}
void GraphicsOptions::save(const std::filesystem::path& file) const{
    if(file.empty())return;
    std::error_code error;std::filesystem::create_directories(file.parent_path(),error);
    if(error)return;
    auto temp=file;temp+=".tmp";
    std::ofstream out(temp,std::ios::trunc);
    out<<"SCALE_GRAPHICS 5\n";for(int i=0;i<Count;i++)out<<(i==26?0:value(i))<<' ';out<<"\nSCALE_TEMPORAL 1 "<<std::clamp(upscaler,0,4)<<'\n';out.close();
    if(out){std::filesystem::rename(temp,file,error);if(error)std::filesystem::remove(temp,error);}
}

Renderer::Renderer(const std::filesystem::path& assets) {
    loadGL();
    glGetIntegerv(0x8d57,&maxSamples); // GL_MAX_SAMPLES
    glGetIntegerv(0x0d33,&maxTextureSize); // GL_MAX_TEXTURE_SIZE
    glGetIntegerv(0x84e8,&maxRenderbufferSize); // GL_MAX_RENDERBUFFER_SIZE
    int extensions=0;glGetIntegerv(0x821d,&extensions);
    for(int i=0;i<extensions;++i){
        const auto* ext=glGetStringi(0x1f03,unsigned(i));
        if(ext && (std::string_view(reinterpret_cast<const char*>(ext))=="GL_EXT_texture_filter_anisotropic" ||
            std::string_view(reinterpret_cast<const char*>(ext))=="GL_ARB_texture_filter_anisotropic")){
            glGetFloatv(0x84ff,&maxAnisotropy);break;
        }
    }
    for(int index=0;index<int(worldPrograms.size());index++){
        std::string fragment=withCanopy(fieldFragment);
        std::string options;
        if(index&1)options+="#define CLIPPED\n";
        if(index&2)options+="#define LOG_DEPTH\n";
        fragment.insert(fragment.find('\n')+1,options);
        worldPrograms[index]=program(fieldVertex,fragment.c_str());
    }
    hudProgram=program(hudVertex,hudFragment);
    const auto skySource=withCanopy(skyFragment);
    skyProgram=program(skyVertex,skySource.c_str());
    postProgram=program(skyVertex,postFragment);
    canopyProgram=program(canopyVertex,canopyFragment);
    glGenTextures(1,&canopyDepth);glBindTexture(Texture,canopyDepth);
    glTexImage2D(Texture,0,0x81a6,shadowSize,shadowSize,0,0x1902,0x1405,nullptr);
    glTexParameteri(Texture,FilterMin,Linear);glTexParameteri(Texture,FilterMag,Linear);
    glTexParameteri(Texture,0x884c,0x884e); // compare reference to shadow depth
    glTexParameteri(Texture,0x884d,0x0203); // LEQUAL
    glTexParameteri(Texture,WrapS,Edge);glTexParameteri(Texture,WrapT,Edge);
    glGenFramebuffers(1,&canopyTarget);glBindFramebuffer(Framebuffer,canopyTarget);
    glFramebufferTexture2D(Framebuffer,DepthAttachment,Texture,canopyDepth,0);
    glDrawBuffer(0);glReadBuffer(0);
    canopyAvailable=glCheckFramebufferStatus(Framebuffer)==Complete;
    glBindFramebuffer(Framebuffer,0);
    glGenTextures(1,&creatureDepth);glBindTexture(Texture,creatureDepth);
    glTexImage2D(Texture,0,0x81a6,creatureSize,creatureSize,0,0x1902,0x1405,nullptr);
    glTexParameteri(Texture,FilterMin,Linear);glTexParameteri(Texture,FilterMag,Linear);
    glTexParameteri(Texture,0x884c,0x884e);glTexParameteri(Texture,0x884d,0x0203);
    glTexParameteri(Texture,WrapS,Edge);glTexParameteri(Texture,WrapT,Edge);
    glGenFramebuffers(1,&creatureTarget);glBindFramebuffer(Framebuffer,creatureTarget);
    glFramebufferTexture2D(Framebuffer,DepthAttachment,Texture,creatureDepth,0);glDrawBuffer(0);glReadBuffer(0);
    creatureAvailable=glCheckFramebufferStatus(Framebuffer)==Complete;
    glBindFramebuffer(Framebuffer,0);
    glPixelStorei(0x0cf5,1);
    glGenTextures(1,&atlas);glBindTexture(Layers,atlas);
    const auto maps=worldmaterial::baseRgb();
    glTexImage3D(Layers,0,0x8051,worldmaterial::TextureSize,worldmaterial::TextureSize,worldmaterial::Layers,0,RGB,Byte,maps.data());
    glTexParameteri(Layers,FilterMin,0x2703); glTexParameteri(Layers,FilterMag,Linear); glGenerateMipmap(Layers);
    constexpr unsigned volumeTexture=0x806f;
    const auto noise=dxgeology::base();
    glGenTextures(1,&geology);glBindTexture(volumeTexture,geology);
    glTexImage3D(volumeTexture,0,0x8229,64,64,64,0,Red,Byte,noise.data());
    glTexParameteri(volumeTexture,FilterMin,0x2703);glTexParameteri(volumeTexture,FilterMag,Linear);
    glGenerateMipmap(volumeTexture);
    std::array<B,256*180> glyphs{};
    std::ifstream source(assets/"font.gray",std::ios::binary);
    if(!source.read(reinterpret_cast<char*>(glyphs.data()),glyphs.size())) throw std::runtime_error("Missing game font atlas.");
    glGenTextures(1,&font);glBindTexture(Texture,font);
    glTexImage2D(Texture,0,0x8229,256,180,0,Red,Byte,glyphs.data());
    glTexParameteri(Texture,FilterMin,Linear);glTexParameteri(Texture,FilterMag,Linear);
    glTexParameteri(Texture,WrapS,Edge);glTexParameteri(Texture,WrapT,Edge);
    std::array<B,384*204> menuGlyphs{};
    std::ifstream menuSource(assets/"menu.gray",std::ios::binary);
    if(!menuSource.read(reinterpret_cast<char*>(menuGlyphs.data()),menuGlyphs.size()))
        throw std::runtime_error("Missing menu font atlas.");
    if(renderpacket::RetainGeometry::enabled()){
        auto retained=std::make_shared<renderpacket::HudAtlases>();
        retained->glyphs=glyphs;retained->menu=menuGlyphs;
        packetHudAtlases=std::move(retained);
    }
    glGenTextures(1,&menuFont);glBindTexture(Texture,menuFont);
    glTexImage2D(Texture,0,0x8229,384,204,0,Red,Byte,menuGlyphs.data());
    glTexParameteri(Texture,FilterMin,Linear);glTexParameteri(Texture,FilterMag,Linear);
    glTexParameteri(Texture,WrapS,Edge);glTexParameteri(Texture,WrapT,Edge);
    glGenVertexArrays(1,&hudVao);glGenBuffers(1,&hudBuffer);
    glBindVertexArray(hudVao);glBindBuffer(ArrayBuffer,hudBuffer);
    attribute(0,2,sizeof(HudVertex),0);attribute(1,2,sizeof(HudVertex),2*sizeof(float));
    attribute(2,4,sizeof(HudVertex),4*sizeof(float));attribute(3,1,sizeof(HudVertex),8*sizeof(float));
    glBlendFunc(0x0302,0x0303);

    // Submit each terrain shader family before interactive zoom first asks
    // for it. Some drivers defer compilation until the first actual draw.
    Geometry geometry;
    geometry.box({-0.25,-0.25,-2},{0.25,0.25,-1.6},Stone);
    Mesh warmup;
    warmup.upload(geometry);
    const Cut cut{{1,1,1},{2,2,2},0.005};
    View view{{},{0,0,-1},{1,0,0},{0,1,0}};
    for(int resolution:{100,55}){
        renderScale(resolution);
        for(double near:{0.03,0.000002}){
            view.near=near;
            view.far=90;
            start(view,32,32);
            for(bool cull:{false,true}){
                faceCulling(cull);
                draw(warmup);
                draw(warmup,{},1,0,&cut);
            }
        }
    }
    faceCulling(false);
    renderScale(100);
    glBindFramebuffer(Framebuffer,0);
    settle();
}
Renderer::Renderer(renderpacket::PacketOnlyTag tag,const std::filesystem::path& assets)
    :Renderer(tag,assets,renderpacket::TargetCaps{}) {}
Renderer::Renderer(renderpacket::PacketOnlyTag,const std::filesystem::path& assets,renderpacket::TargetCaps caps)
    :packetScope(std::make_unique<renderpacket::RetainGeometry>(renderpacket::PacketMode::CpuOnly)),
     ownedPacketRecorder(std::make_unique<renderpacket::Recorder>()),cpuPacketsOnly(true),
     packetRecorder(ownedPacketRecorder.get()) {
    maxTextureSize=std::clamp(caps.textureSize,1,16384);
    maxRenderbufferSize=std::clamp(caps.renderbufferSize,1,16384);
    maxSamples=std::clamp(caps.samples,1,8);
    auto retained=std::make_shared<renderpacket::HudAtlases>();
    std::ifstream fontSource(assets/"font.gray",std::ios::binary),menuSource(assets/"menu.gray",std::ios::binary);
    if(!fontSource.read(reinterpret_cast<char*>(retained->glyphs.data()),retained->glyphs.size())||
       !menuSource.read(reinterpret_cast<char*>(retained->menu.data()),retained->menu.size()))
        throw std::runtime_error("Missing packet HUD atlases.");
    packetHudAtlases=std::move(retained);
    creatureAvailable=true; // commands only, not a claim of actual depth targets
}
Renderer::~Renderer() {
    if(cpuPacketsOnly)return;
    glDeleteTextures(1,&geology);
    glDeleteTextures(1,&canopyDepth);glDeleteFramebuffers(1,&canopyTarget);
    glDeleteTextures(1,&creatureDepth);glDeleteFramebuffers(1,&creatureTarget);
    glDeleteProgram(canopyProgram);
    if(northAtlas)glDeleteTextures(1,&northAtlas);
    if(msTarget)glDeleteFramebuffers(1,&msTarget);
    if(msColor)glDeleteRenderbuffers(1,&msColor);
    if(msDepth)glDeleteRenderbuffers(1,&msDepth);
    if(sceneTarget)glDeleteFramebuffers(1,&sceneTarget);
    if(sceneColor)glDeleteTextures(1,&sceneColor);
    glDeleteProgram(postProgram);
    if(sceneDepth)glDeleteTextures(1,&sceneDepth);
    for(auto fence:frameFences)if(fence)glDeleteSync(fence);
    glDeleteBuffers(1,&hudBuffer);glDeleteVertexArrays(1,&hudVao);
    glDeleteTextures(1,&menuFont);glDeleteTextures(1,&font);glDeleteTextures(1,&atlas);
    for(auto shader:worldPrograms){
        glDeleteProgram(shader);
    }
    glDeleteProgram(hudProgram);
    glDeleteProgram(skyProgram);
}
int Renderer::uni(unsigned program,const char* name){
    auto& known=uniformCache[program];
    const auto found=known.find(name);
    if(found!=known.end())return found->second;
    return known.emplace(name,glGetUniformLocation(program,name)).first->second;
}
void Renderer::uvec(unsigned program,const char* name,Vec value){
    glUniform3f(uni(program,name),value.x,value.y,value.z);
}
bool View::sees(Box bounds,double aspect,double distance) const{
    const Vec half=(bounds.hi-bounds.lo)*0.5;
    const Vec offset=(bounds.lo+bounds.hi)*0.5-camera;
    const auto support=[&](Vec n){return std::abs(n.x)*half.x+std::abs(n.y)*half.y+std::abs(n.z)*half.z;};
    if(dot(offset,forward)+support(forward)<near || dot(offset,forward)-support(forward)>distance)return false;
    const auto h=forward*(aspect/fov),v=forward/fov;
    for(auto plane:{h+right,h-right,v+up,v-up})
        if(dot(offset,plane)+support(plane)<0)return false;
    return true;
}

std::string Renderer::graphicsLabel(int row) const{
    const auto label=graphics_.label(row);
    if(activeBackend_==3&&row==18&&graphics_.backend==3)return "DX12 native";
    if(activeBackend_==3&&row==3&&graphics_.shadows>0&&!nativeShadowReady_)return "Native shadows pending";
    if(row==1 && graphics_.aa>=2){
        const int desired=graphics_.aa==2?2:graphics_.aa==4?8:4;
        const int actual=activeBackend_==3?nativeSamples_:activeSamples();
        if(actual<desired)return actual>1?std::to_string(actual)+"x (limited)":"FXAA fallback";
    }
    if(row==3 && graphics_.shadows>0){
        const int desired=graphicsbackend::CanopyAtlasSizes[graphics_.shadows];
        const int plan=graphicsbackend::canopyAtlasSize(graphics_.shadows,maxTextureSize);
        const int effective=shadowRequest==plan?(canopyAvailable&&shadowSize<=plan?shadowSize:0):plan;
        if(effective<desired)return effective>0?std::to_string(effective)+" (limited)":"Unavailable";
    }
    if(row==12 && graphics_.anisotropy>0){
        if(maxAnisotropy<=1)return "Unsupported";
        if(float(1<<graphics_.anisotropy)>maxAnisotropy)return std::to_string(int(maxAnisotropy))+"x (limited)";
    }
    return label;
}

void Renderer::beginScene(){
    const auto plan=graphicsbackend::planTargets(width_,height_,graphics_.resolution,
        maxTextureSize,maxRenderbufferSize,maxSamples,graphics_.aa);
    const int width=plan.width,height=plan.height;
    effectiveResolutionPercent_=plan.effectivePercent;
    limitedByDriver_=plan.driverLimited;
    scaledScene=needsPost(graphics_)||(cpuPacketsOnly&&graphics_.upscaler!=0);
    if(!scaledScene){
        limitedByDriver_=false;
        effectiveResolutionPercent_=graphics_.resolution;
    }
    msActive=false;
    postprocessingUnavailable_=false;
    if(cpuPacketsOnly){
        sceneWidth=width;sceneHeight=height;msSamples=plan.samples;
        msActive=scaledScene&&plan.samples>1;
        return;
    }
    const graphicsbackend::TargetKey key{width_,height_,graphics_.resolution,
        graphics_.aa,graphics_.bloom,graphics_.occlusion,graphics_.hdr};
    // A previously failed allocation is not retried 60+ times a second.
    // Resizing or changing relevant graphics options allows a fresh attempt.
    if(!scaledScene || failedTargets_.blocked(key)){
        if(scaledScene){
            postprocessingUnavailable_=true;
            limitedByDriver_=true;
            effectiveResolutionPercent_=100;
        }
        scaledScene=false;
        glBindFramebuffer(Framebuffer,0);
        glViewport(0,0,width_,height_);
        return;
    }
    if(!sceneTarget){
        glGenFramebuffers(1,&sceneTarget);
        glGenTextures(1,&sceneColor);
        glGenTextures(1,&sceneDepth);
    }
    glBindFramebuffer(Framebuffer,sceneTarget);
    if(width!=sceneWidth || height!=sceneHeight || sceneHDR!=graphics_.hdr){
        // Only examine GL errors produced by the allocation itself.
        // A prior draw error must not poison framebuffer recovery.
        for(int i=0;i<16 && glGetError()!=0;i++){}
        glActiveTexture(0x84c5);glBindTexture(Texture,sceneColor);
        glTexImage2D(Texture,0,graphics_.hdr?0x881a:0x8058,width,height,0,0x1908,graphics_.hdr?Float:Byte,nullptr);
        glTexParameteri(Texture,FilterMin,Linear);glTexParameteri(Texture,FilterMag,Linear);
        glTexParameteri(Texture,WrapS,Edge);glTexParameteri(Texture,WrapT,Edge);
        glFramebufferTexture2D(Framebuffer,ColorAttachment,Texture,sceneColor,0);
        glBindTexture(Texture,0);glActiveTexture(0x84c0);
        glActiveTexture(0x84c6);glBindTexture(Texture,sceneDepth);
        glTexImage2D(Texture,0,0x81a6,width,height,0,0x1902,0x1405,nullptr);
        glTexParameteri(Texture,FilterMin,0x2600);glTexParameteri(Texture,FilterMag,0x2600);
        glTexParameteri(Texture,WrapS,Edge);glTexParameteri(Texture,WrapT,Edge);
        glFramebufferTexture2D(Framebuffer,DepthAttachment,Texture,sceneDepth,0);
        glBindTexture(Texture,0);glActiveTexture(0x84c0);
        const auto sceneStatus=glCheckFramebufferStatus(Framebuffer);
        const auto sceneError=glGetError();
        if(sceneStatus!=Complete || sceneError!=0){
            failedTargets_.fail(key);
            postprocessingUnavailable_=true;
            limitedByDriver_=true;
            effectiveResolutionPercent_=100;
            // The old texture storage may have been partially replaced.
            // Never treat its previous dimensions as a complete target again.
            sceneWidth=sceneHeight=0;
            scaledScene=false;
            std::cerr<<"!Scale renderer: offscreen color/depth target unavailable; using direct OpenGL for this configuration (saved quality settings preserved).\n";
            glBindFramebuffer(Framebuffer,0);
            glViewport(0,0,width_,height_);
            return;
        }
        sceneWidth=width;sceneHeight=height;sceneHDR=graphics_.hdr;
    }
    failedTargets_.reset();
    const int samples=plan.samples;
    if(samples>1 && !failedMsTargets_.blocked(key)){
        if(!msTarget){glGenFramebuffers(1,&msTarget);glGenRenderbuffers(1,&msColor);glGenRenderbuffers(1,&msDepth);}
        glBindFramebuffer(Framebuffer,msTarget);
        if(msWidth!=width || msHeight!=height || msSamples!=samples || msHDR!=graphics_.hdr){
            for(int i=0;i<16 && glGetError()!=0;i++){}
            glBindRenderbuffer(Renderbuffer,msColor);
            glRenderbufferStorageMultisample(Renderbuffer,samples,graphics_.hdr?0x881a:0x8058,width,height);
            glFramebufferRenderbuffer(Framebuffer,ColorAttachment,Renderbuffer,msColor);
            glBindRenderbuffer(Renderbuffer,msDepth);
            glRenderbufferStorageMultisample(Renderbuffer,samples,0x81a6,width,height);
            glFramebufferRenderbuffer(Framebuffer,DepthAttachment,Renderbuffer,msDepth);
            glBindRenderbuffer(Renderbuffer,0);
        }
        const auto msStatus=glCheckFramebufferStatus(Framebuffer);
        const auto msError=glGetError();
        msActive=msStatus==Complete && msError==0;
        if(!msActive){
            msWidth=msHeight=0;
            failedMsTargets_.fail(key);
            std::cerr<<"!Scale renderer: multisample target unavailable; using FXAA fallback without changing requested antialiasing.\n";
            glBindFramebuffer(Framebuffer,sceneTarget);
        }else{
            msWidth=width;msHeight=height;msSamples=samples;msHDR=graphics_.hdr;
            failedMsTargets_.reset();
        }
    }
    glViewport(0,0,width,height);
}

void Renderer::start(const View& v,int width,int height,const std::array<Light,8>& lights) {
    if(cpuPacketsOnly){
        view=v;width_=width;height_=height;hud.clear();
        colorFrustum=viewvisibility::prepare(v.camera,v.forward,v.right,v.up,v.fov,
            height>0?double(width)/height:0.,v.near,v.far,v.detailBody);
        canopyActive=creatureActive=false;
        beginScene();fieldLights=lights;viewFog=v.fog;logarithmicDepth=v.far/v.near>2e6;
        beginPacketFrame();
        return;
    }
    auto& fence=frameFences[frameIndex];
    if(fence){
        constexpr U waitExpired=0x911b,waitFailed=0x911d,flushCommands=1;
        U result;
        {
            horizon::Scope timing(horizon::GpuFenceWait);
            result=glClientWaitSync(fence,flushCommands,30'000'000);
        }
        if(result==waitExpired || result==waitFailed){
            if(horizon::profile.enabled){
                horizon::profile.fenceTimeouts+=result==waitExpired;
                horizon::profile.fenceFailures+=result==waitFailed;
            }
            horizon::Scope timing(horizon::GpuFenceDrain);
            glFinish();
        }
        glDeleteSync(fence);
        fence=nullptr;
    }
    view=v;width_=width;height_=height;hud.clear();
    colorFrustum=viewvisibility::prepare(v.camera,v.forward,v.right,v.up,v.fov,
        height>0?double(width)/height:0.,v.near,v.far,v.detailBody);
    canopyActive=false;creatureActive=false;
    beginScene();glClearColor(v.sky.r,v.sky.g,v.sky.b,1);
    glDepthMask(1); // glClear respects the previous pass's depth write mask.
    glClear(0x4000|0x0100);glEnable(Depth);glDisable(Blend);
    glActiveTexture(0x84c3);glBindTexture(0x806f,geology);
    glActiveTexture(0x84c2);glBindTexture(Texture,northAtlas?northAtlas:font);
    glActiveTexture(0x84c0);glBindTexture(Layers,atlas);
    if(maxAnisotropy>1 && appliedAnisotropy!=graphics_.anisotropy){
        glTexParameterf(Layers,0x84fe,std::min(maxAnisotropy,float(1<<graphics_.anisotropy)));
        appliedAnisotropy=graphics_.anisotropy;
    }
    activeField=0;
    fieldState={};
    fieldLights=lights;
    viewFog=v.fog;
    logarithmicDepth=v.far/v.near>2e6;
    if(packetRecorder)beginPacketFrame();
}
void Renderer::beginPacketFrame(){
    renderpacket::Frame frame;
    frame.view=view;frame.settings=graphics_;frame.lights=fieldLights;
    frame.drawableWidth=width_;frame.drawableHeight=height_;
    frame.sceneWidth=internalRenderWidth();frame.sceneHeight=internalRenderHeight();
    frame.samples=activeSamples();frame.offscreen=scaledScene;frame.logarithmicDepth=logarithmicDepth;
    frame.plannedTargets=cpuPacketsOnly;
    frame.northSkin=northAtlas?renderpacket::NorthSkinSource::Dedicated:renderpacket::NorthSkinSource::FontFallback;
    auto state=packetRecorder->state;
    state.depthTest=state.depthWrite=true;state.blend=renderpacket::BlendMode::Disabled;
    if(!cpuPacketsOnly){
        // These two GL states survive start(); query only in proof mode.
        int cull{},compare{};
        glGetIntegerv(CullFace,&cull);
        glGetIntegerv(0x0b74,&compare); // GL_DEPTH_FUNC
        state.cullBack=cull!=0;
        state.compare=compare==0x0201?renderpacket::DepthCompare::Less:
            compare==0x0203?renderpacket::DepthCompare::LessEqual:renderpacket::DepthCompare::Other;
    }
    packetRecorder->start(std::move(frame),state);
}

void Renderer::prepareCanopy(int requested){
    if(shadowRequest==requested)return; // an unsupported request is not retried per frame
    shadowRequest=requested;
    if(cpuPacketsOnly){shadowSize=requested;canopyAvailable=true;canopyValid=false;return;}
    if(canopyAvailable && shadowSize==requested)return;
    glActiveTexture(0x84c4);
    for(auto it=graphicsbackend::CanopyAtlasSizes.rbegin();it!=graphicsbackend::CanopyAtlasSizes.rend();++it){
        const int size=*it;
        if(size<=0 || size>requested)continue;
        if(size==shadowSize && canopyAvailable)break;
        // Validate a replacement before throwing away the last working map.
        // A failed allocation cannot be mistaken for a completed shadow pass.
        for(int i=0;i<16 && glGetError()!=0;++i){}
        unsigned attempt{};glGenTextures(1,&attempt);glBindTexture(Texture,attempt);
        glTexImage2D(Texture,0,0x81a6,size,size,0,0x1902,0x1405,nullptr);
        glTexParameteri(Texture,FilterMin,Linear);glTexParameteri(Texture,FilterMag,Linear);
        glTexParameteri(Texture,0x884c,0x884e);glTexParameteri(Texture,0x884d,0x0203);
        glTexParameteri(Texture,WrapS,Edge);glTexParameteri(Texture,WrapT,Edge);
        glBindFramebuffer(Framebuffer,canopyTarget);
        glFramebufferTexture2D(Framebuffer,DepthAttachment,Texture,attempt,0);
        const auto status=glCheckFramebufferStatus(Framebuffer);
        if(glGetError()==0 && status==Complete && attempt){
            glDeleteTextures(1,&canopyDepth);canopyDepth=attempt;
            shadowSize=size;canopyAvailable=true;canopyValid=false;
            break;
        }
        glFramebufferTexture2D(Framebuffer,DepthAttachment,Texture,canopyDepth,0);
        glDeleteTextures(1,&attempt);
    }
    glBindTexture(Texture,canopyAvailable?canopyDepth:0);glActiveTexture(0x84c0);
    beginScene();
}
bool Renderer::beginCanopy(std::uint64_t revision){
    if(!view.forestLighting || graphics_.shadows==0)return false;
    const int requested=graphicsbackend::canopyAtlasSize(graphics_.shadows,maxTextureSize);
    if(!requested)return false;
    prepareCanopy(requested);
    // If a downsize failed, do not silently use a more expensive atlas.
    if(!canopyAvailable || shadowSize>requested)return false;
    const double radius=std::array<double,4>{24.,40.,58.,80.}[graphics_.shadowRange];
    if(radius!=shadowRadius){shadowRadius=radius;canopyValid=false;}
    const Vec center{std::floor(view.camera.x/8.0)*8.0,32.0,std::floor(view.camera.z/8.0)*8.0};
    canopyActive=true;
    if(canopyValid && center==canopyCenter && revision==canopyRevision && view.shadowSun==canopySunDirection){
        if(packetRecorder){
            const Vec right=shadowRight(canopySunDirection);
            packetRecorder->cachedCanopy();
            packetRecorder->record(renderpacket::ShadowPass{renderpacket::Target::CanopyDepth,
                renderpacket::ShadowPass::Action::Reuse,canopyCenter,canopySunDirection,right,
                cross(canopySunDirection,right),shadowRadius,100.,shadowSize,canopyRevision});
        }
        return false;
    }
    canopyCenter=center;canopyRevision=revision;canopySunDirection=view.shadowSun;
    const Vec right=shadowRight(canopySunDirection);
    if(packetRecorder){
        auto& state=packetRecorder->state;state.depthTest=state.depthWrite=true;state.cullBack=false;
        state.compare=renderpacket::DepthCompare::Less;
        packetRecorder->record(renderpacket::ShadowPass{renderpacket::Target::CanopyDepth,
            renderpacket::ShadowPass::Action::Begin,canopyCenter,canopySunDirection,right,
            cross(canopySunDirection,right),shadowRadius,100.,shadowSize,canopyRevision});
    }
    if(cpuPacketsOnly)return true;
    glActiveTexture(0x84c4);glBindTexture(Texture,0);
    glBindFramebuffer(Framebuffer,canopyTarget);glViewport(0,0,shadowSize,shadowSize);
    glEnable(Depth);glDepthFunc(0x0201);glDepthMask(1);glDisable(CullFace);
    glClear(0x0100);glUseProgram(canopyProgram);
    uvec(canopyProgram,"sunDir",canopySunDirection);uvec(canopyProgram,"sunRight",right);
    uvec(canopyProgram,"sunUp",cross(canopySunDirection,right));
    glUniform1f(uni(canopyProgram,"shadowRadius"),shadowRadius);
    glUniform1f(uni(canopyProgram,"shadowDepthRange"),100.f);
    glUniform1f(uni(canopyProgram,"modelScale"),1);
    glUniform2f(uni(canopyProgram,"modelYaw"),1,0);glUniform2f(uni(canopyProgram,"modelPitch"),1,0);
    return true;
}
bool Renderer::canopyIntersects(Box bounds) const{
    // Conservative AABB projection onto the three shadow-clip axes. This
    // drops only casters that cannot touch the actual cached shadow volume.
    const Vec center=(bounds.lo+bounds.hi)*.5-canopyCenter;
    const Vec half=(bounds.hi-bounds.lo)*.5;
    const Vec right=shadowRight(canopySunDirection),up=cross(canopySunDirection,right);
    const auto overlaps=[&](Vec axis,double limit){
        const double extent=std::abs(axis.x)*half.x+std::abs(axis.y)*half.y+std::abs(axis.z)*half.z;
        return std::abs(dot(center,axis))<=limit+extent;
    };
    return overlaps(right,shadowRadius) && overlaps(up,shadowRadius) && overlaps(canopySunDirection,100.0);
}
void Renderer::shadowTree(const Mesh& mesh,Vec origin){
    if(!mesh.vertices)return;
    if(packetRecorder)packetDraw(mesh,renderpacket::Target::CanopyDepth,origin,1,0,nullptr,0,0,0,false,0,0);
    if(cpuPacketsOnly)return;
    uvec(canopyProgram,"offset",origin-canopyCenter);
    glBindVertexArray(mesh.vao);
    if(mesh.indexBuffer)glDrawElements(Triangles,mesh.vertices,0x1405,nullptr);
    else glDrawArrays(Triangles,0,mesh.vertices);
}
void Renderer::endCanopy(){
    if(packetRecorder)packetRecorder->record(renderpacket::ShadowPass{
        renderpacket::Target::CanopyDepth,renderpacket::ShadowPass::Action::End});
    canopyValid=true;
    if(cpuPacketsOnly)return;
    beginScene();
    glActiveTexture(0x84c4);glBindTexture(Texture,canopyDepth);
    glActiveTexture(0x84c0);
    activeField=0;fieldState={};
}
bool Renderer::beginCreatureShadow(Vec center,double radius){
    if(!creatureAvailable || !canopyActive || graphics_.shadows<2)return false;
    creatureCenter=center;creatureRadius=std::max(radius,.001);
    creatureDepthRange=std::max(creatureRadius*3.,.003);
    const int size=graphics_.shadows>=4?2048:1024;
    const Vec right=shadowRight(canopySunDirection);
    if(packetRecorder){
        auto& state=packetRecorder->state;state.depthTest=state.depthWrite=true;state.cullBack=false;
        state.compare=renderpacket::DepthCompare::Less;
        packetRecorder->record(renderpacket::ShadowPass{renderpacket::Target::CreatureDepth,
            renderpacket::ShadowPass::Action::Begin,creatureCenter,canopySunDirection,right,
            cross(canopySunDirection,right),creatureRadius,creatureDepthRange,size,0});
    }
    creatureActive=true;
    if(cpuPacketsOnly)return true;
    glActiveTexture(0x84c7);glBindTexture(Texture,creatureDepth);
    if(size!=creatureSize){glTexImage2D(Texture,0,0x81a6,size,size,0,0x1902,0x1405,nullptr);creatureSize=size;}
    glBindTexture(Texture,0);glActiveTexture(0x84c0);
    glBindFramebuffer(Framebuffer,creatureTarget);glViewport(0,0,size,size);
    glEnable(Depth);glDepthFunc(0x0201);glDepthMask(1);glDisable(CullFace);glClear(0x0100);glUseProgram(canopyProgram);
    uvec(canopyProgram,"sunDir",canopySunDirection);uvec(canopyProgram,"sunRight",right);uvec(canopyProgram,"sunUp",cross(canopySunDirection,right));
    glUniform1f(uni(canopyProgram,"shadowRadius"),creatureRadius);
    glUniform1f(uni(canopyProgram,"shadowDepthRange"),creatureDepthRange);
    return true;
}
void Renderer::shadowCreature(const Mesh& mesh,Vec origin,double scale,double heading,double pitch){
    if(!mesh.vertices)return;
    if(packetRecorder)packetDraw(mesh,renderpacket::Target::CreatureDepth,origin,scale,heading,nullptr,0,0,0,false,pitch,0);
    if(cpuPacketsOnly)return;
    uvec(canopyProgram,"offset",origin-creatureCenter);
    glUniform1f(uni(canopyProgram,"modelScale"),scale);
    glUniform2f(uni(canopyProgram,"modelYaw"),cos(heading),sin(heading));
    glUniform2f(uni(canopyProgram,"modelPitch"),cos(pitch),sin(pitch));
    glBindVertexArray(mesh.vao);
    if(mesh.indexBuffer)glDrawElements(Triangles,mesh.vertices,0x1405,nullptr);
    else glDrawArrays(Triangles,0,mesh.vertices);
}
void Renderer::endCreatureShadow(){
    if(packetRecorder)packetRecorder->record(renderpacket::ShadowPass{
        renderpacket::Target::CreatureDepth,renderpacket::ShadowPass::Action::End});
    if(cpuPacketsOnly)return;
    beginScene();glActiveTexture(0x84c7);glBindTexture(Texture,creatureDepth);glActiveTexture(0x84c0);
    activeField=0;fieldState={};
}
void Renderer::configureCanopy(unsigned shader){
    glUniform1i(uni(shader,"canopyActive"),canopyActive);
    glUniform1i(uni(shader,"canopyMap"),4);
    glUniform1i(uni(shader,"creatureMap"),7);
    glUniform1i(uni(shader,"creatureActive"),creatureActive);
    uvec(shader,"creatureOffset",view.camera-creatureCenter);
    glUniform1f(uni(shader,"creatureRadius"),creatureRadius);
    glUniform1f(uni(shader,"creatureDepthRange"),creatureDepthRange);
    glUniform1i(uni(shader,"shadowFilter"),graphics_.shadowFilter);
    glUniform1i(uni(shader,"canopySteps"),graphics_.rays==0?0:graphics_.rays==1?4:graphics_.rays==4?32:graphics_.rays==3?20:graphics_.resolution<80?6:10);
    glActiveTexture(0x84c4);glBindTexture(Texture,canopyDepth);
    glActiveTexture(0x84c7);glBindTexture(Texture,creatureDepth);glActiveTexture(0x84c0);
    uvec(shader,"shadowOffset",view.camera-canopyCenter);
    const Vec direction=canopyActive?canopySunDirection:view.shadowSun;
    const Vec right=shadowRight(direction);
    uvec(shader,"sunDir",direction);uvec(shader,"sunRight",right);uvec(shader,"sunUp",cross(direction,right));
    glUniform1f(uni(shader,"shadowWeight"),view.shadowWeight);
    glUniform1f(uni(shader,"solarTwilight"),view.twilight);
    glUniform1f(uni(shader,"shadowRadius"),shadowRadius);
    const bool weather=view.weather.active&&!view.submerged&&graphics_.detail>=3;
    const F weatherState[]{weather?F(fieldweather::mist(view.weather,view.daylight,view.sun)):0.f,
        F(view.camera.y-shore_waterline::SeaY),F(view.fog),weather?F(view.weather.overcast):0.f};
    glUniform4fv(uni(shader,"fieldWeather"),1,weatherState);
    if(weather){
        const double age=std::remainder(view.effectTime+view.weather.shift,fieldweather::Period);
        const double clock=age*(2*Pi/fieldweather::Period);
        const F phase[]{F(std::remainder(view.camera.x*.092+view.camera.z*.048-clock*9,2*Pi)),
            F(std::remainder(-view.camera.x*.041+view.camera.z*.083+clock*7,2*Pi)),
            view.daylight,F(view.sun.y)};
        glUniform4fv(uni(shader,"mistPhase"),1,phase);
    }
}

void Renderer::setNorthTexture(){
    if(cpuPacketsOnly||northAtlasAttempted)return;
    northAtlasAttempted=true;
    constexpr int sourceWidth=4096;
    const int preferred=std::clamp(maxTextureSize,1,sourceWidth);
    glActiveTexture(0x84c2);
    for(int width:{preferred,std::max(1,preferred/2)}){
        std::vector<B> texture;
        try{texture.resize(std::size_t(width)*width);}
        catch(const std::bad_alloc&){continue;}
        for(int y=0;y<width;y++){
            const int sy=y*sourceWidth/width;
            const float warp=14*std::sin(sy*0.019)+9*std::sin(sy*0.034);
            for(int x=0;x<width;x++){
                const int sx=x*sourceWidth/width;
                const auto pore=mix(std::uint32_t(sx)*97169u^std::uint32_t(sy)*150919u);
                const auto grain=mix(std::uint32_t(sx/7)*34759u^std::uint32_t(sy/6)*84493u);
                const auto ridge=(sx+int(warp))&63;
                const int flecks=static_cast<int>(pore&31);
                const int skin=151+static_cast<int>(grain&45)+flecks-(ridge<2?23:0)-(pore%997<4?69:0);
                texture[std::size_t(y)*width+x]=static_cast<B>(skin);
            }
        }
        U attempt=0;
        for(int i=0;i<16&&glGetError()!=0;++i){}
        glGenTextures(1,&attempt);
        if(!attempt)continue;
        glBindTexture(Texture,attempt);
        glTexImage2D(Texture,0,0x8229,width,width,0,Red,Byte,texture.data());
        glTexParameteri(Texture,FilterMin,0x2703);
        glTexParameteri(Texture,FilterMag,Linear);
        glGenerateMipmap(Texture);
        if(glGetError()==0){northAtlas=attempt;break;}
        glDeleteTextures(1,&attempt);
        if(width==1)break;
    }
    if(!northAtlas){
        glBindTexture(Texture,font);
        std::cerr<<"!Scale renderer: character detail atlas unavailable; keeping fallback texture.\n";
    }
    glActiveTexture(0x84c0);
}

void Renderer::drawSky(){
    if(!view.skyMode)return;
    if(packetRecorder){
        auto state=packetRecorder->state;
        state.depthWrite=false;state.compare=renderpacket::DepthCompare::LessEqual;
        packetRecorder->record(renderpacket::SkyPass{state});
        packetRecorder->state.depthWrite=true;
        packetRecorder->state.compare=renderpacket::DepthCompare::Less;
    }
    if(cpuPacketsOnly)return;
    glDepthMask(0);
    glDepthFunc(0x0203);
    glUseProgram(skyProgram);
    glBindVertexArray(hudVao);
    configureCanopy(skyProgram);
    glUniform1i(uni(skyProgram,"mode"),view.skyMode);
    glUniform1i(uni(skyProgram,"geology"),3);
    glUniform1i(uni(skyProgram,"dayCycle"),view.dayCycle);
    glUniform1f(uni(skyProgram,"daylight"),view.daylight);
    // Derive world-anchored cloud phase in double precision, retaining
    // continuity under large camera moves and smooth repeat at 1200 s.
    const double age=std::fmod(view.effectTime+(view.weather.active&&graphics_.detail>=3?view.weather.shift:0.),1200.)/1200.;
    const auto repeat=[](double value){return float(value-std::floor(value));};
    const F strata[]{
        repeat(view.camera.x*.000040+age),repeat(view.camera.z*.000040-age),
        repeat(view.camera.x*.000022*.54-age),repeat(view.camera.z*.000022*1.8+age)};
    glUniform1i(uni(skyProgram,"skyWeatherDetail"),graphics_.detail);
    glUniform4fv(uni(skyProgram,"skyWeatherPhase"),1,strata);
    uvec(skyProgram,"skySun",view.sun);
    glUniform1f(uni(skyProgram,"aspect"),double(width_)/height_);
    glUniform1f(uni(skyProgram,"fov"),view.fov);
    uvec(skyProgram,"forward",view.forward);
    uvec(skyProgram,"right",view.right);
    uvec(skyProgram,"up",view.up);
    uvec(skyProgram,"sky",{view.sky.r,view.sky.g,view.sky.b});
    glDrawArrays(Triangles,0,3);
    glDepthFunc(0x0201);
    glDepthMask(1);
    activeField=0;
}

void Renderer::configureField(unsigned shader){
    configureCanopy(shader);
    glUniform1i(uni(shader,"ultraRootReceiver"),graphics_.foliage>=4);
    uvec(shader,"rustleCenter",view.rustleCenter);
    glUniform2f(uni(shader,"rustle"),view.rustleRadius,view.rustleStrength);
    F breeze[4]{};
    if(view.weather.active&&!view.submerged&&graphics_.detail>=3){
        const double phase=std::remainder(view.effectTime+view.weather.shift,fieldweather::Period)*(2*Pi/fieldweather::Period);
        breeze[0]=F(view.weather.direction.x);breeze[1]=F(view.weather.direction.z);
        breeze[2]=F(std::remainder(view.camera.x*.64+view.camera.z*.39-phase*271,2*Pi));
        breeze[3]=F(.025+.035*(view.weather.wind-.64));
    }
    glUniform4fv(uni(shader,"grassBreeze"),1,breeze);
    uvec(shader,"fieldSun",(view.dayCycle || view.forestLighting)?view.sun:unit({.42,.86,.27}));
    uvec(shader,"sunTint",{view.sunTint.r,view.sunTint.g,view.sunTint.b});
    const Vec moon=view.dayCycle?view.sun*-1.:Vec{-.474,.449,-.757};
    const double night=view.dayCycle?std::clamp(1.-view.daylight,0.,1.):double(view.skyMode==2);
    const double strength=view.skyMode?night*std::clamp(moon.y*2.,0.,1.):0.;
    const F lunar[]{float(moon.x),float(moon.y),float(moon.z),float(strength)};
    glUniform4fv(uni(shader,"fieldLunar"),1,lunar);
    glUniform1i(uni(shader,"materials"),0);
    glUniform1i(uni(shader,"northSkin"),2);
    glUniform1i(uni(shader,"geology"),3);
    const double body=std::clamp(view.detailBody,1e-12,1.0);
    const double zoom=std::log(1.0/body)/std::log(4.0);
    const double octave=std::floor(zoom),fraction=zoom-octave;
    const double frequency=.90*std::pow(4.0,octave);
    const auto phase=[&](double f,double yScale){
        Vec p{view.camera.x*f,view.camera.y*f*yScale,view.camera.z*f};
        for(int i=0;i<3;++i)p[i]-=std::floor(p[i]);
        return p;
    };
    uvec(shader,"detailPhase0",phase(frequency,1));
    uvec(shader,"detailPhase1",phase(frequency*4,1));
    uvec(shader,"woodPhase0",phase(frequency,.125));
    uvec(shader,"woodPhase1",phase(frequency*4,.125));
    glUniform1f(uni(shader,"detailFrequency"),frequency);
    glUniform1f(uni(shader,"detailBlend"),fraction*fraction*(3-2*fraction));
    glUniform1f(uni(shader,"detailAmount"),std::min(1.0,zoom)*std::array<float,4>{0.f,.55f,1.f,1.25f}[graphics_.detail]);
    glUniform1f(uni(shader,"detailInvBody"),1.0/body);
    glUniform1i(uni(shader,"surfaceQuality"),graphics_.detail);
    glUniform1f(uni(shader,"aspect"),float(width_)/height_);
    glUniform1f(uni(shader,"fov"),view.fov);
    glUniform1f(uni(shader,"zNear"),view.near);
    glUniform1f(uni(shader,"zFar"),view.far);
    if(logarithmicDepth){
        glUniform1f(uni(shader,"depthNear"),view.near);
        glUniform1f(uni(shader,"depthNormalization"),1/std::log2(view.far/view.near));
    }
    glUniform1f(uni(shader,"ambient"),view.ambient);
    uvec(shader,"forward",view.forward);
    uvec(shader,"beamDirection",view.forward);
    glUniform1f(uni(shader,"beamReach"),view.torchRange);
    glUniform1i(uni(shader,"microBeam"),view.microTorch);
    uvec(shader,"right",view.right);
    uvec(shader,"up",view.up);
    uvec(shader,"sky",{view.sky.r,view.sky.g,view.sky.b});
    F lights[32]{};
    F lightTints[24]{};
    int count=0;
    for(const auto& lamp:fieldLights){
        if(lamp.strength<=0)continue;
        const Vec offset=lamp.position-view.camera;
        lights[count*4]=offset.x;lights[count*4+1]=offset.y;
        lights[count*4+2]=offset.z;lights[count*4+3]=lamp.trail?-lamp.strength:lamp.strength;
        const Color tint=lamp.trail?Color{1.f,.68f,.34f}:lamp.tint;
        lightTints[count*3]=tint.r;lightTints[count*3+1]=tint.g;lightTints[count*3+2]=tint.b;
        ++count;
    }
    glUniform1f(uni(shader,"trailRadius"),float(natural::TrailLightRadius));
    glUniform1i(uni(shader,"lightCount"),count);
    const Vec microLight=view.fractalLight-view.camera;
    const F microLamp[4]{F(microLight.x),F(microLight.y),F(microLight.z),view.fractalLightRadius};
    glUniform4fv(uni(shader,"fractalLight"),1,microLamp);
    glUniform1i(uni(shader,"rootheartSapCount"),view.sapLightCount);
    if(view.sapLightCount){
        F sap[8]{};
        constexpr float r=fractal::rootheart::GlowRadius;
        for(int i=0;i<view.sapLightCount;++i){
            const Vec d=view.sapLights[i]-view.camera;
            sap[i*4]=d.x;sap[i*4+1]=d.y;sap[i*4+2]=d.z;sap[i*4+3]=r*r;
        }
        glUniform4fv(uni(shader,"rootheartSap"),view.sapLightCount,sap);
    }
    F crackLamps[8]{};
    for(int i=0;i<2;++i){
        const auto d=view.fractalCracks[i]-view.camera;
        crackLamps[i*4]=F(d.x);crackLamps[i*4+1]=F(d.y);
        crackLamps[i*4+2]=F(d.z);crackLamps[i*4+3]=view.fractalCrackRadius;
    }
    glUniform4fv(uni(shader,"fractalCracks"),2,crackLamps);
    glUniform1f(uni(shader,"fractalCrackStrength"),view.fractalCrackStrength);
    glUniform1i(uni(shader,"fractalHostMode"),view.fractalHostMode);
    if(view.fractalHostMode){
        const auto d=view.fractalHostAnchor-view.camera;
        const F host[4]{F(d.x),F(d.y),F(d.z),view.fractalHostFade};
        glUniform4fv(uni(shader,"fractalHost"),1,host);
    }
    glUniform1f(uni(shader,"materialDaylight"),view.dayCycle?view.daylight:1.f);
    const int contacts=graphics_.detail==3?std::clamp(view.groundContactCount,0,MaxGroundContacts):0;
    glUniform1i(uni(shader,"groundContactCount"),contacts);
    if(contacts){
        F positions[MaxGroundContacts*4]{};
        for(int i=0;i<contacts;++i){
            const auto& contact=view.groundContacts[i];
            const Vec rel=contact.center-view.camera;
            positions[4*i]=rel.x;positions[4*i+1]=rel.y;positions[4*i+2]=rel.z;
            positions[4*i+3]=std::clamp(contact.radius,.05f,1.f);
        }
        glUniform4fv(uni(shader,"groundContacts"),contacts,positions);
    }
    glUniform1f(uni(shader,"effectTime"),float(std::fmod(view.effectTime,1200.)));
    glUniform1i(uni(shader,"submerged"),view.submerged?1:0);
    if(view.submerged)uvec(shader,"waterExtinction",view.waterExtinction);
    const auto ocean=waterframe::capture(view,graphics_.detail);
    glUniform3fv(uni(shader,"waterEyePhase"),1,ocean.low.data());
    glUniform1i(uni(shader,"organicOcean"),ocean.curl[3]>1.f);
    glUniform1i(uni(shader,"stratifiedWater"),view.submerged&&ocean.mist[3]<-.5f);
    if(ocean.curl[3]>1.f){
        glUniform3fv(uni(shader,"oceanCurlPhase"),1,ocean.curl.data());
        glUniform4fv(uni(shader,"oceanChopPhase"),1,ocean.chop.data());
        glUniform2f(uni(shader,"oceanFinePhase"),ocean.fineCaustic[0],ocean.fineCaustic[1]);
    }
    glUniform2f(uni(shader,"coastOptics"),ocean.curl[3]>0.f?1.f:0.f,ocean.control[3]);
    if(ocean.curl[3]>0.f&&view.submerged)
        glUniform2f(uni(shader,"causticEyePhase"),ocean.fineCaustic[2],ocean.fineCaustic[3]);
    if(ocean.control[2]>0.f){
        glUniform4fv(uni(shader,"rippleEyePhase"),1,ocean.ripple.data());
        glUniform1f(uni(shader,"rippleFrequency"),ocean.control[0]);
        glUniform1f(uni(shader,"rippleBlend"),ocean.control[1]);
    }
    glUniform1f(uni(shader,"rippleAmount"),ocean.control[2]);
    glUniform1i(uni(shader,"gateLightCount"),std::clamp(view.gateLightCount,0,2));
    for(int i=0;i<std::clamp(view.gateLightCount,0,2);i++)uvec(shader,i?"gateLights[1]":"gateLights[0]",view.gateLights[i]-view.camera);
    if(count){
        glUniform4fv(uni(shader,"lamps"),count,lights);
        glUniform3fv(uni(shader,"lampTint"),count,lightTints);
    }
}

const renderpacket::Frame* Renderer::lastRecordedFrame() const{
    return packetRecorder?packetRecorder->frame():nullptr;
}
void Renderer::packetDraw(const Mesh& mesh,renderpacket::Target target,Vec origin,double scale,double yaw,
                          const Cut* cut,float emissive,float grid,float bias,bool inside,double tilt,double gait){
    renderpacket::MeshDraw item;
    item.geometry=mesh.packetGeometry;item.identity=mesh.packetIdentity;item.target=target;item.state=packetRecorder->state;
    item.localBounds=mesh.localSphere;item.origin=origin;item.scale=scale;item.yaw=yaw;item.pitch=tilt;
    item.gait=gait;item.fog=viewFog;item.emissive=emissive;item.cellGrid=grid;item.lodBias=bias;
    item.elementCount=mesh.vertices;item.indexed=mesh.indexBuffer!=0||(cpuPacketsOnly&&item.geometry&&!item.geometry->indices.empty());
    item.terrain=mesh.terrainSurface;item.twoSidedLeaf=mesh.twoSidedLeaf;item.insideCut=inside&&cut;
    if(cut)item.cut=*cut;
    item.northSkin=northAtlas?renderpacket::NorthSkinSource::Dedicated:renderpacket::NorthSkinSource::FontFallback;
    packetRecorder->mesh(std::move(item));
}
void Renderer::draw(const Mesh& mesh,Vec origin,double scale,double angle,const Cut* cut,float emissive,
                    float cellGrid,float lodBias,bool insideCut,double pitch,double gait){
    if(!mesh.vertices)return;
    const auto sphere=mesh.localSphere.valid && (cut || colorFrustum.valid)?
        viewvisibility::placed(mesh.localSphere,origin,scale,angle,pitch,gait):viewvisibility::Sphere{};
    if(cut && mesh.localSphere.valid){
        // The shader only discards fragments; it never relocates vertices.
        // Include floating-point transform error and owner-normal inset in
        // the enclosing sphere. Intersecting/uncertain meshes keep clipping.
        const double error=32*std::numeric_limits<float>::epsilon()*
            (length(origin-view.camera)+std::abs(scale)*
             (length(mesh.localSphere.center)+mesh.localSphere.radius+std::abs(gait)));
        const auto relation=viewvisibility::cutRelation(sphere,cut->lo,cut->hi,
            std::abs(cut->ownerInset)+error);
        if((insideCut && relation==viewvisibility::CutRelation::Outside) ||
           (!insideCut && relation==viewvisibility::CutRelation::Inside)){
            if(horizon::profile.enabled)++horizon::profile.cutDrawRejected;
            return;
        }
        if((insideCut && relation==viewvisibility::CutRelation::Inside) ||
           (!insideCut && relation==viewvisibility::CutRelation::Outside)){
            cut=nullptr;
            if(horizon::profile.enabled)++horizon::profile.cutShaderElided;
        }
    }
    // This only suppresses an off-camera draw. GPU buffers, gameplay, and
    // the separate canopy/creature shadow passes remain unchanged.
    if(!cut && width_>0 && height_>0 && mesh.localSphere.valid &&
       !viewvisibility::visible(sphere,colorFrustum))return;
    if(packetRecorder)packetDraw(mesh,renderpacket::Target::Scene,origin,scale,angle,cut,emissive,cellGrid,lodBias,insideCut,pitch,gait);
    if(cpuPacketsOnly)return;
    const int index=(logarithmicDepth?2:0)+(cut?1:0);
    const unsigned shader=worldPrograms[index];
    auto& state=fieldState[index];
    if(activeField!=shader){
        glUseProgram(shader);
        activeField=shader;
    }
    if(!state.configured){
        configureField(shader);
        state.configured=true;
    }
    const bool fresh=!state.hasPose;
    if(fresh || state.fog!=viewFog){glUniform1f(uni(shader,"fog"),viewFog);state.fog=viewFog;}
    if(fresh || state.origin!=origin){
        const Vec relative=origin-view.camera;
        const Vec high{float(relative.x),float(relative.y),float(relative.z)};
        // Recover the sub-micrometer camera position after subtracting from
        // a chunk vertex whose local coordinate may be several meters away.
        uvec(shader,"origin",high);
        uvec(shader,"originRemainder",relative-high);
        uvec(shader,"terrainOrigin",origin);
        // Modulo in double before upload; world phase stays stable even
        // where float absolute coordinates cannot distinguish millimetres.
        uvec(shader,"fractalGrainOrigin",origin-Vec{std::floor(origin.x),std::floor(origin.y),std::floor(origin.z)});
        state.origin=origin;
    }
    if(fresh || state.terrain!=mesh.terrainSurface){
        glUniform1i(uni(shader,"terrainSurface"),mesh.terrainSurface);state.terrain=mesh.terrainSurface;
    }
    if(fresh || state.twoSidedLeaf!=mesh.twoSidedLeaf){
        glUniform1i(uni(shader,"twoSidedLeaf"),mesh.twoSidedLeaf);state.twoSidedLeaf=mesh.twoSidedLeaf;
    }
    if(fresh || state.scale!=scale){glUniform1f(uni(shader,"scale"),scale);state.scale=scale;}
    if(fresh || state.angle!=angle){
        glUniform2f(uni(shader,"rotation"),std::cos(angle),std::sin(angle));state.angle=angle;
    }
    if(fresh || state.pitch!=pitch){
        glUniform2f(uni(shader,"tilt"),std::cos(pitch),std::sin(pitch));state.pitch=pitch;
    }
    if(fresh || state.gait!=gait){glUniform1f(uni(shader,"gait"),gait);state.gait=gait;}
    if(fresh || state.emissive!=emissive){glUniform1f(uni(shader,"emissive"),emissive);state.emissive=emissive;}
    if(fresh || state.grid!=cellGrid){glUniform1f(uni(shader,"cellGrid"),cellGrid);state.grid=cellGrid;}
    if(fresh || state.bias!=lodBias){glUniform1f(uni(shader,"lodBias"),lodBias);state.bias=lodBias;}
    if(cut){
        const int mode=insideCut?2:1;
        if(fresh || state.cutMode!=mode){glUniform1i(uni(shader,"cut"),mode);state.cutMode=mode;}
        if(fresh || state.cut.lo!=cut->lo || state.cut.hi!=cut->hi || state.cut.ownerInset!=cut->ownerInset){
            uvec(shader,"cutLo",cut->lo-view.camera);uvec(shader,"cutHi",cut->hi-view.camera);
            glUniform1f(uni(shader,"cutOwnerInset"),cut->ownerInset);
            state.cut=*cut;
        }
    }
    state.hasPose=true;
    glBindVertexArray(mesh.vao);
    if(mesh.indexBuffer)glDrawElements(Triangles,mesh.vertices,0x1405,nullptr);
    else glDrawArrays(Triangles,0,mesh.vertices);
}
void Renderer::glyph(float x,float y,float w,float h,int character,Color tint,bool menu) {
    const int c=std::clamp(character-32,0,95);
    const float u=float(c%16)/16,v=float(c/16)/6;
    const float u2=u+1.f/16,v2=v+1.f/6;
    auto add=[&](float X,float Y,float Uv,float Vv){
        hud.push_back({X,Y,Uv,Vv,tint.r,tint.g,tint.b,tint.a,menu?2.0f:float(character!=0)});
    };
    add(x,y,u,v);add(x+w,y,u2,v);add(x+w,y+h,u2,v2);
    add(x,y,u,v);add(x+w,y+h,u2,v2);add(x,y+h,u,v2);
}
void Renderer::rect(float x,float y,float w,float h,Color color){glyph(x,y,w,h,0,color);}
void Renderer::translucent(bool enabled){
    if(packetRecorder){
        packetRecorder->state.blend=enabled?renderpacket::BlendMode::StraightAlpha:renderpacket::BlendMode::Disabled;
        packetRecorder->state.depthWrite=!enabled;
    }
    if(cpuPacketsOnly)return;
    if(enabled){glEnable(Blend);glBlendFunc(0x0302,0x0303);glDepthMask(0);}
    else {glDepthMask(1);glDisable(Blend);}
}
void Renderer::overlay(bool enabled){
    if(packetRecorder)packetRecorder->state.depthTest=!enabled;
    if(cpuPacketsOnly)return;
    if(enabled)glDisable(Depth);else glEnable(Depth);
}
void Renderer::faceCulling(bool enabled){
    if(packetRecorder)packetRecorder->state.cullBack=enabled;
    if(cpuPacketsOnly)return;
    if(enabled)glEnable(CullFace);else glDisable(CullFace);
}
void Renderer::distanceFog(double distance){viewFog=distance;}
void Renderer::vellum(float x,float y,float w,float h,Color color){
    const auto add=[&](float X,float Y,float u,float v){
        hud.push_back({x+X*w,y+Y*h,u,v,color.r,color.g,color.b,color.a,3});
    };
    add(0,0,0,0);add(1,0,1,0);add(1,1,1,1);
    add(0,0,0,0);add(1,1,1,1);add(0,1,0,1);
}
void Renderer::diamond(float x,float y,float w,float h,Color color){
    const auto add=[&](float px,float py){hud.push_back({px,py,0,0,color.r,color.g,color.b,color.a,0});};
    add(x,y-h);add(x+w,y);add(x,y+h);
    add(x,y-h);add(x,y+h);add(x-w,y);
}
void Renderer::line(float x,float y,float w,float h,Color color){rect(x,y,w,h,color);}
namespace {
// The shipped font atlases are ASCII. Decode UTF-8 once for both layout
// and drawing; fold common typography to glyphs present in those atlases.
unsigned char hudLetter(std::string_view& text){
    const auto first=static_cast<unsigned char>(text.front());
    text.remove_prefix(1);
    if(first<128)return first>=32&&first<=126?first:' ';
    const int n=first>=0xc2&&first<=0xdf?1:first>=0xe0&&first<=0xef?2:first>=0xf0&&first<=0xf4?3:0;
    if(n==0||text.size()<std::size_t(n))return '?';
    unsigned code=first&((1u<<(6-n))-1u);
    for(int i=0;i<n;++i){
        const auto b=static_cast<unsigned char>(text[i]);
        if((b&0xc0u)!=0x80u)return '?';
        code=(code<<6u)|(b&0x3fu);
    }
    if((n==2&&code<0x800)||(n==3&&code<0x10000)||
       (code>=0xd800&&code<=0xdfff)||code>0x10ffff)return '?';
    text.remove_prefix(n);
    switch(code){
        case 0xa0: case 0x202f: return ' ';
        case 0x2018: case 0x2019: case 0x02bc: return 39;
        case 0x201c: case 0x201d: return '"';
        case 0x2010: case 0x2011: case 0x2013: case 0x2014: case 0x2212: return '-';
        case 0x2022: case 0xb7: return '*';
        case 0xd7: return 'x';
        default: return '?';
    }
}
}
float Renderer::textWidth(std::string_view value,float scale) const{
    std::size_t count=0;
    while(!value.empty()){hudLetter(value);++count;}
    return float(count)*13.f*scale;
}
void Renderer::text(float x,float y,std::string_view value,Color tint,float scale) {
    while(!value.empty()) {
        const auto letter=hudLetter(value);
        if(letter!=' ')glyph(x,y,16*scale,30*scale,letter,tint);
        x+=13*scale;
    }
}
void Renderer::title(float x,float y,std::string_view value,Color tint,float scale){
    while(!value.empty()){
        const auto letter=hudLetter(value);
        const float advance=(letter==' '?9:std::string_view("!iIl.,:;'").find(letter)!=std::string_view::npos?8:
            std::string_view("MWmw").find(letter)!=std::string_view::npos?23:
            letter>='A' && letter<='Z'?17:14)*scale;
        if(letter!=' '){
            const float left=x+advance/2-12*scale;
            glyph(left+1,y+1,24*scale,34*scale,letter,{0.09f,0.045f,0.02f},true);
            glyph(left,y,24*scale,34*scale,letter,tint,true);
        }
        x+=advance;
    }
}
void Renderer::finishHud() {
    if(cpuPacketsOnly){
        const int antiAlias=!msActive&&graphics_.aa>=2?1:graphics_.aa;
        if(scaledScene)packetRecorder->record(renderpacket::PostPass{width_,height_,sceneWidth,sceneHeight,
            activeSamples(),antiAlias,msActive,logarithmicDepth,graphics_});
        finishPacketHud();
        return;
    }
    if(scaledScene){
        if(msActive){
            glBindFramebuffer(ReadFramebuffer,msTarget);glBindFramebuffer(DrawFramebuffer,sceneTarget);
            glBlitFramebuffer(0,0,sceneWidth,sceneHeight,0,0,sceneWidth,sceneHeight,0x4000|0x0100,0x2600);
        }
        {
            glBindFramebuffer(Framebuffer,0);glViewport(0,0,width_,height_);
            glDisable(Depth);glDisable(Blend);glDisable(CullFace);glUseProgram(postProgram);
            glActiveTexture(0x84c5);glBindTexture(Texture,sceneColor);
            glActiveTexture(0x84c6);glBindTexture(Texture,sceneDepth);
            auto& prior=postUniforms;
            const bool first=!prior.configured;
            if(first){
                glUniform1i(uni(postProgram,"scene"),5);
                glUniform1i(uni(postProgram,"sceneDepth"),6);
            }
            if(first || prior.logarithmic!=logarithmicDepth || prior.near!=view.near ||
               prior.far!=view.far || prior.fov!=view.fov ||
               prior.width!=width_ || prior.height!=height_){
                glUniform1i(uni(postProgram,"logDepth"),logarithmicDepth);
                glUniform1f(uni(postProgram,"nearPlane"),view.near);
                glUniform1f(uni(postProgram,"farPlane"),view.far);
                glUniform1f(uni(postProgram,"aspect"),double(width_)/height_);
                glUniform1f(uni(postProgram,"fov"),view.fov);
                prior.logarithmic=logarithmicDepth;prior.near=view.near;prior.far=view.far;prior.fov=view.fov;
            }
            if(first || prior.sceneWidth!=sceneWidth || prior.sceneHeight!=sceneHeight){
                glUniform2f(uni(postProgram,"texel"),1.f/sceneWidth,1.f/sceneHeight);
                prior.sceneWidth=sceneWidth;prior.sceneHeight=sceneHeight;
            }
            if(first || prior.width!=width_ || prior.height!=height_){
                glUniform2f(uni(postProgram,"outputTexel"),1.f/width_,1.f/height_);
                prior.width=width_;prior.height=height_;
            }
            if(first || prior.settings!=graphics_){
                glUniform1i(uni(postProgram,"occlusion"),graphics_.occlusion);
                glUniform1i(uni(postProgram,"hdr"),graphics_.hdr);
                glUniform1i(uni(postProgram,"bloomQuality"),graphics_.bloomQuality);
                glUniform1f(uni(postProgram,"exposure"),std::array<float,5>{.65f,.8f,1.f,1.25f,1.5f}[graphics_.exposure]);
                glUniform1f(uni(postProgram,"bloomThreshold"),std::array<float,5>{.40f,.53f,.66f,.80f,1.f}[graphics_.bloomThreshold]);
                glUniform1i(uni(postProgram,"bloom"),graphics_.bloom);
                glUniform1i(uni(postProgram,"sharpenMode"),graphics_.sharpen);
                glUniform1i(uni(postProgram,"grainMode"),graphics_.grain);
                glUniform1i(uni(postProgram,"vignetteMode"),graphics_.vignette);
                glUniform1i(uni(postProgram,"dofMode"),graphics_.depthOfField);
                glUniform1i(uni(postProgram,"debandMode"),graphics_.deband);
                glUniform1i(uni(postProgram,"toneMode"),graphics_.toneCurve);
                glUniform1f(uni(postProgram,"aoStrength"),.5f*graphics_.aoPower);
                glUniform1f(uni(postProgram,"aoScale"),.5f*graphics_.aoRadius);
                glUniform1f(uni(postProgram,"bloomIntensity"),.5f*graphics_.bloomPower);
                glUniform1f(uni(postProgram,"bloomSpread"),
                    std::array<float,4>{.70f,1.f,1.5f,2.f}[graphics_.bloomRadius]);
                glUniform1f(uni(postProgram,"saturationScale"),1.f+.15f*(graphics_.saturation-2));
                glUniform1f(uni(postProgram,"contrastScale"),1.f+.15f*(graphics_.contrast-2));
                glUniform1f(uni(postProgram,"gammaScale"),1.f+.12f*(graphics_.gamma-2));
                glUniform1f(uni(postProgram,"warmShift"),.035f*(graphics_.temperature-2));
                prior.settings=graphics_;
            }
            const int antiAlias=!msActive && graphics_.aa>=2?1:graphics_.aa;
            if(packetRecorder)packetRecorder->record(renderpacket::PostPass{width_,height_,sceneWidth,sceneHeight,
                activeSamples(),antiAlias,msActive,logarithmicDepth,graphics_});
            if(prior.aa!=antiAlias){
                glUniform1i(uni(postProgram,"aa"),antiAlias);
                prior.aa=antiAlias;
            }
            if(graphics_.grain){
                const auto phase=float(std::fmod(view.effectTime*60.0,4096.));
                if(!prior.phaseSet || prior.phase!=phase){
                    glUniform1f(uni(postProgram,"framePhase"),phase);
                    prior.phase=phase;prior.phaseSet=true;
                }
            }
            prior.configured=true;
            glBindVertexArray(hudVao);glDrawArrays(Triangles,0,3);
            glBindTexture(Texture,0);glActiveTexture(0x84c5);glBindTexture(Texture,0);glActiveTexture(0x84c0);
        }
    }
    glDisable(Depth);glDisable(CullFace);glEnable(Blend);glUseProgram(hudProgram);
    if(hudUniformWidth!=width_ || hudUniformHeight!=height_){
        glUniform2f(uni(hudProgram,"size"),width_,height_);
        hudUniformWidth=width_;hudUniformHeight=height_;
    }
    if(!hudSamplersConfigured){
        glUniform1i(uni(hudProgram,"atlas"),0);
        glUniform1i(uni(hudProgram,"menuAtlas"),1);
        hudSamplersConfigured=true;
    }
    glActiveTexture(0x84c0);glBindTexture(Texture,font);
    glActiveTexture(0x84c1);glBindTexture(Texture,menuFont);
    glBindVertexArray(hudVao);glBindBuffer(ArrayBuffer,hudBuffer);
    const auto bytes=hud.size()*sizeof(HudVertex);
    if(bytes>hudCapacity){
        hudCapacity=std::max<std::size_t>(65536,hudCapacity*2);
        while(hudCapacity<bytes)hudCapacity*=2;
        glBufferData(ArrayBuffer,hudCapacity,nullptr,Stream);
    }
    if(bytes)glBufferSubData(ArrayBuffer,0,bytes,hud.data());
    glDrawArrays(Triangles,0,int(hud.size()));
    if(packetRecorder)finishPacketHud();
    frameFences[frameIndex]=glFenceSync(0x9117,0);
    if(!frameFences[frameIndex]){
        if(horizon::profile.enabled)++horizon::profile.fenceCreationFailures;
        horizon::Scope timing(horizon::GpuFenceDrain);
        glFinish();
    }
    frameIndex=(frameIndex+1)%frameFences.size();
}
void Renderer::finishPacketHud(){
    renderpacket::HudPass pass;
    pass.atlases=packetHudAtlases;
    pass.state=packetRecorder->state;pass.state.depthTest=false;pass.state.cullBack=false;
    pass.state.blend=renderpacket::BlendMode::StraightAlpha;
    pass.triangles.reserve(hud.size());
    for(const auto& v:hud)pass.triangles.push_back({v.x,v.y,v.u,v.v,v.r,v.g,v.b,v.a,v.font});
    packetRecorder->state=pass.state;
    packetRecorder->record(std::move(pass));
    packetRecorder->finish();
}
void Renderer::settle(){if(!cpuPacketsOnly)glFinish();}
void Renderer::screenshot(const std::filesystem::path& file) const {
    if(cpuPacketsOnly)throw std::runtime_error("Packet-only Renderer has no framebuffer.");
    if(width_<=0||height_<=0)throw std::runtime_error("Cannot capture an empty drawable.");
    std::vector<B> pixels(std::size_t(width_)*height_*3);
    constexpr std::array<U,4> pack{0x0d05,0x0d02,0x0d03,0x0d04};
    std::array<I,pack.size()> original{};
    for(std::size_t i=0;i<pack.size();++i){
        glGetIntegerv(pack[i],&original[i]);
        glPixelStorei(pack[i],i==0?1:0);
    }
    glReadPixels(0,0,width_,height_,RGB,Byte,pixels.data());
    for(std::size_t i=0;i<pack.size();++i)glPixelStorei(pack[i],original[i]);
    std::ofstream output(file,std::ios::binary);
    output<<"P6\n"<<width_<<" "<<height_<<"\n255\n";
    const auto stride=std::size_t(width_)*3;
    for(int row=height_-1;row>=0;--row)
        output.write(reinterpret_cast<char*>(pixels.data()+std::size_t(row)*stride),stride);
    output.close();
    if(!output)throw std::runtime_error("Could not write screenshot: "+file.string());
}

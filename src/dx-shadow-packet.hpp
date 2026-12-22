#pragma once
// Separate from the scene archive: these are actual submitted caster
// commands and dependency descriptors, never captured depth textures.
#include "dx-frame.hpp"
#include "render-command-packet.hpp"
#include <bit>
#include <istream>
#include <ostream>
#include <stdexcept>

namespace dxshadow {
using Target=renderpacket::Target;
using Action=renderpacket::ShadowPass::Action;
inline constexpr unsigned MaxVertices=6'000'000,MaxCasters=24'000,MaxAtlas=4096;
inline void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
struct AtlasKey {
    Target target{};
    Vec center{},sun{},right{},up{};
    double radius{},depthRange{};
    int atlasSize{};
    std::uint64_t revision{};
    bool operator==(const AtlasKey&) const=default;
};
struct Position { float x,y,z; }; // already relative to atlas center, never world float
static_assert(sizeof(Position)==12&&std::is_trivially_copyable_v<Position>);
struct Caster {
    Vec origin{};
    double scale=1,yaw{},pitch{};
    std::uint32_t first{},count{};
    bool originallyIndexed{};
};
struct Pass {
    AtlasKey key{};
    bool reuse{};
    std::vector<Caster> casters;
    std::vector<Position> triangles;
};
struct Frame {
    Vec eye{};
    unsigned filter{};
    float weight{};
    std::vector<Pass> passes;
};
// Consumer-owned provenance: set only after rendering a real depth atlas.
// Include allocation/device generation when caching in a native renderer;
// clear the key whenever the corresponding resource/fence is invalidated.
inline bool reusable(const Pass& pass,const std::optional<AtlasKey>& actualResident) {
    return pass.reuse&&actualResident&&*actualResident==pass.key;
}
inline bool finiteExtent(double x){return std::isfinite(x)&&x>=.000001&&x<=16384.;}
inline void validate(const AtlasKey& k){
    require(k.target==Target::CanopyDepth||k.target==Target::CreatureDepth,"invalid shadow target");
    require(dxframe::finite(k.center)&&std::abs(k.center.x)<=1.e9&&std::abs(k.center.y)<=1.e9&&std::abs(k.center.z)<=1.e9&&
        finiteExtent(k.radius)&&finiteExtent(k.depthRange)&&k.atlasSize>0&&unsigned(k.atlasSize)<=MaxAtlas,"invalid shadow extent");
    const auto unit=[](Vec p){return dxframe::finite(p)&&std::abs(dot(p,p)-1.)<.002;};
    require(unit(k.sun)&&unit(k.right)&&unit(k.up)&&std::abs(dot(k.sun,k.right))<.002&&
        std::abs(dot(k.sun,k.up))<.002&&length(cross(k.sun,k.right)-k.up)<.003,"invalid shadow basis");
}
inline void validate(const Frame& f){
    require(dxframe::finite(f.eye)&&std::abs(f.eye.x)<=1.e9&&std::abs(f.eye.y)<=1.e9&&std::abs(f.eye.z)<=1.e9&&
        f.filter<=3&&f.weight>=0.f&&f.weight<=1.f&&f.passes.size()<=2,"invalid shadow frame");
    unsigned seen=0;std::uint64_t totalV=0,totalD=0;
    for(const auto& p:f.passes){
        validate(p.key);
        const unsigned bit=p.key.target==Target::CanopyDepth?1u:2u;
        require(!(seen&bit)&&(bit!=2||seen==1),"invalid shadow order or duplicate map");seen|=bit;
        require(!p.reuse||(bit==1&&p.casters.empty()&&p.triangles.empty()),"invalid shadow reuse");
        totalV+=p.triangles.size();totalD+=p.casters.size();
        require(totalV<=MaxVertices&&totalD<=MaxCasters,"shadow capture exceeds bounded budget");
        std::size_t cursor=0;
        for(const auto& draw:p.casters){
            require(draw.first==cursor&&draw.count&&draw.count%3==0&&draw.count<=p.triangles.size()-cursor&&
                dxframe::finite(draw.origin)&&std::abs(draw.origin.x)<=1.e9&&std::abs(draw.origin.y)<=1.e9&&std::abs(draw.origin.z)<=1.e9&&
                finiteExtent(draw.scale)&&std::isfinite(draw.yaw)&&std::isfinite(draw.pitch),"invalid shadow caster");
            cursor+=draw.count;
        }
        require(cursor==p.triangles.size(),"shadow triangle count mismatch");
        for(const auto& v:p.triangles)
            require(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&
                std::abs(v.x)<=1.e7f&&std::abs(v.y)<=1.e7f&&std::abs(v.z)<=1.e7f,"invalid transformed shadow vertex");
    }
}
inline AtlasKey key(const renderpacket::ShadowPass& p){
    return {p.target,p.center,p.sun,p.right,p.up,p.radius,p.depthRange,p.atlasSize,p.revision};
}
inline Frame fromFrame(const renderpacket::Frame& f){
    require(f.complete,"unsealed shadow frame");
    Frame out{f.view.camera,unsigned(f.settings.shadowFilter),f.view.shadowWeight,{}};
    bool open=false,terminal=false,reuse=false;
    std::uint64_t vertices=0,casters=0;
    for(const auto& item:f.commands){
        if(const auto* event=std::get_if<renderpacket::ShadowPass>(&item)){
            require(!terminal,"shadow after terminal frame stage");
            if(event->action==Action::End){
                require(open&&out.passes.back().key.target==event->target,"mismatched shadow end");
                open=false;continue;
            }
            require(!open&&out.passes.size()<2&&
                (event->action==Action::Begin||event->action==Action::Reuse),"invalid shadow begin or reuse");
            const bool reused=event->action==Action::Reuse;
            auto k=key(*event);validate(k);
            out.passes.push_back({k,reused,{},{}});
            open=!reused;reuse|=reused;
        }else if(const auto* draw=std::get_if<renderpacket::MeshDraw>(&item)){
            if(draw->target==Target::Scene){require(!open,"scene draw inside shadow pass");continue;}
            require(!terminal&&open&&out.passes.back().key.target==draw->target,"caster outside matching shadow pass");
            // The original depth shader neither applies Cut nor surface gait;
            // fail closed if a later renderer starts supplying either here.
            require(draw->geometry&&draw->elementCount>0&&draw->elementCount%3==0&&
                !draw->cut&&draw->gait==0.&&draw->state.depthTest&&draw->state.depthWrite&&
                !draw->state.cullBack&&draw->state.compare==renderpacket::DepthCompare::Less,"unsupported or missing shadow caster");
            vertices+=unsigned(draw->elementCount);++casters;
            require(vertices<=MaxVertices&&casters<=MaxCasters,"shadow capture exceeds caster budget");
            auto& dest=out.passes.back();
            const auto& mesh=*draw->geometry;
            const auto n=std::size_t(draw->elementCount);
            require((draw->indexed?mesh.indices.size():mesh.vertices.size())==n,"shadow caster count differs from submission");
            Caster d{draw->origin,draw->scale,draw->yaw,draw->pitch,std::uint32_t(dest.triangles.size()),
                std::uint32_t(n),draw->indexed};
            for(std::size_t i=0;i<n;++i){
                const auto at=draw->indexed?mesh.indices[i]:i;
                require(at<mesh.vertices.size(),"shadow caster index invalid");
                const auto& v=mesh.vertices[at];
                const auto local=dxframe::orientCaptured({v.x,v.y,v.z},d.yaw,d.pitch)*d.scale+(d.origin-dest.key.center);
                require(dxframe::finite(local)&&std::abs(local.x)<=1.e7&&std::abs(local.y)<=1.e7&&std::abs(local.z)<=1.e7,"unrepresentable shadow position");
                dest.triangles.push_back({float(local.x),float(local.y),float(local.z)});
            }
            dest.casters.push_back(d);
        }else{
            require(!open,"non-shadow pass during shadow commands");
            if(std::holds_alternative<renderpacket::PostPass>(item)||std::holds_alternative<renderpacket::HudPass>(item))terminal=true;
        }
    }
    require(!open&&reuse==f.requiresCachedCanopy,"unfinished shadow pass or incorrect cache provenance");
    validate(out);return out;
}
// D3D depth is [0,1], whereas the source GL vertex emits [-1,1] NDC.
// D3D viewport has top-left origin, so receiver UV.y FLIPS the light-up
// coordinate. Camera and atlas-center subtraction is done before narrowing.
inline Vec clipFromCenter(const AtlasKey& k,Vec rel){
    return {dot(rel,k.right)/k.radius,dot(rel,k.up)/k.radius,.5-dot(rel,k.sun)/(2.*k.depthRange)};
}
inline Vec receiverUv(const AtlasKey& k,Vec eye,Vec eyeRelative){
    const auto clip=clipFromCenter(k,eyeRelative+(eye-k.center));
    return {.5+.5*clip.x,.5-.5*clip.y,clip.z};
}
inline std::array<double,2> receiverSlope(const AtlasKey& k,Vec n){
    const double nz=dot(n,k.sun),safe=std::copysign(std::max(std::abs(nz),.15),nz==0.?1.:nz);
    const double f=k.radius/(k.depthRange*safe);
    return {dot(n,k.right)*f,-dot(n,k.up)*f};
}
struct alignas(16) Constants {
    float eyeMinusCenter[4]{},rightAndRadius[4]{},upAndDepthRange[4]{},sunAndInvAtlas[4]{};
};
static_assert(sizeof(Constants)==64);
#if defined(__clang__)
static_assert(__builtin_offsetof(Constants,sunAndInvAtlas)==48);
#else
static_assert(offsetof(Constants,sunAndInvAtlas)==48);
#endif
inline Constants constants(const AtlasKey& k,Vec eye){
    validate(k);require(dxframe::finite(eye)&&std::abs(eye.x)<=1.e9&&std::abs(eye.y)<=1.e9&&std::abs(eye.z)<=1.e9,"invalid shadow constants eye");
    const auto off=eye-k.center;
    const auto pack=[](float (&f)[4],Vec v,double w){f[0]=float(v.x);f[1]=float(v.y);f[2]=float(v.z);f[3]=float(w);};
    Constants c{};
    pack(c.eyeMinusCenter,off,0.);pack(c.rightAndRadius,k.right,k.radius);
    pack(c.upAndDepthRange,k.up,k.depthRange);pack(c.sunAndInvAtlas,k.sun,1./k.atlasSize);
    return c;
}

// Bounded little-endian sidecar; no ABI casts for command metadata. A caller
// can keep this separate from any dx-replay archive regardless of its version.
static_assert(std::endian::native==std::endian::little);
inline constexpr std::uint64_t MaxSidecarBytes=80'000'000;
struct Output {
    std::ostream& out;
    template<class T>void put(T value){
        static_assert(std::is_arithmetic_v<T>);
        out.write(reinterpret_cast<const char*>(&value),sizeof value);
    }
    void vec(Vec v){put(v.x);put(v.y);put(v.z);}
};
struct Input {
    std::istream& in;
    std::uint64_t left;
    void bytes(char* p,std::uint64_t n){
        require(n<=left&&bool(in.read(p,std::streamsize(n))),"truncated shadow sidecar");
        left-=n;
    }
    template<class T>T get(){
        static_assert(std::is_arithmetic_v<T>);
        T t{};bytes(reinterpret_cast<char*>(&t),sizeof t);return t;
    }
    Vec vec(){return {get<double>(),get<double>(),get<double>()};}
};
inline std::uint64_t wireSize(const Frame& frame){
    constexpr std::uint64_t frameBytes=8+24+4+4+4,passBytes=2+96+16+4+8+8,casterBytes=24+24+8+1;
    std::uint64_t n=frameBytes;
    for(const auto& p:frame.passes)n+=passBytes+std::uint64_t(p.casters.size())*casterBytes+
        std::uint64_t(p.triangles.size())*sizeof(Position);
    return n;
}
inline void write(const Frame& frame,std::ostream& out){
    validate(frame);Output w{out};out.write("SCDXSH01",8);
    w.vec(frame.eye);w.put(std::uint32_t(frame.filter));w.put(frame.weight);w.put(std::uint32_t(frame.passes.size()));
    for(const auto& p:frame.passes){
        const auto& k=p.key;
        w.put(std::uint8_t(k.target==Target::CanopyDepth?1:2));w.put(std::uint8_t(p.reuse));
        w.vec(k.center);w.vec(k.sun);w.vec(k.right);w.vec(k.up);w.put(k.radius);w.put(k.depthRange);
        w.put(std::uint32_t(k.atlasSize));w.put(k.revision);
        w.put(std::uint32_t(p.casters.size()));w.put(std::uint32_t(p.triangles.size()));
        for(const auto& d:p.casters){
            w.vec(d.origin);w.put(d.scale);w.put(d.yaw);w.put(d.pitch);
            w.put(d.first);w.put(d.count);w.put(std::uint8_t(d.originallyIndexed));
        }
        out.write(reinterpret_cast<const char*>(p.triangles.data()),std::streamsize(p.triangles.size()*sizeof(Position)));
    }
    require(bool(out),"shadow sidecar write failed");
}
inline Frame read(std::istream& in,std::uint64_t bytes,bool requireEof=true){
    require(bytes<=MaxSidecarBytes,"shadow sidecar exceeds byte budget");
    Input r{in,bytes};char tag[8];r.bytes(tag,8);
    require(std::string_view(tag,8)=="SCDXSH01","invalid shadow sidecar magic");
    Frame f;f.eye=r.vec();f.filter=r.get<std::uint32_t>();f.weight=r.get<float>();
    const auto passes=r.get<std::uint32_t>();require(passes<=2,"invalid shadow pass count");
    std::uint64_t v=0,d=0;
    for(unsigned j=0;j<passes;++j){
        Pass p;
        const auto kind=r.get<std::uint8_t>(),reuse=r.get<std::uint8_t>();
        require((kind==1||kind==2)&&reuse<=1,"invalid shadow sidecar action");
        p.key.target=kind==1?Target::CanopyDepth:Target::CreatureDepth;p.reuse=reuse!=0;
        p.key.center=r.vec();p.key.sun=r.vec();p.key.right=r.vec();p.key.up=r.vec();
        p.key.radius=r.get<double>();p.key.depthRange=r.get<double>();
        const auto size=r.get<std::uint32_t>();require(size&&size<=MaxAtlas,"invalid shadow atlas side");
        p.key.atlasSize=int(size);p.key.revision=r.get<std::uint64_t>();
        const auto n=r.get<std::uint32_t>(),count=r.get<std::uint32_t>();
        d+=n;v+=count;
        constexpr std::uint64_t casterBytes=24+24+8+1;
        require(d<=MaxCasters&&v<=MaxVertices&&count%3==0&&
            std::uint64_t(n)*casterBytes+std::uint64_t(count)*sizeof(Position)<=r.left,"invalid shadow sidecar counts");
        validate(p.key);
        p.casters.reserve(n);
        for(unsigned i=0;i<n;++i){
            Caster caster;caster.origin=r.vec();caster.scale=r.get<double>();caster.yaw=r.get<double>();caster.pitch=r.get<double>();
            caster.first=r.get<std::uint32_t>();caster.count=r.get<std::uint32_t>();
            const auto indexed=r.get<std::uint8_t>();require(indexed<=1,"invalid shadow index provenance");caster.originallyIndexed=indexed!=0;
            p.casters.push_back(caster);
        }
        p.triangles.resize(count);r.bytes(reinterpret_cast<char*>(p.triangles.data()),std::uint64_t(count)*sizeof(Position));
        f.passes.push_back(std::move(p));
    }
    require(r.left==0&&(!requireEof||in.peek()==std::char_traits<char>::eof()),"trailing shadow sidecar bytes");
    validate(f);return f;
}

// Native consumer installs a typeless depth texture (R24G8_TYPELESS with
// D24_UNORM_S8_UINT DSV/R24_UNORM_X8_TYPELESS SRV), clears depth to 1,
// renders original order with LESS, no culling/color targets, and then
// transitions it to shader-resource state. Use a dedicated shader-visible
// comparison sampler with LESS_EQUAL and linear filtering/clamp, not a
// color lookup. Bind two independently valid atlases (creature optional).
inline constexpr char DepthHlsl[]=R"hlsl(
cbuffer ShadowDepthConstants : register(b0) {
    float4 unusedEyeOffset, rightAndRadius, upAndDepthRange, sunAndInvAtlas;
};
float4 shadowDepthVS(float3 p : POSITION) : SV_POSITION {
    return float4(dot(p,rightAndRadius.xyz)/rightAndRadius.w,
                  dot(p,upAndDepthRange.xyz)/upAndDepthRange.w,
                  .5-dot(p,sunAndInvAtlas.xyz)/(2.*upAndDepthRange.w),1.);
}
)hlsl";
inline constexpr char SamplingHlsl[]=R"hlsl(
struct CapturedShadowAtlas {
    float4 eyeMinusCenter, rightAndRadius, upAndDepthRange, sunAndInvAtlas;
};
float3 capturedShadowUV(float3 relativePoint,CapturedShadowAtlas s) {
    float3 p=relativePoint+s.eyeMinusCenter.xyz;
    return float3(.5+dot(p,s.rightAndRadius.xyz)/(2.*s.rightAndRadius.w),
                  .5-dot(p,s.upAndDepthRange.xyz)/(2.*s.rightAndRadius.w),
                  .5-dot(p,s.sunAndInvAtlas.xyz)/(2.*s.upAndDepthRange.w));
}
float capturedShadowTap(Texture2D<float> map,SamplerComparisonState cmp,float3 uv,float2 delta,float2 slope,float bias){
    return map.SampleCmpLevelZero(cmp,uv.xy+delta,uv.z+dot(slope,delta)-bias);
}
float capturedShadowFilter(Texture2D<float> map,SamplerComparisonState cmp,
        float3 relativePoint,float3 normal,CapturedShadowAtlas s,int quality){
    float3 uv=capturedShadowUV(relativePoint,s);
    float2 card=abs(uv.xy-.5);
    float edge=1.-smoothstep(.43,.49,max(card.x,card.y));
    if(edge<=0.||uv.z<=0.||uv.z>=1.)return 1.;
    float radius=s.rightAndRadius.w,range=s.upAndDepthRange.w,texel=s.sunAndInvAtlas.w;
    float nz=dot(normal,s.sunAndInvAtlas.xyz);
    float safe=(nz<0.?-1.:1.)*max(abs(nz),.15);
    float2 slope=float2(dot(normal,s.rightAndRadius.xyz),-dot(normal,s.upAndDepthRange.xyz))*(radius/range)/safe;
    float bias=1.05*(abs(slope.x)+abs(slope.y))*texel+max(4./16777216.,.18*radius*texel/range);
    float total=0.,weights=0.;
    if(quality<=0)total=capturedShadowTap(map,cmp,uv,float2(0.,0.),slope,bias);
    else if(quality==1){
        [unroll] for(int j=-1;j<=1;j+=2) [unroll] for(int i=-1;i<=1;i+=2)
            total+=.25*capturedShadowTap(map,cmp,uv,float2(i,j)*(.65*texel),slope,bias);
    }else{
        int k=quality>=3?2:1;
        [loop] for(int y=-k;y<=k;++y) [loop] for(int x=-k;x<=k;++x){
            float w=rcp(1.+float(x*x+y*y)*.35);
            total+=w*capturedShadowTap(map,cmp,uv,float2(x,y)*texel,slope,bias);weights+=w;
        }
        total/=weights;
    }
    return lerp(1.,total,edge);
}
float capturedDirectSun(Texture2D<float> canopy,Texture2D<float> creature,SamplerComparisonState cmp,
        bool canopyReady,bool creatureReady,CapturedShadowAtlas treeAtlas,CapturedShadowAtlas actorAtlas,
        float3 relativePoint,float3 normal,int quality){
    if(!canopyReady)return 1.;
    float tree=capturedShadowFilter(canopy,cmp,relativePoint,normal,treeAtlas,quality);
    if(!creatureReady||tree<=0.)return tree;
    return min(tree,capturedShadowFilter(creature,cmp,relativePoint,normal,actorAtlas,min(quality,1)));
}
)hlsl";
} // namespace dxshadow

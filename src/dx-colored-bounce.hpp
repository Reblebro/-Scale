#pragma once
// Camera-relative, bounded tiled light lists for the native DX12 scene.
// No save format or GL rendering changes. Source lights are the actual View
// lamps/gates/relics and actual emissive Lamp vertices, not fabricated probes.
#include "dx-replay.hpp"
namespace dxlight {
inline constexpr unsigned Columns=16,Rows=9,TileCount=Columns*Rows,MaxLights=20;
using F4=std::array<float,4>;
struct alignas(16) Grid {
    std::array<F4,MaxLights> sources{},colors{};
    std::array<std::array<std::uint32_t,4>,TileCount/4> masks{};
    F4 limits{}; // scene width,height, source count, enabled
    F4 temporal{}; // jitter X/Y in render pixels, actual input W/H
};
struct alignas(256) Frame { dxframe::ReplayFrameConstants base; Grid grid; };
static_assert(sizeof(Grid)==1248);
static_assert(sizeof(Frame)==2048);
#if defined(__clang__)
static_assert(__builtin_offsetof(Frame,grid)==768);
#else
static_assert(offsetof(Frame,grid)==768);
#endif
struct Bounds {int x0{},y0{},x1{-1},y1{-1};};
inline Bounds projectSphere(const View& view,unsigned w,unsigned h,Vec center,double radius){
    if(!w||!h||!dxframe::finite(center)||!std::isfinite(radius)||radius<=0.)return {};
    const double x=dot(center,view.right),y=dot(center,view.up),z=dot(center,view.forward);
    if(z+radius<=view.near)return {};
    if(z-radius<=view.near)return {0,0,int(Columns)-1,int(Rows)-1};
    const double f=view.fov,asp=double(w)/h;
    double u0=1.e30,u1=-1.e30,v0=1.e30,v1=-1.e30;
    // Project the enclosing camera-space cube, conservative for spheres.
    for(double zz:{z-radius,z+radius})
        for(double xx:{x-radius,x+radius})
            for(double yy:{y-radius,y+radius}){
                const double u=.5+.5*xx*f/(asp*zz),v=.5-.5*yy*f/zz;
                u0=std::min(u0,u);u1=std::max(u1,u);v0=std::min(v0,v);v1=std::max(v1,v);
            }
    if(u1<0.||u0>1.||v1<0.||v0>1.)return {};
    const auto cell=[](double v,unsigned n){return std::clamp(int(std::floor(std::clamp(v,0.,1.)*n)),0,int(n)-1);};
    return {cell(u0,Columns),cell(v0,Rows),cell(u1,Columns),cell(v1,Rows)};
}
inline void admit(Grid& g,const View& v,unsigned w,unsigned h,unsigned i,Vec p,double radius,Color c,float power){
    if(i>=MaxLights||!std::isfinite(radius)||radius<=0.||!dxframe::finite(p)||!std::isfinite(power)||power<=0.||!std::isfinite(c.r)||!std::isfinite(c.g)||!std::isfinite(c.b))return;
    g.sources[i]={float(p.x),float(p.y),float(p.z),float(radius)};
    g.colors[i]={std::clamp(c.r,0.f,4.f),std::clamp(c.g,0.f,4.f),std::clamp(c.b,0.f,4.f),std::clamp(power,0.f,3.f)};
    g.limits[2]=std::max(g.limits[2],float(i+1));
    const Bounds b=projectSphere(v,w,h,p,radius);
    for(int y=b.y0;y<=b.y1;++y)for(int x=b.x0;x<=b.x1;++x){
        const auto t=unsigned(y)*Columns+unsigned(x);g.masks[t/4][t%4]|=1u<<i;
    }
}
inline Vec position(const F4& p){return {p[0],p[1],p[2]};}
inline Grid build(const dxreplay::Archive& a,unsigned w,unsigned h){
    Grid g;
    g.limits={float(w),float(h),0.f,a.detail>=2?1.f:0.f};
    if(!g.limits[3])return g;
    if(a.field){
        const auto& f=*a.field;
        for(unsigned i=0;i<unsigned(std::clamp(f.flags[2],0.f,8.f));++i){
            const auto& p=f.lamps[i];const auto& c=f.tints[i];
            const double radius=p[3]<0.?6.4:std::sqrt(30.303);
            admit(g,a.view,w,h,i,position(p),radius*1.25,{c[0],c[1],c[2]},std::abs(p[3])*.16f);
        }
        for(unsigned i=0;i<unsigned(std::clamp(f.flags[1],0.f,2.f));++i)
            admit(g,a.view,w,h,8+i,position(f.gates[i]),std::sqrt(30.)*1.25,{.13f,.65f,.81f},.22f);
    }
    for(unsigned i=0;i<5;++i){
        const auto& p=a.localLights[i];
        const double r=i==1||i==2?std::sqrt(std::max(0.f,p[3])):p[3];
        const Color color=i==0?Color{.28f,.83f,.76f}:i<=2?Color{1.03f,.49f,.13f}:Color{1.f,.84f,.57f};
        admit(g,a.view,w,h,10+i,position(p),r*(i>=3?2.8:1.55),color,i>=3?.20f*a.crackStrength:.28f);
    }
    // Derive up to five additional reef/light probes from real emissive Lamp
    // geometry. Use one source per actual draw, bounded by spatial extent.
    // Exclude duplicate explicit lamps if their center is already covered.
    unsigned next=15;
    for(std::size_t i=0;i<a.draws.size()&&next<MaxLights;++i){
        const auto& d=a.draws[i];if(!(d.emissive>.05f)||i>=a.scene.packets.size())continue;
        const auto& packet=a.scene.packets[i];
        if(std::uint64_t(packet.firstIndex)+packet.indexCount>a.scene.mesh.indices.size())continue;
        Vec sum{},lo{1.e20,1.e20,1.e20},hi{-1.e20,-1.e20,-1.e20},rgb{};
        unsigned count=0;
        for(std::size_t j=packet.firstIndex;j<std::size_t(packet.firstIndex)+packet.indexCount;++j){
            const auto index=a.scene.mesh.indices[j];if(index>=a.scene.mesh.vertices.size())continue;
            const auto& v=a.scene.mesh.vertices[index];
            if(int(v.material)!=Lamp)continue;
            Vec p{v.position[0],v.position[1],v.position[2]};
            if(!dxframe::finite(p))continue;
            sum=sum+p;rgb=rgb+Vec{v.color[0],v.color[1],v.color[2]};++count;
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        if(!count)continue;
        const Vec p=sum/double(count);const Vec c=rgb/double(count);
        const double scale=std::max(1.e-5,a.view.detailBody);
        const double r=std::clamp(length(hi-lo)*2.2,scale*.12,std::max(scale*.12,3.0));
        bool duplicate=false;
        for(unsigned j=0;j<next;++j)
            if(g.sources[j][3]>0&&length(position(g.sources[j])-p)<std::min(r*.4,double(g.sources[j][3])*.08))duplicate=true;
        if(duplicate)continue;
        admit(g,a.view,w,h,next++,p,r,{float(c.x),float(c.y),float(c.z)},std::min(1.1f,d.emissive*.44f));
    }
    return g;
}
inline unsigned mask(const Grid& g,unsigned x,unsigned y){
    const unsigned i=std::min(y,Rows-1)*Columns+std::min(x,Columns-1);
    return g.masks[i/4][i%4];
}
inline constexpr char ShaderHlsl[]=R"HLSL(
uint dxLightMask(float2 pixel){
    if(lightingLimits.w<.5)return 0xffffffffu;
    uint2 tile=min(uint2(saturate(pixel/max(lightingLimits.xy,float2(1,1)))*float2(16,9)),uint2(15,8));
    uint t=tile.y*16u+tile.x;
    return lightingMasks[t/4u][t%4u];
}
float3 dxColoredBounce(float3 p,float3 normal,uint mask){
    float3 light=float3(0,0,0);
    if(lightingLimits.w>.5){
        [loop] for(uint i=0u;i<(uint)lightingLimits.z;++i){
            if((mask&(1u<<i))==0u)continue;
            float4 src=lightingSources[i];
            float3 delta=p-src.xyz;
            float d2=dot(delta,delta)/max(src.w*src.w,1.e-24);
            if(src.w>0.&&d2<1.){
                // Broad indirect lobe: surfaces near a colored source
                // receive a bounded reflected tint even off the direct axis.
                float radial=(1.-d2);float facing=.36+.64*max(0.,dot(normal,dxUnit(-delta,normal)));
                light+=lightingColors[i].rgb*lightingColors[i].w*radial*radial*facing;
            }
        }
    }
    return min(light,float3(1.15,1.15,1.15));
}
)HLSL";
}

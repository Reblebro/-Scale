#pragma once
// Developer-only archive of actual accepted GL scene geometry. A DX reader
// may replay the scene subset, but omitted passes and cached dependencies are
// explicit; this format is never a save or a claim of complete frame parity.
#include "render-command-packet.hpp"
#include "dx-scene.hpp"
#include "dx-replay-state.hpp"
#include "dx-hud.hpp"
#include "dx-shadow-packet.hpp"
#include "dx-captured-wind.hpp"
#include "fractal-rootheart-art.hpp"
#include <bit>
#include <filesystem>
#include <fstream>
#include <limits>
#include <type_traits>
namespace dxreplay {
inline constexpr std::uint32_t MaxVertices=6'000'000,MaxIndices=18'000'000,MaxDraws=65'536;
inline constexpr std::uint64_t MaxBytes=400'000'000;
struct DrawInfo {
    Vec cutLo{},cutHi{};  // camera-relative; same owner inset and mode as submitted GL
    float ownerInset{},emissive{},fog{},cellGrid{},lodBias{};
    int cutMode{};unsigned flags{};
};
struct Archive {
    dxscene::Scene scene;
    View view;  // camera == zero, captured basis unchanged; positions are relative
    unsigned width{},height{};
    Vec worldPhase{},originalCamera{};
    std::vector<DrawInfo> draws;
    std::optional<dxhud::Batch> hud;
    std::optional<dxshadow::Frame> shadow;
    std::optional<waterframe::Field> water;
    struct SkyState { std::array<float,4> phase{};float overcast{};bool dayCycle{}; };
    std::optional<SkyState> sky;
    std::optional<renderpacket::PostPass> post;
    // Camera-relative exact authored illumination, not inferred from geometry.
    std::array<std::array<float,4>,5> localLights{};
    std::optional<dxframe::ReplayField> field;
    float crackStrength{};
    unsigned detail=3;
    unsigned omittedSky{},omittedPost{},omittedHud{},omittedShadow{};
    bool cachedCanopy{};
};
inline void require(bool b,const char* reason){if(!b)throw std::runtime_error(reason);}
inline constexpr std::uint64_t HudAtlasBytes=dxhud::Atlases::GlyphWidth*dxhud::Atlases::GlyphHeight+
    dxhud::Atlases::MenuWidth*dxhud::Atlases::MenuHeight;
inline void validateHud(const dxhud::Batch& b){
    require(b.atlases&&!b.triangles.empty()&&b.triangles.size()<=dxhud::MaxVertices&&b.triangles.size()%3==0,"invalid replay HUD counts");
    for(const auto& v:b.triangles){
        require(std::isfinite(v.x)&&std::isfinite(v.y)&&std::abs(v.x)<=1.e6f&&std::abs(v.y)<=1.e6f&&
            v.u>=0.f&&v.u<=1.f&&v.v>=0.f&&v.v<=1.f&&
            std::isfinite(v.r)&&std::isfinite(v.g)&&std::isfinite(v.b)&&std::isfinite(v.a)&&
            std::abs(v.r)<=16.f&&std::abs(v.g)<=16.f&&std::abs(v.b)<=16.f&&std::abs(v.a)<=16.f&&
            (v.font==0.f||v.font==1.f||v.font==2.f||v.font==3.f),"invalid replay HUD vertex");
    }
    for(std::size_t i=0;i<b.triangles.size();i+=3)
        require(b.triangles[i].font==b.triangles[i+1].font&&b.triangles[i].font==b.triangles[i+2].font,
            "mixed replay HUD selector within triangle");
}
inline void validateField(const dxframe::ReplayField& f){
    const auto row=[](const auto& a){
        return std::all_of(a.begin(),a.end(),[](float x){return std::isfinite(x)&&std::abs(x)<=1.e12f;});
    };
    for(const auto& a:f.lamps)require(row(a),"invalid replay field lamp");
    for(const auto& a:f.tints)require(row(a),"invalid replay field tint");
    for(const auto& a:f.gates)require(row(a),"invalid replay gate");
    require(row(f.beam)&&row(f.medium)&&row(f.host)&&row(f.flags),"invalid replay beam, water or host");
    for(int j=0;j<4;++j){
        const float limit=j==2?8.f:j==3?1.f:2.f;
        require(f.flags[j]>=0.f&&f.flags[j]<=limit&&std::floor(f.flags[j])==f.flags[j],"invalid replay field flags");
    }
    require(f.tints[1][3]==0.f||f.tints[1][3]==1.f||f.tints[1][3]==2.f,"invalid replay root receiver flag");
    const auto steps=f.tints[0][3];
    require(steps==0.f||steps==4.f||steps==6.f||steps==10.f||steps==20.f||steps==32.f,
        "invalid replay canopy shaft count");
    require(f.beam[3]>=0.f&&f.host[3]>=0.f&&f.host[3]<=1.f&&
            f.medium[0]>=0.f&&f.medium[1]>=0.f&&f.medium[2]>=0.f&&
            (f.medium[3]==0.f||f.medium[3]==1.f),"invalid replay field range");
}
inline dxframe::ReplayField captureField(const renderpacket::Frame& frame){
    dxframe::ReplayField f;
    const auto& view=frame.view;
    const auto at=[&](Vec world,float w){
        Vec d=world-view.camera;
        return dxframe::ReplayField::Row{float(d.x),float(d.y),float(d.z),w};
    };
    int n=0;
    for(const auto& lamp:frame.lights){
        if(lamp.strength<=0.f)continue;
        f.lamps[n]=at(lamp.position,lamp.trail?-lamp.strength:lamp.strength);
        const Color t=lamp.trail?Color{1.f,.68f,.34f}:lamp.tint;
        f.tints[n++]={t.r,t.g,t.b,0.f};
    }
    // Reserved alpha of first tint: explicit original GL shaft sample count.
    // Old v5-v7 archive rows stored zero, which safely disables shafts.
    const auto rays=frame.settings.rays;
    f.tints[0][3]=float(rays==0?0:rays==1?4:rays==4?32:rays==3?20:frame.settings.resolution<80?6:10);
    // A reserved tint alpha is ignored by older native replayers. Encode
    // 1=ordinary, 2=Ultra root receiver, 0=older archive (unknown).
    f.tints[1][3]=frame.settings.foliage>=4?2.f:1.f;
    const int count=std::clamp(view.gateLightCount,0,2);
    for(int j=0;j<count;++j)f.gates[j]=at(view.gateLights[j],0);
    f.flags={float(view.fractalHostMode),float(count),float(n),view.microTorch?1.f:0.f};
    f.beam={float(view.forward.x),float(view.forward.y),float(view.forward.z),view.torchRange};
    if(view.submerged)f.medium={float(view.waterExtinction.x),float(view.waterExtinction.y),float(view.waterExtinction.z),1.f};
    if(view.fractalHostMode)f.host=at(view.fractalHostAnchor,view.fractalHostFade);
    validateField(f);return f;
}
template<class Field,class Operation>void fieldRows(Field&& f,Operation transfer){
    for(auto& a:f.lamps)transfer(a);
    for(auto& a:f.tints)transfer(a);
    for(auto& a:f.gates)transfer(a);
    transfer(f.beam);transfer(f.medium);transfer(f.host);transfer(f.flags);
}
inline Archive fromFrame(const renderpacket::Frame& frame){
    require(frame.complete&&!frame.missingGeometry,"incomplete submitted geometry");
    require(frame.drawableWidth>0&&frame.drawableHeight>0&&frame.drawableWidth<=8192&&frame.drawableHeight<=8192,"invalid replay dimensions");
    (void)dxframe::capturedBasis(frame.view);
    Archive a;a.view=frame.view;a.originalCamera=frame.view.camera;a.view.camera={};
    a.worldPhase=frame.view.camera-Vec{std::floor(frame.view.camera.x),std::floor(frame.view.camera.y),std::floor(frame.view.camera.z)};
    const auto relativeLamp=[&](Vec p,float extent){
        const auto d=p-frame.view.camera;
        return std::array<float,4>{float(d.x),float(d.y),float(d.z),extent};
    };
    if(frame.view.fractalLightRadius>0.f)
        a.localLights[0]=relativeLamp(frame.view.fractalLight,frame.view.fractalLightRadius);
    constexpr float r=fractal::rootheart::GlowRadius;
    for(int j=0;j<std::clamp(frame.view.sapLightCount,0,2);++j)
        a.localLights[1+j]=relativeLamp(frame.view.sapLights[j],r*r);
    if(frame.view.fractalCrackRadius>0.f && frame.view.fractalCrackStrength>0.f)
        for(int j=0;j<2;++j)a.localLights[3+j]=relativeLamp(frame.view.fractalCracks[j],frame.view.fractalCrackRadius);
    a.field=captureField(frame);
    a.crackStrength=frame.view.fractalCrackStrength;
    a.detail=unsigned(std::clamp(frame.settings.detail,0,3));
    a.width=unsigned(frame.drawableWidth);a.height=unsigned(frame.drawableHeight);a.cachedCanopy=frame.requiresCachedCanopy;
    const auto wind=dxwind::capture(frame.view,frame.settings.detail);
    bool waterNeeded=frame.view.weather.active||frame.view.coastalOptics;
    std::uint64_t vertices=0,indices=0,draws=0;
    for(const auto& cmd:frame.commands)if(const auto* d=std::get_if<renderpacket::MeshDraw>(&cmd);d&&d->target==renderpacket::Target::Scene){
        require(bool(d->geometry)&&d->elementCount>0&&d->elementCount%3==0,"invalid real draw");
        vertices+=d->geometry->vertices.size();indices+=unsigned(d->elementCount);++draws;
        require(vertices<=MaxVertices&&indices<=MaxIndices&&draws<=MaxDraws,"capture exceeds bounded portable archive budget");
    }
    require(vertices&&indices&&draws,"no submitted geometry in replay");
    a.scene.mesh.vertices.reserve(std::size_t(vertices));a.scene.mesh.indices.reserve(std::size_t(indices));
    a.scene.packets.reserve(std::size_t(draws));a.draws.reserve(std::size_t(draws));
    for(const auto& cmd:frame.commands){
        if(const auto* d=std::get_if<renderpacket::MeshDraw>(&cmd)){
            if(d->target!=renderpacket::Target::Scene){++a.omittedShadow;continue;}
            const auto& g=*d->geometry;
            const auto base=std::uint32_t(a.scene.mesh.vertices.size());
            dxscene::Packet p;p.firstIndex=std::uint32_t(a.scene.mesh.indices.size());p.indexCount=std::uint32_t(d->elementCount);
            for(int axis=0;axis<3;++axis){p.bounds.minimum[axis]=std::numeric_limits<float>::max();p.bounds.maximum[axis]=-std::numeric_limits<float>::max();}
            for(const auto& v:g.vertices){
                require(std::isfinite(v.u)&&std::isfinite(v.v)&&std::isfinite(v.id)&&std::isfinite(v.r)&&std::isfinite(v.g)&&std::isfinite(v.b),"invalid captured vertex");
                waterNeeded=waterNeeded||(v.id>=14.f&&v.id<15.f);
                const Vec pos=dxwind::bend(dxframe::capturedPosition(frame.view,d->origin,{v.x,v.y,v.z},d->scale,d->yaw,d->pitch,d->gait),v.id,wind);
                const Vec n=dxframe::orientCaptured({v.nx,v.ny,v.nz},d->yaw,d->pitch);
                dxbridge::Vertex vertex{{float(pos.x),float(pos.y),float(pos.z)},{float(n.x),float(n.y),float(n.z)},{v.u,v.v},v.id,{v.r,v.g,v.b}};
                for(int axis=0;axis<3;++axis){
                    require(std::isfinite(vertex.position[axis])&&std::isfinite(vertex.normal[axis]),"unrepresentable captured vertex");
                    p.bounds.minimum[axis]=std::min(p.bounds.minimum[axis],vertex.position[axis]);p.bounds.maximum[axis]=std::max(p.bounds.maximum[axis],vertex.position[axis]);
                }
                a.scene.mesh.vertices.push_back(vertex);
            }
            if(d->indexed){
                require(g.indices.size()==p.indexCount,"actual retained index count mismatch");
                for(unsigned index:g.indices){
                    require(index<g.vertices.size(),"captured index out of range");
                    a.scene.mesh.indices.push_back(base+index);
                }
            }else{
                require(g.vertices.size()==p.indexCount,"actual retained vertex count mismatch");
                for(unsigned i=0;i<p.indexCount;++i)a.scene.mesh.indices.push_back(base+i);
            }
            DrawInfo info;info.emissive=d->emissive;info.fog=float(d->fog);info.cellGrid=d->cellGrid;info.lodBias=d->lodBias;
            require(!d->state.depthTest||d->state.compare!=renderpacket::DepthCompare::Other,
                "unsupported recorded depth comparison");
            info.flags=(d->state.compare==renderpacket::DepthCompare::LessEqual?unsigned(LessEqual):0u)|
              (d->terrain?unsigned(Terrain):0u)|(d->twoSidedLeaf?unsigned(TwoSided):0u)|
              (d->state.blend!=renderpacket::BlendMode::Disabled?unsigned(Alpha):0u)|(d->state.depthTest?unsigned(DepthTest):0u)|
              (d->state.depthWrite?unsigned(DepthWrite):0u)|(d->state.cullBack?unsigned(CullBack):0u);
            if(d->cut){info.cutLo=d->cut->lo-frame.view.camera;info.cutHi=d->cut->hi-frame.view.camera;
                info.ownerInset=float(d->cut->ownerInset);info.cutMode=d->insideCut?2:1;}
            a.scene.sourceTriangleVertices+=p.indexCount;a.scene.packets.push_back(p);a.draws.push_back(info);
        }else if(std::holds_alternative<renderpacket::SkyPass>(cmd)){
            if(!frame.view.skyMode){++a.omittedSky;continue;}
            require(!a.sky,"duplicate submitted sky pass");
            const auto& v=frame.view;
            const double age=std::fmod(v.effectTime+(v.weather.active&&frame.settings.detail>=3?v.weather.shift:0.),1200.)/1200.;
            const auto repeat=[](double value){return float(value-std::floor(value));};
            a.sky=Archive::SkyState{{repeat(v.camera.x*.000040+age),repeat(v.camera.z*.000040-age),
                repeat(v.camera.x*.000022*.54-age),repeat(v.camera.z*.000022*1.8+age)},
                float(v.weather.active?v.weather.overcast:0.),v.dayCycle};
        }else if(const auto* post=std::get_if<renderpacket::PostPass>(&cmd)){
            if(post->sceneWidth<=0||post->sceneHeight<=0){++a.omittedPost;continue;}
            require(!a.post,"duplicate submitted post pass");
            a.post=*post;
        }
        else if(const auto* hud=std::get_if<renderpacket::HudPass>(&cmd)){
            if(!hud->atlases||hud->triangles.empty()){++a.omittedHud;continue;}
            require(!a.hud&&hud->triangles.size()<=dxhud::MaxVertices,"multiple or oversized submitted HUD batches");
            require(!hud->state.depthTest&&!hud->state.cullBack&&hud->state.blend==renderpacket::BlendMode::StraightAlpha,
                "unsupported submitted HUD render state");
            a.hud.emplace(dxhud::Batch{hud->triangles,hud->atlases});
            validateHud(*a.hud);
        }
        else if(std::holds_alternative<renderpacket::ShadowPass>(cmd))++a.omittedShadow;
    }
    if(std::any_of(frame.commands.begin(),frame.commands.end(),[](const auto& event){
        const auto* shadow=std::get_if<renderpacket::ShadowPass>(&event);
        return shadow&&(shadow->target==renderpacket::Target::CanopyDepth||shadow->target==renderpacket::Target::CreatureDepth);
    })){
        a.shadow=dxshadow::fromFrame(frame);
        a.omittedShadow=0;
    }
    if(waterNeeded){
        a.water=waterframe::capture(frame.view,frame.settings.detail);
        require(waterframe::valid(*a.water),"invalid captured water frame");
    }
    return a;
}
static_assert(std::endian::native==std::endian::little,"DX replay format is little endian");
static_assert(sizeof(dxbridge::Vertex)==48&&std::is_trivially_copyable_v<dxbridge::Vertex>);
struct Writer {
    std::ofstream f;explicit Writer(const std::filesystem::path& p):f(p,std::ios::binary){require(bool(f),"could not open replay output");}
    template<class T>void put(T v){static_assert(std::is_arithmetic_v<T>);f.write(reinterpret_cast<const char*>(&v),sizeof v);}
    void vec(Vec v){put(v.x);put(v.y);put(v.z);}
    void color(Color v){put(v.r);put(v.g);put(v.b);put(v.a);}
};
struct Reader {
    std::ifstream f;explicit Reader(const std::filesystem::path& p):f(p,std::ios::binary){
        require(bool(f),"could not open replay archive");require(std::filesystem::file_size(p)<=MaxBytes,"replay archive exceeds input budget");}
    template<class T>T get(){static_assert(std::is_arithmetic_v<T>);T v{};require(bool(f.read(reinterpret_cast<char*>(&v),sizeof v)),"truncated replay");return v;}
    Vec vec(){return {get<double>(),get<double>(),get<double>()};}
    Color color(){return {get<float>(),get<float>(),get<float>(),get<float>()};}
};
// Explicit portable v4 fields, not GraphicsOptions binary layout or save data.
inline constexpr std::array<int GraphicsOptions::*,18> PostSettings{
    &GraphicsOptions::aa,&GraphicsOptions::bloom,&GraphicsOptions::bloomQuality,&GraphicsOptions::hdr,
    &GraphicsOptions::exposure,&GraphicsOptions::bloomThreshold,&GraphicsOptions::sharpen,&GraphicsOptions::saturation,
    &GraphicsOptions::contrast,&GraphicsOptions::gamma,&GraphicsOptions::temperature,&GraphicsOptions::grain,
    &GraphicsOptions::vignette,&GraphicsOptions::depthOfField,&GraphicsOptions::bloomPower,&GraphicsOptions::bloomRadius,
    &GraphicsOptions::aoPower,&GraphicsOptions::aoRadius
};
inline void validatePost(const renderpacket::PostPass& p,unsigned w,unsigned h){
    require(p.drawableWidth==int(w)&&p.drawableHeight==int(h)&&p.sceneWidth>0&&p.sceneHeight>0&&
        p.sceneWidth<=16384&&p.sceneHeight<=16384&&(p.samples==1||p.samples==2||p.samples==4||p.samples==8)&&
        p.effectiveAA>=0&&p.effectiveAA<=5,"invalid replay post target");
    for(auto field:PostSettings)require(p.settings.*field>=0&&p.settings.*field<=8,"invalid replay post setting");
    require(p.settings.occlusion>=0&&p.settings.occlusion<=4&&p.settings.deband>=0&&p.settings.deband<=3&&
        p.settings.toneCurve>=0&&p.settings.toneCurve<=2,"invalid replay post effect");
}
inline void validateWater(const Archive& a){
    if(!a.water)return;
    require(waterframe::valid(*a.water)&&
        (a.water->curl[3]!=2.f||a.detail==3u)&&
        a.water->weather[1]==-a.water->control[3]&&
        a.water->weather[2]==float(a.view.fog),"invalid replay water metadata");
    if(a.field&&a.field->medium[3]>.5f)
        require(a.water->weather[0]==0.f,"submerged replay contains surface mist");
}
inline void write(const Archive& a,const std::filesystem::path& path){
    if(a.hud)validateHud(*a.hud);
    validateWater(a);
    const auto hudCount=a.hud?std::uint32_t(a.hud->triangles.size()):0u;
    if(a.post)validatePost(*a.post,a.width,a.height);
    if(a.field)validateField(*a.field);
    std::uint64_t shadowBytes=0;
    if(a.shadow){
        dxshadow::validate(*a.shadow);
        require(a.shadow->eye==a.originalCamera&&!a.shadow->passes.empty()&&
            a.cachedCanopy==a.shadow->passes.front().reuse,"inconsistent replay shadow eye, passes or cache dependency");
        shadowBytes=dxshadow::wireSize(*a.shadow);
    }
    constexpr std::uint64_t headerBytes=901,drawBytes=8+24+48+20+8; // conservative upper bound before opening
    require(a.scene.mesh.vertices.size()<=MaxVertices&&a.scene.mesh.indices.size()<=MaxIndices&&a.draws.size()<=MaxDraws&&
        headerBytes+std::uint64_t(a.scene.mesh.vertices.size())*48+std::uint64_t(a.scene.mesh.indices.size())*4+
        std::uint64_t(a.draws.size())*drawBytes+sizeof(std::uint32_t)+
        (hudCount?std::uint64_t(hudCount)*sizeof(dxhud::Vertex)+HudAtlasBytes:0u)+(a.water?sizeof(waterframe::Field)+4u+shadowBytes:(shadowBytes?shadowBytes+4u:0u))<=MaxBytes,"replay output exceeds bounded archive budget");
    const bool withPassFlags=a.water.has_value()||a.shadow.has_value()||a.field.has_value()||a.sky.has_value()||a.post.has_value();
    Writer w(path);w.f.write(a.water?"SCDXRP07":a.shadow?"SCDXRP06":a.field?"SCDXRP05":withPassFlags?"SCDXRP04":"SCDXRP03",8);w.put(a.width);w.put(a.height);
    w.vec(a.originalCamera);w.vec(a.worldPhase);w.vec(a.view.forward);w.vec(a.view.right);w.vec(a.view.up);
    w.put(a.view.near);w.put(a.view.far);w.put(a.view.fog);w.put(a.view.fov);w.put(a.view.ambient);
    w.color(a.view.sky);w.vec(a.view.sun);w.color(a.view.sunTint);w.put(a.view.daylight);w.put(a.view.twilight);
    w.put(a.view.effectTime);w.put(a.view.detailBody);w.put(a.view.skyMode);
    for(const auto& light:a.localLights)for(float f:light)w.put(f);
    w.put(a.crackStrength);w.put(a.detail);
    if(withPassFlags){
        const std::uint32_t extra=(a.sky?1u:0u)|(a.post?2u:0u);w.put(extra);
        if(a.sky){for(float f:a.sky->phase)w.put(f);w.put(a.sky->overcast);w.put(std::uint32_t(a.sky->dayCycle));}
        if(a.post){
            const auto& q=*a.post;
            for(int x:{q.sceneWidth,q.sceneHeight,q.samples,q.effectiveAA})w.put(std::int32_t(x));
            w.put(std::uint32_t(q.depthResolve));w.put(std::uint32_t(q.logarithmicDepth));
            for(auto f:PostSettings)w.put(std::int32_t(q.settings.*f));
            for(int x:{q.settings.occlusion,q.settings.deband,q.settings.toneCurve})w.put(std::int32_t(x));
        }
    }
    if(a.field||a.shadow||a.water){
        const auto field=a.field.value_or(dxframe::ReplayField{});
        fieldRows(field,[&](const auto& row){for(float x:row)w.put(x);});
    }
    w.put(a.omittedSky);w.put(a.omittedPost);w.put(a.omittedHud);w.put(a.omittedShadow);w.put(std::uint8_t(a.cachedCanopy));
    w.put(std::uint32_t(a.scene.mesh.vertices.size()));w.put(std::uint32_t(a.scene.mesh.indices.size()));w.put(std::uint32_t(a.draws.size()));
    w.f.write(reinterpret_cast<const char*>(a.scene.mesh.vertices.data()),std::streamsize(a.scene.mesh.vertices.size()*sizeof(dxbridge::Vertex)));
    w.f.write(reinterpret_cast<const char*>(a.scene.mesh.indices.data()),std::streamsize(a.scene.mesh.indices.size()*sizeof(std::uint32_t)));
    require(a.draws.size()==a.scene.packets.size(),"replay packet metadata mismatch");
    for(std::size_t i=0;i<a.draws.size();++i){
        const auto& p=a.scene.packets[i];const auto& d=a.draws[i];w.put(p.firstIndex);w.put(p.indexCount);
        for(float f:p.bounds.minimum)w.put(f);
        for(float f:p.bounds.maximum)w.put(f);
        w.vec(d.cutLo);w.vec(d.cutHi);w.put(d.ownerInset);w.put(d.emissive);w.put(d.fog);w.put(d.cellGrid);w.put(d.lodBias);w.put(d.cutMode);w.put(d.flags);
    }
    w.put(hudCount);
    if(a.hud){
        const auto& h=*a.hud;
        w.f.write(reinterpret_cast<const char*>(h.triangles.data()),std::streamsize(h.triangles.size()*sizeof(dxhud::Vertex)));
        w.f.write(reinterpret_cast<const char*>(h.atlases->glyphs.data()),std::streamsize(h.atlases->glyphs.size()));
        w.f.write(reinterpret_cast<const char*>(h.atlases->menu.data()),std::streamsize(h.atlases->menu.size()));
    }
    if(a.shadow||a.water){
        w.put(std::uint32_t(shadowBytes));
        if(a.shadow)dxshadow::write(*a.shadow,w.f);
    }
    if(a.water)waterframe::rows(*a.water,[&](const auto& row){for(float x:row)w.put(x);});
    w.f.flush();require(bool(w.f),"replay archive write failed");
}
inline bool representable(double v){return std::isfinite(v)&&std::abs(v)<=double(std::numeric_limits<float>::max());}
inline bool representable(Vec v){return representable(v.x)&&representable(v.y)&&representable(v.z);}
inline bool validPhase(Vec v){return v.x>=0.&&v.x<1.&&v.y>=0.&&v.y<1.&&v.z>=0.&&v.z<1.;}
inline bool finiteColor(Color c){return std::isfinite(c.r)&&std::isfinite(c.g)&&std::isfinite(c.b)&&std::isfinite(c.a);}
inline Archive read(const std::filesystem::path& path){
    Reader r(path);char tag[8]{};require(bool(r.f.read(tag,8)),"missing replay magic");
    const auto magic=std::string_view(tag,8);
    require(magic=="SCDXRP01"||magic=="SCDXRP02"||magic=="SCDXRP03"||magic=="SCDXRP04"||magic=="SCDXRP05"||magic=="SCDXRP06"||magic=="SCDXRP07","invalid replay archive magic");
    const unsigned version=unsigned(magic.back()-'0');
    const bool v3=version>=3;
    Archive a;a.width=r.get<unsigned>();a.height=r.get<unsigned>();
    require(a.width&&a.height&&a.width<=8192&&a.height<=8192,"invalid replay viewport");
    a.originalCamera=r.vec();a.worldPhase=r.vec();a.view.forward=r.vec();a.view.right=r.vec();a.view.up=r.vec();a.view.camera={};
    a.view.near=r.get<double>();a.view.far=r.get<double>();a.view.fog=r.get<double>();a.view.fov=r.get<float>();a.view.ambient=r.get<float>();
    a.view.sky=r.color();a.view.sun=r.vec();a.view.sunTint=r.color();a.view.daylight=r.get<float>();a.view.twilight=r.get<float>();
    a.view.effectTime=r.get<double>();a.view.detailBody=r.get<double>();a.view.skyMode=r.get<int>();
    require(validPhase(a.worldPhase)&&representable(a.originalCamera),"invalid world phase");
    require(representable(a.view.detailBody)&&a.view.detailBody>0&&representable(a.view.effectTime)&&
        representable(a.view.near)&&representable(a.view.far)&&representable(a.view.fog)&&
        finiteColor(a.view.sky)&&finiteColor(a.view.sunTint)&&std::isfinite(a.view.daylight)&&std::isfinite(a.view.twilight),"invalid view body/time/lighting");
    (void)dxframe::fromCapturedView(a.view,a.width,a.height,float(a.view.effectTime));
    if(version>=2){
        for(auto& light:a.localLights){
            for(float& f:light){f=r.get<float>();require(std::isfinite(f),"invalid replay light");}
            require(light[3]>=0.f,"invalid replay light extent");
        }
        a.crackStrength=r.get<float>();a.detail=r.get<unsigned>();
        require(std::isfinite(a.crackStrength)&&a.crackStrength>=0.f&&a.crackStrength<=4.f&&a.detail<=3,"invalid replay lighting quality");
    }
    if(version>=4){
        const auto extra=r.get<std::uint32_t>();require((version>=5||extra>0)&&extra<=3,"invalid replay pass flags");
        if(extra&1u){
            Archive::SkyState sky;
            for(float& f:sky.phase){f=r.get<float>();require(f>=0.f&&f<=1.f,"invalid replay cloud phase");}
            sky.overcast=r.get<float>();const auto cycle=r.get<std::uint32_t>();
            require(sky.overcast>=0.f&&sky.overcast<=1.f&&cycle<=1&&a.view.skyMode>0,"invalid replay sky state");
            sky.dayCycle=cycle!=0;a.sky=sky;
        }
        if(extra&2u){
            renderpacket::PostPass q;
            q.drawableWidth=int(a.width);q.drawableHeight=int(a.height);
            q.sceneWidth=r.get<std::int32_t>();q.sceneHeight=r.get<std::int32_t>();
            q.samples=r.get<std::int32_t>();q.effectiveAA=r.get<std::int32_t>();
            const auto resolve=r.get<std::uint32_t>(),log=r.get<std::uint32_t>();
            require(resolve<=1&&log<=1,"invalid replay post depth flags");
            q.depthResolve=resolve!=0;q.logarithmicDepth=log!=0;
            for(auto f:PostSettings)q.settings.*f=r.get<std::int32_t>();
            q.settings.occlusion=r.get<std::int32_t>();q.settings.deband=r.get<std::int32_t>();q.settings.toneCurve=r.get<std::int32_t>();
            validatePost(q,a.width,a.height);a.post=q;
        }
    }
    if(version>=5){
        a.field.emplace();
        fieldRows(*a.field,[&](auto& row){for(float& x:row)x=r.get<float>();});
        validateField(*a.field);
    }
    a.omittedSky=r.get<unsigned>();a.omittedPost=r.get<unsigned>();a.omittedHud=r.get<unsigned>();a.omittedShadow=r.get<unsigned>();a.cachedCanopy=r.get<std::uint8_t>()!=0;
    const auto v=r.get<std::uint32_t>(),i=r.get<std::uint32_t>(),d=r.get<std::uint32_t>();
    require(v&&v<=MaxVertices&&i&&i<=MaxIndices&&i%3==0&&d&&d<=MaxDraws,"replay counts out of range");
    constexpr std::uint64_t drawBytes=8+24+48+20+8;
    const auto pos=r.f.tellg();require(pos>=0,"invalid replay position");
    const auto sceneEnd=std::uint64_t(pos)+std::uint64_t(v)*48+std::uint64_t(i)*4+std::uint64_t(d)*drawBytes;
    const auto bytes=std::filesystem::file_size(path);
    std::uint32_t hudCount=0,shadowBytes=0;
    if(v3){
        require(sceneEnd+sizeof(hudCount)<=bytes,"truncated replay HUD header");
        r.f.seekg(std::streamoff(sceneEnd));hudCount=r.get<std::uint32_t>();
        require(hudCount<=dxhud::MaxVertices&&hudCount%3==0,"invalid replay HUD count");
        const auto hudEnd=sceneEnd+sizeof(hudCount)+(hudCount?std::uint64_t(hudCount)*sizeof(dxhud::Vertex)+HudAtlasBytes:0u);
        if(version>=6){
            require(hudEnd+4<=bytes,"truncated replay shadow header");
            r.f.seekg(std::streamoff(hudEnd));shadowBytes=r.get<std::uint32_t>();
            const std::uint64_t waterBytes=version>=7?sizeof(waterframe::Field):0;
            require((shadowBytes>=44||(version>=7&&shadowBytes==0))&&shadowBytes<=dxshadow::MaxSidecarBytes&&
                hudEnd+4+shadowBytes+waterBytes==bytes,"replay shadow/water file size/count mismatch");
        }else require(hudEnd==bytes,"replay HUD file size/count mismatch");
        r.f.seekg(pos);
    }else require(sceneEnd==bytes,"replay file size/count mismatch");
    a.scene.mesh.vertices.resize(v);a.scene.mesh.indices.resize(i);
    require(bool(r.f.read(reinterpret_cast<char*>(a.scene.mesh.vertices.data()),std::streamsize(v)*48)),"truncated replay vertices");
    require(bool(r.f.read(reinterpret_cast<char*>(a.scene.mesh.indices.data()),std::streamsize(i)*4)),"truncated replay indices");
    for(const auto& vertex:a.scene.mesh.vertices){
        for(float f:vertex.position)require(std::isfinite(f),"invalid replay position");
        for(float f:vertex.normal)require(std::isfinite(f),"invalid replay normal");
        for(float f:vertex.uv)require(std::isfinite(f),"invalid replay UV");
        for(float f:vertex.color)require(std::isfinite(f),"invalid replay tint");
        require(std::isfinite(vertex.material),"invalid replay material");
    }
    for(auto id:a.scene.mesh.indices)require(id<v,"replay index out of range");
    std::uint32_t cursor=0;
    for(unsigned k=0;k<d;++k){
        dxscene::Packet p;p.firstIndex=r.get<std::uint32_t>();p.indexCount=r.get<std::uint32_t>();
        require(p.firstIndex==cursor&&p.indexCount&&p.indexCount%3==0&&p.indexCount<=i-cursor,"invalid ordered replay range");cursor+=p.indexCount;
        for(float& f:p.bounds.minimum)f=r.get<float>();
        for(float& f:p.bounds.maximum)f=r.get<float>();
        for(int axis=0;axis<3;++axis)require(std::isfinite(p.bounds.minimum[axis])&&std::isfinite(p.bounds.maximum[axis])&&p.bounds.maximum[axis]>=p.bounds.minimum[axis],"invalid replay bounds");
        DrawInfo info;info.cutLo=r.vec();info.cutHi=r.vec();info.ownerInset=r.get<float>();info.emissive=r.get<float>();info.fog=r.get<float>();info.cellGrid=r.get<float>();info.lodBias=r.get<float>();info.cutMode=r.get<int>();info.flags=r.get<unsigned>();
        require(representable(info.cutLo)&&representable(info.cutHi)&&std::isfinite(info.ownerInset)&&info.ownerInset>=0&&std::isfinite(info.emissive)&&std::isfinite(info.fog)&&std::isfinite(info.cellGrid)&&std::isfinite(info.lodBias)&&info.cutMode>=0&&info.cutMode<=2&&validPacketFlags(version,info.flags),"invalid replay draw state");
        require(!info.cutMode||(info.cutLo.x<=info.cutHi.x&&info.cutLo.y<=info.cutHi.y&&info.cutLo.z<=info.cutHi.z),"invalid replay cut bounds");
        a.scene.packets.push_back(p);a.draws.push_back(info);
    }
    if(v3){
        require(r.get<std::uint32_t>()==hudCount,"replay HUD count changed");
        if(hudCount){
            auto atlases=std::make_shared<dxhud::Atlases>();
            a.hud.emplace(dxhud::Batch{std::vector<dxhud::Vertex>(hudCount),atlases});
            require(bool(r.f.read(reinterpret_cast<char*>(a.hud->triangles.data()),std::streamsize(hudCount)*sizeof(dxhud::Vertex))),"truncated replay HUD vertices");
            require(bool(r.f.read(reinterpret_cast<char*>(atlases->glyphs.data()),std::streamsize(atlases->glyphs.size()))),"truncated replay glyph atlas");
            require(bool(r.f.read(reinterpret_cast<char*>(atlases->menu.data()),std::streamsize(atlases->menu.size()))),"truncated replay menu atlas");
            validateHud(*a.hud);
        }
    }
    if(version>=6){
        require(r.get<std::uint32_t>()==shadowBytes,"replay shadow payload changed");
        if(shadowBytes){
            a.shadow=dxshadow::read(r.f,shadowBytes,version<7);
            require(a.shadow->eye==a.originalCamera&&!a.shadow->passes.empty()&&
                a.cachedCanopy==a.shadow->passes.front().reuse,"inconsistent replay shadow eye, passes or cache dependency");
        }
    }
    if(version>=7){
        a.water.emplace();
        waterframe::rows(*a.water,[&](auto& row){for(float& x:row)x=r.get<float>();});
        validateWater(a);
    }
    require(cursor==i&&r.f.peek()==std::char_traits<char>::eof(),"incomplete or trailing replay");
    a.scene.sourceTriangleVertices=i;return a;
}
} // namespace dxreplay

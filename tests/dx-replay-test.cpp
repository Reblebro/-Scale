#include "dx-replay.hpp"
#include <cassert>
#include <chrono>
#include <cstring>
#include <iostream>
int main(){
    using namespace renderpacket;
    Frame f;f.view.camera={1e8,24,-1e8};f.view.forward={0,0,-1};f.view.right={1,0,0};f.view.up={0,1,0};
    f.view.near=.00001;f.view.far=100;f.view.detailBody=.0009765625;f.complete=true;
    f.view.fractalLight=f.view.camera+Vec{0,.01,-.004};f.view.fractalLightRadius=.012f;
    f.view.sapLights[0]=f.view.camera+Vec{0,.003,-.002};f.view.sapLightCount=1;
    f.view.fractalCracks[0]=f.view.camera+Vec{0,.02,-.005};f.view.fractalCrackRadius=.01f;f.view.fractalCrackStrength=.8f;
    f.settings.detail=3;
    f.lights[1]={f.view.camera+Vec{.003,.40,-.32},1.75f,false,{.32f,.48f,.87f}};
    f.lights[7]={f.view.camera+Vec{-.025,.92,-1.10},2.30f,true};
    f.view.gateLightCount=1;f.view.gateLights[0]=f.view.camera+Vec{.015,.05,-.25};
    f.view.microTorch=true;f.view.torchRange=.019f;
    f.view.fractalHostMode=2;f.view.fractalHostAnchor=f.view.camera+Vec{.014,.003,-.124};
    f.view.fractalHostFade=.42f;
    f.view.submerged=true;f.view.waterExtinction={.185,.085,.052};
    f.drawableWidth=1280;f.drawableHeight=720;
    auto g=std::make_shared<GeometryRevision>();
    g->vertices={{0,0,0,0,1,0,0,0,3.234375f,1,1,1},
        {.000044f,0,0,0,1,0,1,0,3.234375f,1,1,1},
        {0,.0001f,0,0,1,0,0,1,3.234375f,1,1,1}};
    g->indices={0,2,1};MeshDraw d;d.geometry=g;d.indexed=true;d.elementCount=3;
    d.origin=f.view.camera+Vec{0,0,-.002};d.state.depthWrite=false;d.state.compare=DepthCompare::LessEqual;d.state.blend=BlendMode::StraightAlpha;d.state.cullBack=true;d.cut=Cut{f.view.camera+Vec{-.001,-.001,-.004},f.view.camera+Vec{.001,.001,-.001},.00002};d.insideCut=true;d.terrain=true;
    f.commands={d,SkyPass{},PostPass{},HudPass{},ShadowPass{}};
    f.settings.foliage=4;
    auto a=dxreplay::fromFrame(f);
    assert(a.scene.mesh.indices==g->indices&&a.scene.mesh.vertices.size()==3&&a.draws[0].cutMode==2);
    assert(std::abs(a.scene.mesh.vertices[1].position[0]-a.scene.mesh.vertices[0].position[0]-.000044f)<1e-9);
    assert(a.view.camera==Vec{}&&a.omittedHud==1&&a.omittedSky==1&&a.omittedShadow==1&&a.omittedPost==1);
    auto path=std::filesystem::temp_directory_path()/("scale-dx-replay-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove(p,e);}} cleanup{path};
    dxreplay::write(a,path);auto b=dxreplay::read(path);
    assert(b.originalCamera==f.view.camera&&b.scene.mesh.indices==a.scene.mesh.indices&&b.draws[0].cutMode==2);
    assert(dxreplay::pipelineState(b.draws[0].flags)==
        (dxreplay::PipelineState{true,false,true,true,true}));
    assert(b.field&&a.field&&b.field->lamps==a.field->lamps&&b.field->host==a.field->host);
    assert(b.field->flags==(dxframe::ReplayField::Row{2.f,1.f,2.f,1.f}));
    assert(std::abs(b.field->lamps[0][0]-.003f)<1.e-8f&&b.field->lamps[1][3]==-2.30f);
    assert(b.field->tints[0][2]==.87f&&b.field->tints[1][1]==.68f);
    assert(b.field->tints[1][3]==2.f); // optional flag survives the existing archive schema
    auto oldField=*b.field;oldField.tints[1][3]=0.f;dxreplay::validateField(oldField);
    assert(b.field->gates[0][2]==-.25f&&b.field->beam[2]==-1.f&&b.field->beam[3]==.019f);
    assert(b.field->medium[2]==.052f&&b.field->medium[3]==1.f&&b.field->host[3]==.42f);
    std::ifstream v5(path,std::ios::binary);
    const std::string modern((std::istreambuf_iterator<char>(v5)),{});v5.close();
    assert(modern.substr(0,8)=="SCDXRP05");
    // Here no sky/post payload precedes the field rows. Corrupt the header
    // without going through the validating writer.
    constexpr std::size_t fieldBytes=sizeof(dxframe::ReplayField);
    constexpr std::size_t minimalTail=4*sizeof(unsigned)+sizeof(std::uint8_t)+3*sizeof(std::uint32_t)+
        3*48+3*4+8+24+48+20+8+sizeof(std::uint32_t);
    const std::size_t flags=modern.size()-minimalTail-fieldBytes+offsetof(dxframe::ReplayField,flags);
    for(float invalidFlag:{3.f,1.5f,std::numeric_limits<float>::quiet_NaN()}){
        auto broken=modern;std::memcpy(broken.data()+flags,&invalidFlag,sizeof(invalidFlag));
        {std::ofstream out(path,std::ios::binary|std::ios::trunc);out.write(broken.data(),std::streamsize(broken.size()));}
        bool rejected=false;try{(void)dxreplay::read(path);}catch(const std::exception&){rejected=true;}
        assert(rejected);
    }
    a.field.reset();dxreplay::write(a,path);
    // A zero-HUD v3 payload is a v2 body followed by a uint32_t count.
    // Removing that count and the v3 compare bit reconstructs a legacy file.
    std::ifstream v3(path,std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(v3)),{});
    assert(bytes.size()>8&&bytes.substr(0,8)=="SCDXRP03");
    bytes.resize(bytes.size()-sizeof(std::uint32_t));
    bytes[7]='2';
    const auto flagOffset=bytes.size()-sizeof(std::uint32_t);
    const auto writeLegacy=[&]{
        std::ofstream out(path,std::ios::binary|std::ios::trunc);
        out.write(bytes.data(),std::streamsize(bytes.size()));
    };
    writeLegacy();bool rejectedLegacy=false;
    try{(void)dxreplay::read(path);}catch(const std::runtime_error&){rejectedLegacy=true;}
    assert(rejectedLegacy);
    bytes[flagOffset]=char(unsigned(static_cast<unsigned char>(bytes[flagOffset]))&~dxreplay::LessEqual);
    writeLegacy();auto legacy=dxreplay::read(path);
    assert(!legacy.field&&legacy.detail==3&&!dxreplay::pipelineState(legacy.draws[0].flags).lessEqual);
    // v1 omitted five float4 lights, crack strength and detail before the
    // old omitted-pass counts, mesh counts and payload.
    constexpr auto detailBytes=sizeof(b.localLights)+sizeof(float)+sizeof(unsigned);
    constexpr auto payloadBytes=3*48+3*4+(8+24+48+20+8);
    constexpr auto oldCounts=4*sizeof(unsigned)+sizeof(std::uint8_t)+3*sizeof(std::uint32_t);
    const auto extension=bytes.size()-payloadBytes-oldCounts-detailBytes;
    bytes.erase(extension,detailBytes);bytes[7]='1';writeLegacy();
    auto oldest=dxreplay::read(path);
    assert(!oldest.field&&oldest.scene.mesh.indices==b.scene.mesh.indices&&!dxreplay::pipelineState(oldest.draws[0].flags).lessEqual);
    assert(b.localLights==a.localLights&&b.localLights[0][3]==.012f&&b.localLights[1][3]>0.f&&b.crackStrength==.8f&&b.detail==3);
    assert(b.scene.mesh.vertices[1].material==3.234375f&&b.scene.mesh.vertices[1].position[0]==a.scene.mesh.vertices[1].position[0]);
    const auto reject=[&](dxreplay::Archive invalid){
        dxreplay::write(invalid,path);bool rejected=false;
        try{(void)dxreplay::read(path);}catch(const std::exception&){rejected=true;}
        assert(rejected);
    };
    auto invalid=b;invalid.originalCamera.x=1e100;reject(invalid);
    invalid=b;invalid.worldPhase.x=1.;reject(invalid);
    invalid=b;invalid.view.effectTime=1e100;reject(invalid);
    invalid=b;invalid.view.sunTint.r=std::numeric_limits<float>::quiet_NaN();reject(invalid);
    invalid=b;invalid.draws[0].cutHi.x=invalid.draws[0].cutLo.x-1.;reject(invalid);
    invalid=b;invalid.draws[0].ownerInset=-1.f;reject(invalid);
    invalid=b;invalid.localLights[0][3]=-1.f;reject(invalid);
    invalid=b;invalid.detail=4;reject(invalid);
    dxreplay::write(b,path);
    std::ofstream tail(path,std::ios::binary|std::ios::app);tail.put('!');tail.close();
    bool bad=false;try{(void)dxreplay::read(path);}catch(const std::runtime_error&){bad=true;}assert(bad);
    const auto rawWrite=[&](const std::string& bytes){
        std::ofstream out(path,std::ios::binary|std::ios::trunc);out.write(bytes.data(),std::streamsize(bytes.size()));
    };
    auto atlas=std::make_shared<dxhud::Atlases>();atlas->glyphs[17]=185;atlas->menu[21]=213;
    b.hud=dxhud::Batch{{{1,2,0,0,1,1,1,.7,2},{3,2,.5,0,1,1,1,.7,2},{1,4,0,.5,1,1,1,.7,2}},atlas};
    dxreplay::write(b,path);
    auto back=dxreplay::read(path);
    assert(back.hud&&back.hud->triangles.size()==3&&back.hud->triangles[1].u==.5f&&
        back.hud->atlases->glyphs[17]==185&&back.hud->atlases->menu[21]==213);
    std::ifstream valid(path,std::ios::binary);
    const std::string withHUD((std::istreambuf_iterator<char>(valid)),{});valid.close();
    const std::size_t hudAt=withHUD.size()-dxreplay::HudAtlasBytes-3*sizeof(dxhud::Vertex)-4;
    const auto rejectRaw=[&](const std::string& bytes){
        rawWrite(bytes);bool rejected=false;
        try{(void)dxreplay::read(path);}catch(const std::exception&){rejected=true;}
        assert(rejected);
    };
    auto malformed=withHUD;malformed[hudAt]=4;rejectRaw(malformed);
    malformed=withHUD;malformed[hudAt+3]=127;rejectRaw(malformed);
    malformed=withHUD;malformed.resize(malformed.size()-1);rejectRaw(malformed);
    malformed=withHUD;malformed.push_back('!');rejectRaw(malformed);
    malformed=withHUD;const float invalidUv=3.0f;
    std::memcpy(malformed.data()+hudAt+4+offsetof(dxhud::Vertex,u),&invalidUv,sizeof(invalidUv));rejectRaw(malformed);
    // Explicit source v4 (post + sky) still replays; v5 can carry both.
    f.view.skyMode=1;f.view.dayCycle=true;f.view.weather.active=true;
    f.view.weather.overcast=.4;f.view.weather.shift=17.;
    auto& post=std::get<PostPass>(f.commands[2]);
    post.drawableWidth=1280;post.drawableHeight=720;post.sceneWidth=2560;post.sceneHeight=1440;
    post.samples=4;post.effectiveAA=3;post.settings.aa=3;post.settings.occlusion=4;post.settings.bloom=2;
    auto rich=dxreplay::fromFrame(f);assert(rich.sky&&rich.post&&rich.omittedSky==0&&rich.omittedPost==0);
    assert(rich.water);rich.water.reset(); // explicitly exercise retained v4/v5 writer paths
    auto fourth=rich;fourth.field.reset();dxreplay::write(fourth,path);
    assert(!dxreplay::read(path).field&&dxreplay::read(path).sky&&dxreplay::read(path).post);
    dxreplay::write(rich,path);auto restored=dxreplay::read(path);
    assert(restored.field&&restored.field->lamps==rich.field->lamps);
    assert(restored.sky&&restored.sky->phase==rich.sky->phase&&restored.sky->dayCycle&&restored.sky->overcast==.4f);
    assert(restored.post&&restored.post->sceneWidth==2560&&restored.post->samples==4&&restored.post->settings.occlusion==4);
    std::cout<<"PASS v5 exact field metadata and malformed flag rejection, v1-v4 compatibility\n";
    // v6 retains the unchanged v5 field + scene layouts and a strict
    // bounded shadow sidecar after the original HUD payload.
    renderpacket::Frame shadowFrame=f;shadowFrame.view.weather.active=false; // explicit v6
    std::erase_if(shadowFrame.commands,[](const auto& command){return std::holds_alternative<renderpacket::ShadowPass>(command);});
    using Shadow=renderpacket::ShadowPass;
    using Target=renderpacket::Target;
    const Shadow shadowStart{Target::CanopyDepth,Shadow::Action::Begin,f.view.camera,
        {0,1,0},{1,0,0},{0,0,-1},58.,100.,384,421};
    auto caster=d;caster.target=Target::CanopyDepth;caster.cut.reset();caster.state={};
    shadowFrame.commands.insert(shadowFrame.commands.begin(),
        {shadowStart,caster,Shadow{Target::CanopyDepth,Shadow::Action::End}});
    auto v6=dxreplay::fromFrame(shadowFrame);
    assert(v6.shadow&&v6.shadow->passes[0].triangles.size()==3&&v6.omittedShadow==0);
    dxreplay::write(v6,path);
    auto v6Back=dxreplay::read(path);
    assert(v6Back.shadow&&v6Back.shadow->passes[0].key.revision==421&&
        v6Back.shadow->passes[0].triangles[1].z==v6.shadow->passes[0].triangles[1].z&&v6Back.field.has_value()==v6.field.has_value());
    std::ifstream v6In(path,std::ios::binary);
    auto v6Bytes=std::string(std::istreambuf_iterator<char>(v6In),{});v6In.close();
    assert(v6Bytes.substr(0,8)=="SCDXRP06");
    auto badV6=v6Bytes;badV6.pop_back();rejectRaw(badV6);
    const auto shadowLengthAt=v6Bytes.size()-dxshadow::wireSize(*v6.shadow)-4;
    badV6=v6Bytes;badV6[shadowLengthAt+3]=127;rejectRaw(badV6);
    auto cached=shadowStart;cached.action=Shadow::Action::Reuse;
    shadowFrame.commands={cached,d};shadowFrame.requiresCachedCanopy=true;
    v6=dxreplay::fromFrame(shadowFrame);dxreplay::write(v6,path);v6Back=dxreplay::read(path);
    assert(v6Back.cachedCanopy&&v6Back.shadow->passes[0].reuse&&
        !dxshadow::reusable(v6Back.shadow->passes[0],std::nullopt));
    std::cout<<"PASS v6 actual shadow caster/reuse retention, size bound and legacy layouts\n";
    // v7 works with and without a v6 shadow block. Keep shadow's sidecar
    // reader bounded to its declared region rather than demanding EOF there.
    const auto sameWater=[](const waterframe::Field& l,const waterframe::Field& r){
        return std::memcmp(&l,&r,sizeof(l))==0;
    };
    shadowFrame.view.coastalOptics=true;shadowFrame.view.submerged=true;
    shadowFrame.settings.detail=3;
    auto v7=dxreplay::fromFrame(shadowFrame);
    assert(v7.water&&v7.shadow&&v7.water->curl[3]==2.f);
    dxreplay::write(v7,path);
    auto v7Back=dxreplay::read(path);
    assert(v7Back.water&&v7Back.shadow&&sameWater(*v7.water,*v7Back.water));
    shadowFrame.settings.detail=2;
    auto standard=dxreplay::fromFrame(shadowFrame);
    assert(standard.detail==2u&&standard.water&&standard.water->curl[3]==2.f);
    dxreplay::write(standard,path);
    auto standardBack=dxreplay::read(path);
    assert(standardBack.detail==2u&&sameWater(*standard.water,*standardBack.water));
    auto forbidden=standard;forbidden.detail=1u;
    bool blocked=false;
    try{dxreplay::validateWater(forbidden);}catch(const std::exception&){blocked=true;}
    assert(blocked);
    v7.shadow.reset();v7.cachedCanopy=false;
    dxreplay::write(v7,path);
    v7Back=dxreplay::read(path);
    assert(v7Back.water&&!v7Back.shadow&&sameWater(*v7.water,*v7Back.water));
    std::ifstream waterIn(path,std::ios::binary);
    auto waterFile=std::string(std::istreambuf_iterator<char>(waterIn),{});waterIn.close();
    assert(waterFile.substr(0,8)=="SCDXRP07");
    auto brokenWater=waterFile;brokenWater.pop_back();rejectRaw(brokenWater);
    brokenWater=waterFile;const float nan=std::numeric_limits<float>::quiet_NaN();
    std::memcpy(brokenWater.data()+brokenWater.size()-sizeof(waterframe::Field),&nan,sizeof(nan));rejectRaw(brokenWater);
    std::cout<<"PASS v7 portable water rows: legacy reader compatibility, optional shadow, corruption rejection\n";
    std::cout<<"PASS actual geometry replay archive preserves index/pose/tag/cut metadata, records omitted passes and rejects invalid phase/cut/light data and trailing bytes\n";
}

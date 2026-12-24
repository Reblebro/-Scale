#pragma once
#include "field-weather.hpp"
#include "math.hpp"
#include "render-target-policy.hpp"
#include "view-visibility.hpp"
#include <filesystem>
#include <string_view>
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>

enum SurfaceTexture { SkinTexture=32,ClothTexture,LeatherTexture,BrassTexture,FluxTexture,RoofingTexture,TextureCount,NorthSkinTexture=TextureCount,WitnessSkinTexture,WitnessBoneTexture,WitnessToothTexture,TrailSurfaceTexture,WitnessEyeTexture,WitnessMantleTexture,RifleMetalTexture,RifleGlowTexture,RifleGripTexture,RifleLensTexture,SuitWeaveTexture,SuitArmorTexture,SuitRubberTexture,SuitLightTexture,GoblinSkinTexture,GoblinHairTexture,GoblinLeatherTexture,GoblinBronzeTexture,GoblinClothTexture,GoblinAmberTexture,GoblinEyeTexture,DeerFurTexture,FeedingBloodTexture,NorthMaskTexture,NorthMetalTexture,NorthClothTexture,NorthGlowTexture,GateStoneTexture,GateEnergyTexture,GateRuneTexture,FortressMasonryTexture,FortressWoodTexture,FortressShingleTexture,LanternGlassTexture,FractalChitinTexture,FractureTraceTexture,ToolDustTexture,FractalContactTexture };
static_assert(LanternGlassTexture==72);
struct Color { float r,g,b,a=1; };
struct Vertex { float x,y,z,nx,ny,nz,u,v,id,r,g,b; };
class Geometry {
public:
    std::vector<Vertex> points;
    void triangle(Vec a,Vec b,Vec c,int id,Color shade,float repeat=1);
    void quad(Vec a,Vec b,Vec c,Vec d,int id,Color shade,float repeat=1);
    void face(Vec origin,double size,int side,int material,Color shade);
    void box(Vec lo,Vec hi,int material,Color shade={1,1,1});
    void tube(Vec from,Vec to,double radius,int material,Color shade={1,1,1},int sides=8);
    void stone(Vec position,double radius,int material,Color shade={1,1,1},int rings=5,int sides=8);
};
namespace renderpacket { struct GeometryRevision; struct HudAtlases; struct Frame; struct PacketOnlyTag; struct TargetCaps; class RetainGeometry; class Recorder; enum class Target; }
struct Mesh {
    unsigned vao{},buffer{},indexBuffer{};
    int vertices{};
    viewvisibility::Sphere localSphere{};
    bool terrainSurface{},twoSidedLeaf{};
    std::shared_ptr<const renderpacket::GeometryRevision> packetGeometry; // null in ordinary GL
    std::uint64_t packetIdentity{}; // transient retained mesh identity, never saved
    Mesh()=default;
    Mesh(const Mesh&)=delete;
    Mesh& operator=(const Mesh&)=delete;
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;
    ~Mesh();
    void upload(const Geometry& data,bool stream=false);
    void uploadIndexed(const Geometry& data,const std::vector<unsigned>& indices);
    void uploadTerrain(Geometry& data);
    void clear();
};
struct Cut { Vec lo,hi; double ownerInset{}; };
// Camera-owned shading anchors copied from visible immutable chunk geometry.
struct GroundContact {Vec center{};float radius{};};
inline constexpr int MaxGroundContacts=8;
struct View {
    Vec camera{},forward{0,0,1},right{1,0,0},up{0,1,0};
    double near=0.025,far=160,fog=75;
    Color sky{0.34f,0.55f,0.62f};
    float ambient=0.62f;
    Color sunTint{1,1,1}; // neutral at midday; warmer near the horizon
    float fov=1.0f;
    int skyMode=0;
    float torchRange=0;
    bool microTorch=false; // visual beam profile; does not change gameplay visibility

    double detailBody=1.0; // local player scale, independent of render mesh tier
    bool forestLighting=false;
    bool dayCycle=false;
    Vec sun=unit({.42,.61,.67}),shadowSun=sun;
    float daylight=1,twilight=0,shadowWeight=1;
    double effectTime{};
    fieldweather::State weather{};
    std::array<Vec,2> gateLights{};
    int gateLightCount{};
    bool submerged=false; // camera is inside actual campaign water; rendering only
    bool coastalOptics=false; // seeded campaign sea plane, not lab/legacy maps
    bool verifiedSeaColumn=false; // actual admitted open column, not flooded pockets
    Vec waterExtinction{.185,.085,.052}; // Beer-Lambert exponent base 2 per metre

    Vec rustleCenter{}; // camera-relative before any float conversion
    float rustleRadius{},rustleStrength{};
    std::array<GroundContact,MaxGroundContacts> groundContacts{};
    int groundContactCount{};
    Vec fractalLight{}; // camera-relative in the shader, radius in world metres
    float fractalLightRadius{};
    std::array<Vec,2> sapLights{};
    int sapLightCount{};
    std::array<Vec,2> fractalCracks{};
    float fractalCrackRadius{},fractalCrackStrength{};
    Vec fractalHostAnchor{};
    float fractalHostFade{};
    int fractalHostMode{}; // 1: owner dissolve, 2: admit only its tagged story mesh
    bool sees(Box bounds,double aspect,double distance) const;
};
// User-selectable graphics settings, independent of saves and simulation.
struct GraphicsOptions {
    int resolution=100, aa=1, bloom=0, shadows=2, rays=2, distance=2, detail=2, foliage=2,
        vsync=1, fps=3, occlusion=0, shadowRange=2, anisotropy=0, shadowFilter=1,
        hdr=0, exposure=2, bloomThreshold=2, bloomQuality=1, backend=0;
    // The default Standard preset uses lightweight edge AA; saved explicit options are preserved.
    // motionBlur is a legacy v5 migration field; rendering never reads it.
    int sharpen=0,saturation=2,contrast=2,gamma=2,temperature=2,
        grain=0,vignette=0,motionBlur=0,depthOfField=0,
        bloomPower=2,bloomRadius=1,aoPower=2,aoRadius=2,
        fovScale=2,deband=0,toneCurve=1,weaponFX=2,upscaler=0; // 0 off, 1 quality, 2 balanced, 3 performance, 4 DLAA
    bool operator==(const GraphicsOptions&) const=default;
    static constexpr int Count=36;
    int value(int row) const;
    void adjust(int row,int direction);
    void preset(int level);
    int matchingPreset() const {
        // Match the fields each preset owns, not a last-clicked button.
        // preset() preserves FOV/renderer and picture presets preserve pacing;
        // Pace 120 overwrites VSync/FPS, so a pacing override invalidates it.
        auto actual=*this;
        actual.motionBlur=0;
        for(int level=0;level<int(graphicsbackend::PresetRenderPercents.size());++level){
            auto expected=actual;
            expected.preset(level);
            if(expected==actual)return level;
        }
        return -1;
    }
    std::string label(int row) const;
    void load(const std::filesystem::path& file);
    void save(const std::filesystem::path& file) const;
};
struct Light {
    Vec position;
    float strength=0;
    bool trail=false;
    // Linear tint for one of eight existing GLSL lights. Defaults preserve
    // the warm light used by lanterns and older saved-game scenes.
    Color tint{1.f,.79f,.49f};
};
class Renderer {
    std::shared_ptr<const renderpacket::HudAtlases> packetHudAtlases;
    std::unique_ptr<renderpacket::RetainGeometry> packetScope;
    std::unique_ptr<renderpacket::Recorder> ownedPacketRecorder;
    bool cpuPacketsOnly{};
    renderpacket::Recorder* packetRecorder{}; // non-owning, opt-in proof scope
    void beginPacketFrame();
    void finishPacketHud();
    void packetDraw(const Mesh&,renderpacket::Target,Vec,double,double,const Cut*,float,float,float,bool,double,double);
    std::array<unsigned,4> worldPrograms{};
    // Object numbers are local to the active OpenGL context, not process-wide.
    std::unordered_map<unsigned,std::unordered_map<std::string_view,int>> uniformCache;
    int uni(unsigned program,const char* name);
    void uvec(unsigned program,const char* name,Vec value);

    unsigned hudProgram{},skyProgram{},atlas{},geology{},northAtlas{},font{},menuFont{},hudVao{},hudBuffer{};
    bool northAtlasAttempted{};
    int width_{},height_{};
    unsigned sceneTarget{},sceneColor{},sceneDepth{};
    int sceneWidth{},sceneHeight{};
    unsigned msTarget{},msColor{},msDepth{};
    int msWidth{},msHeight{},msSamples{},maxSamples=1,sceneHDR=-1,msHDR=-1;
    int appliedAnisotropy=-1; float maxAnisotropy=1;
    bool msActive=false;
    // Hardware capabilities and effective frame-path health are separate
    // from saved player settings and never serialized.
    int maxTextureSize=2048,maxRenderbufferSize=2048;
    int effectiveResolutionPercent_=100;
    bool limitedByDriver_=false,postprocessingUnavailable_=false;
    graphicsbackend::TargetFailureLatch failedTargets_,failedMsTargets_;
    GraphicsOptions graphics_{};
    int activeBackend_=0; // the engine actually running, never conflated with requested backend
    int nativeSceneWidth_{},nativeSceneHeight_{},nativeSamples_=1;
    unsigned nativeUpscalerState_{},nativeTemporalMatched_{};
    bool nativeShadowReady_{};
    unsigned postProgram{};
    // GLSL uniforms retain their values until that program is relinked.
    struct PostUniformState {
        GraphicsOptions settings{};
        int width{},height{},sceneWidth{},sceneHeight{},aa=-1;
        double near{},far{};
        float fov{},phase{};
        bool logarithmic{},configured{},phaseSet{};
    } postUniforms;
    int hudUniformWidth{},hudUniformHeight{};
    bool hudSamplersConfigured{};

    int shadowSize=768,shadowRequest=-1;
    double shadowRadius=58.0;
    bool scaledScene=false;
    void beginScene();
    View view;
    viewvisibility::Frustum colorFrustum;
    std::array<Light,8> fieldLights{};
    double viewFog{};
    unsigned activeField{};
    struct DrawState {
        bool configured{},hasPose{},terrain{},twoSidedLeaf{};
        Vec origin;
        double angle{},pitch{},scale{},gait{},emissive{},grid{},bias{},fog{};
        int cutMode{};
        Cut cut{};
    };
    std::array<DrawState,4> fieldState{};
    bool logarithmicDepth{};
    unsigned canopyProgram{},canopyTarget{},canopyDepth{};
    unsigned creatureTarget{},creatureDepth{};
    bool creatureAvailable{},creatureActive{};
    int creatureSize=1024;
    Vec creatureCenter{};
    double creatureRadius=7,creatureDepthRange=21;
    bool canopyAvailable{},canopyValid{},canopyActive{};
    Vec canopyCenter{},canopySunDirection{};
    std::uint64_t canopyRevision{};
    void prepareCanopy(int requested);
    void configureCanopy(unsigned shader);

    void configureField(unsigned program);
    struct HudVertex { float x,y,u,v,r,g,b,a,font; };
    std::vector<HudVertex> hud;
    std::size_t hudCapacity{};
    std::array<void*,2> frameFences{};
    std::size_t frameIndex{};
    void glyph(float x,float y,float w,float h,int character,Color tint,bool menu=false);
public:
    // Caller retains ownership until detached; attach between frames.
    void recordPackets(renderpacket::Recorder* recorder){packetRecorder=recorder?recorder:ownedPacketRecorder.get();}
    const renderpacket::Frame* lastRecordedFrame() const;
    // Verification or a new native device cannot consume a CPU/GL-only cached atlas.
    void refreshRecordedCanopy(){if(packetRecorder)canopyValid=false;}
    void activeBackend(int backend){activeBackend_=backend;}
    int activeBackend() const{return activeBackend_;}
    // Actual presented target feedback is for UI only. Keep prospective
    // packet dimensions/sample counts separate from hardware allocations.
    void nativeTargetFeedback(unsigned w,unsigned h,unsigned samples,bool shadows){
        nativeSceneWidth_=int(w);nativeSceneHeight_=int(h);nativeSamples_=int(samples);nativeShadowReady_=shadows;
    }
    void nativeTemporalFeedback(unsigned state,unsigned matched){
        nativeUpscalerState_=state;nativeTemporalMatched_=matched;
    }
    unsigned nativeUpscalerState() const{return nativeUpscalerState_;}
    unsigned nativeTemporalMatched() const{return nativeTemporalMatched_;}
    std::string nativeUpscalerStatus() const{
        return nativeUpscalerState_==3?"DLSS active":nativeUpscalerState_==2?"TSU active / DLSS inactive":
            nativeUpscalerState_==1?"Spatial fallback / temporal unavailable":"Temporal off";
    }
    int displayRenderWidth() const{return activeBackend_==3&&nativeSceneWidth_>0?nativeSceneWidth_:internalRenderWidth();}
    int displayRenderHeight() const{return activeBackend_==3&&nativeSceneHeight_>0?nativeSceneHeight_:internalRenderHeight();}
    explicit Renderer(const std::filesystem::path& assets);
    Renderer(renderpacket::PacketOnlyTag,const std::filesystem::path& assets);
    Renderer(renderpacket::PacketOnlyTag,const std::filesystem::path& assets,renderpacket::TargetCaps caps);
    Renderer(const Renderer&)=delete;
    Renderer& operator=(const Renderer&)=delete;

    ~Renderer();
    void start(const View& v,int width,int height,const std::array<Light,8>& lights={});
    void draw(const Mesh& mesh,Vec origin={},double scale=1,double angle=0,const Cut* cut=nullptr,float emissive=0,float cellGrid=0,float lodBias=0,bool insideCut=false,double pitch=0,double gait=0);
    void rect(float x,float y,float w,float h,Color color);
    void overlay(bool enabled);
    void translucent(bool enabled);
    void drawSky();
    // Cached directional shadow map; no additional terrain generation.
    bool beginCanopy(std::uint64_t revision);
    bool canopyIntersects(Box bounds) const;
    void shadowTree(const Mesh& mesh,Vec origin);
    bool beginCreatureShadow(Vec center,double radius);
    void shadowCreature(const Mesh& mesh,Vec origin,double scale,double heading,double pitch);
    void endCreatureShadow();
    void endCanopy();
    void setNorthTexture();
    void distanceFog(double distance);
    void faceCulling(bool enabled);
    void vellum(float x,float y,float w,float h,Color color);
    void diamond(float x,float y,float w,float h,Color color);
    void line(float x,float y,float w,float h,Color color);
    void title(float x,float y,std::string_view value,Color tint,float scale=1);
    void text(float x,float y,std::string_view text,Color tint,float scale=1);
    float textWidth(std::string_view s,float scale=1) const;
    void finishHud();
    void renderScale(int percent){graphics_.resolution=std::clamp(percent,25,200);}
    int activeSamples() const{return msActive?msSamples:1;}
    std::string graphicsLabel(int row) const;
    int renderScale() const {return graphics_.resolution;}
    int effectiveRenderScale() const {return effectiveResolutionPercent_;}
    // Dimensions actually used for the last successfully allocated scene;
    // direct rendering/fallback correctly reports the native drawable.
    int internalRenderWidth() const {return scaledScene?sceneWidth:width_;}
    int internalRenderHeight() const {return scaledScene?sceneHeight:height_;}
    bool postprocessingUnavailable() const {return postprocessingUnavailable_;}
    bool renderScaleLimitedByDriver() const {return limitedByDriver_;}
    GraphicsOptions& graphics(){return graphics_;}
    const GraphicsOptions& graphics() const{return graphics_;}
    void settle();
    void screenshot(const std::filesystem::path& destination) const;
    int width() const { return width_; }
    int height() const { return height_; }
};

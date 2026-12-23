#pragma once
// CPU-only description of submitted desktop render work. No GL/DX handles,
// backend SDK types, game pointers, or persisted user data are retained.
#include "render.hpp"
#include <memory>
#include <optional>
#include <utility>
#include <variant>

namespace renderpacket {
struct GeometryRevision {
    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
    bool streamed{};
};
using GeometryRef=std::shared_ptr<const GeometryRevision>;

// Current renderer and mesh upload sites are on the draw thread. Scope this
// before bootstrap/assets, since old GPU-only meshes can't be read back here.
enum class PacketMode { RecordGl, CpuOnly };
struct PacketOnlyTag {};
inline constexpr PacketOnlyTag PacketOnly{};
struct TargetCaps { int textureSize=8192,renderbufferSize=8192,samples=1; };
class RetainGeometry {
    static inline thread_local unsigned depth_{},cpuDepth_{};
    bool cpu_{};
public:
    explicit RetainGeometry(PacketMode mode=PacketMode::RecordGl):cpu_(mode==PacketMode::CpuOnly){
        ++depth_;if(cpu_)++cpuDepth_;
    }
    ~RetainGeometry(){--depth_;if(cpu_)--cpuDepth_;}
    RetainGeometry(const RetainGeometry&)=delete;
    RetainGeometry& operator=(const RetainGeometry&)=delete;
    static bool enabled(){return depth_!=0;}
    static bool packetOnly(){return cpuDepth_!=0;}
};

enum class DepthCompare { Less, LessEqual, Other };
enum class BlendMode { Disabled, StraightAlpha };
enum class Target { Scene, CanopyDepth, CreatureDepth };
enum class NorthSkinSource { FontFallback, Dedicated };
struct DrawState {
    bool depthTest=true,depthWrite=true,cullBack{};
    DepthCompare compare=DepthCompare::Less;
    BlendMode blend=BlendMode::Disabled;
};
struct MeshDraw {
    GeometryRef geometry;
    std::uint64_t identity{}; // process-local identity; never serialized
    Target target=Target::Scene;
    DrawState state{};
    viewvisibility::Sphere localBounds{};
    NorthSkinSource northSkin=NorthSkinSource::FontFallback;
    Vec origin{};
    double scale=1,yaw{},pitch{},gait{},fog{};
    float emissive{},cellGrid{},lodBias{};
    int elementCount{};
    bool indexed{},terrain{},twoSidedLeaf{},insideCut{};
    std::optional<Cut> cut;
};
struct ShadowPass {
    enum class Action { Begin, End, Reuse };
    Target target{};
    Action action{};
    Vec center{},sun{},right{},up{};
    double radius{},depthRange{};
    int atlasSize{};
    std::uint64_t revision{};
};
struct SkyPass { DrawState state{}; };
struct PostPass {
    int drawableWidth{},drawableHeight{},sceneWidth{},sceneHeight{};
    int samples=1,effectiveAA{};
    bool depthResolve{},logarithmicDepth{};
    GraphicsOptions settings;
};
struct HudVertex { float x,y,u,v,r,g,b,a,font; };
struct HudAtlases {
    static constexpr unsigned GlyphWidth=256,GlyphHeight=180,MenuWidth=384,MenuHeight=204;
    std::array<std::uint8_t,GlyphWidth*GlyphHeight> glyphs{};
    std::array<std::uint8_t,MenuWidth*MenuHeight> menu{};
};
struct HudPass {
    DrawState state{};
    std::vector<HudVertex> triangles;
    std::shared_ptr<const HudAtlases> atlases;
};
using Command=std::variant<MeshDraw,ShadowPass,SkyPass,PostPass,HudPass>;
struct Frame {
    View view;
    GraphicsOptions settings;
    std::array<Light,8> lights{};
    int drawableWidth{},drawableHeight{},sceneWidth{},sceneHeight{},samples=1;
    bool offscreen{},logarithmicDepth{},plannedTargets{};
    NorthSkinSource northSkin=NorthSkinSource::FontFallback;
    // A Reuse can only replay if the consumer already has that exact shadow
    // revision. The packet never claims to contain cached depth texels.
    bool requiresCachedCanopy{},complete{};
    std::size_t missingGeometry{};
    std::vector<Command> commands;
};
class Consumer {
public:
    virtual ~Consumer()=default;
    virtual bool submit(const Frame& frame)=0;
};
class Recorder {
    Frame pending_;
    std::optional<Frame> complete_;
    bool recording_{};
public:
    DrawState state{};
    void start(Frame frame,DrawState initial){
        pending_=std::move(frame);
        state=initial;
        recording_=true;
    }
    template<class Event> void record(Event&& event){
        if(!recording_)return;
        pending_.commands.emplace_back(std::forward<Event>(event));
    }
    void mesh(MeshDraw event){
        if(!recording_)return;
        if(!event.geometry)++pending_.missingGeometry;
        record(std::move(event));
    }
    void cachedCanopy(){if(recording_)pending_.requiresCachedCanopy=true;}
    void finish(){
        if(!recording_)return;
        recording_=false;
        pending_.complete=true;
        complete_=std::move(pending_);
    }
    const Frame* frame() const{return complete_?&*complete_:nullptr;}
    std::optional<Frame> take(){return std::exchange(complete_,std::nullopt);}
};
}

#include "quest-realism-gles.hpp"
// Native Quest lab, not yet the full !Scale world renderer.
#include <android_native_app_glue.h>
#include <android/log.h>
#include <string_view>
#include <jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "vr-stereo.hpp"
#include "vr-terrain.hpp"
#include "vr-rig.hpp"
#include "vr-selection.hpp"
#include "vr-world.hpp"
#include "vr-mining-stroke.hpp"
#include "quest-lab-art.hpp"
#include "witness-horror.hpp"
#include "vr-arena.hpp"
#include "vr-terrain-upload.hpp"
#include "vr-stream.hpp"
#include "vr-residency.hpp"
#include "vr-chunk-worker.hpp"
#include "vr-visibility.hpp"
#include "leviathan-quest-swim.hpp"
#include "leviathan-swim-terrain.hpp"
#include "vr-save-worker.hpp"
#include "vr-save-schedule.hpp"
#include "vr-swapchain.hpp"
#include "vr-openxr-session.hpp"
#include "vr-fractal-bridge.hpp"
#include "vr-hand-tracking.hpp"
#include "quest-gpu-timer.hpp"
#include "quest-coop-audio.hpp"
#include "quest-coop-scene.hpp"
#include <chrono>
#include <memory>
#include <array>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <string>
#include <algorithm>

namespace {
template<class T> T xrStruct(XrStructureType type){T value{};value.type=type;return value;}
void check(XrResult r,const char* where){if(XR_FAILED(r)||r==XR_SESSION_LOSS_PENDING)throw std::runtime_error(std::string(where)+": "+std::to_string(r));}
#define XR(call) check((call),#call)
void require(bool b,const char* message){if(!b)throw std::runtime_error(message);}
void log(const char* s){__android_log_print(ANDROID_LOG_INFO,"ScaleQuest", "%s",s);}
// Close a frame already begun even if rendering fails. Do not submit an
// incomplete projection layer. A failed end call is never retried.
struct FrameEnd {
    XrSession session;
    XrFrameEndInfo info=xrStruct<XrFrameEndInfo>(XR_TYPE_FRAME_END_INFO);
    FrameEnd(XrSession s, XrTime time):session(s){
        info.displayTime=time;
        info.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    }
    FrameEnd(const FrameEnd&)=delete;
    FrameEnd& operator=(const FrameEnd&)=delete;
    ~FrameEnd(){if(session!=XR_NULL_HANDLE)(void)xrEndFrame(session,&info);}
    void submit(const XrCompositionLayerBaseHeader* layer){
        info.layerCount=layer?1:0;
        info.layers=layer?&layer:nullptr;
        const auto s=session;
        session=XR_NULL_HANDLE;
        XR(xrEndFrame(s,&info));
    }
};
struct Eye {
    XrSwapchain swap{XR_NULL_HANDLE};
    int width{},height{};
    std::vector<XrSwapchainImageOpenGLESKHR> images;
    GLuint fbo{},depth{};
};
struct Lab {
    XrInstance instance{XR_NULL_HANDLE};XrSystemId system{XR_NULL_SYSTEM_ID};
    XrSession session{XR_NULL_HANDLE};XrSpace space{XR_NULL_HANDLE};
    EGLDisplay display{EGL_NO_DISPLAY};EGLContext context{EGL_NO_CONTEXT};EGLSurface surface{EGL_NO_SURFACE};
    EGLConfig config{};std::array<Eye,2> eyes;
    scalevr::StereoImages stereoImages;
    unsigned consecutiveImageMisses{};
    GLuint program{},vao{},vbo{},comfortProgram{},skyProgram{};GLint skyTangents{},skyForward{},skyRight{},skyUp{},skyClock{},skyWet{},skyDread{};GLint matrix{},fogCenter{},fogRadius{},fogTint{},comfortStrength{},realismEye{},realismClock{},realismWet{},realismMaterial{},realismDread{},realismWitnessInvScale{},realismFaunaShadowOpacity{};
    float realismTime{};
    scalevr::SessionLifecycle lifecycle;
    bool &running=lifecycle.running,&exit=lifecycle.exit,&focused=lifecycle.focused;
    XrActionSet controls{XR_NULL_HANDLE};
    XrAction aim{XR_NULL_HANDLE},turn{XR_NULL_HANDLE},walk{XR_NULL_HANDLE},comfortAction{XR_NULL_HANDLE},select{XR_NULL_HANDLE},teleportAction{XR_NULL_HANDLE},
        fillAction{XR_NULL_HANDLE},shrinkAction{XR_NULL_HANDLE},growAction{XR_NULL_HANDLE},
        buildAction{XR_NULL_HANDLE},removeAction{XR_NULL_HANDLE},modeAction{XR_NULL_HANDLE},haptic{XR_NULL_HANDLE};
    std::array<XrPath,2> hands{};
    std::array<XrSpace,2> handSpaces{};
    scalevr::TrackingRig rig;
    scalevr::FractalResidence miniature;
    scalevr::ComfortScale comfortScale;
    scalevr::ScaleGesture scaleGesture;
    scalevr::XrPinchReader pinchReader;
    std::optional<double> miniatureFloor;double miniatureFall{};unsigned miniatureDrawRevision=~0u;
    bool smoothTurning=false;
    scalevr::coop::Client coop;
    scalevr::coop::Audio coopAudio;
    bool coopRequested=false,coopInitialPose=false,coopMicPermission=false,coopTorch=false;
    double coopTargetHeight=PlayerHeight;
    std::optional<Vec> coopLastHead;
    scalevr::Quaternion coopHeadOrientation{};
    uint64_t coopMeshRevision=~uint64_t(0);
    double coopMeshRadius=0.;
    Vec coopMeshOrigin{};
    uint64_t coopMeshAt=0;
    static uint64_t coopNow(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
    void coopSuspend(){coopAudio.close();coop.suspend();coopLastHead.reset();}
    void loadCoop(android_app* app){
        if(!app->activity->internalDataPath)return;
        const std::filesystem::path dir(app->activity->internalDataPath),file=dir/"coop-join.txt";
        std::error_code ec;
        if(!std::filesystem::exists(file,ec)||ec)return;
        coopRequested=true; // even malformed explicit join never touches the solo save
        std::ifstream in(file,std::ios::binary);std::array<char,181> text{};
        in.read(text.data(),text.size());const auto n=size_t(in.gcount());in.close();
        if(!std::filesystem::remove(file,ec)||ec){log("Co-op launch request could not be consumed; offline");return;}
        const auto config=scalevr::coop::parseConfig(std::string_view(text.data(),n));
        std::fill(text.begin(),text.end(),0);
        if(!config){log("Invalid co-op launch request; offline");return;}
        auto key=config->voiceMode==scale::voice::Mode::Muted?std::nullopt:scale::voice::loadKey(dir/"coop-voice.key");
        // One-shot private debug configuration, never an exported Intent.
        if(config->voiceMode!=scale::voice::Mode::Muted){
            std::filesystem::remove(dir/"coop-voice.key",ec);
            if(ec){if(key)scale::voice::wipeKey(*key);log("Co-op key could not be consumed; offline");return;}
        }
        std::array<uint8_t,8> entropy{};uint64_t nonce=0;
        if(scale::voice::secureRandom(entropy))for(auto b:entropy)nonce=(nonce<<8)|b;
        JNIEnv* env=nullptr;
        auto* vm=app->activity->vm;
        const auto envState=vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6);
        const bool attachedHere=envState==JNI_EDETACHED&&vm->AttachCurrentThread(&env,nullptr)==JNI_OK;
        if((envState==JNI_OK||attachedHere)&&env){
            auto cls=env->GetObjectClass(app->activity->clazz);
            if(cls){
                auto method=env->GetMethodID(cls,"checkSelfPermission","(Ljava/lang/String;)I");
                auto perm=env->NewStringUTF("android.permission.RECORD_AUDIO");
                if(method&&perm)coopMicPermission=env->CallIntMethod(app->activity->clazz,method,perm)==0;
                if(perm)env->DeleteLocalRef(perm);
                env->DeleteLocalRef(cls);
            }
            if(env->ExceptionCheck()){env->ExceptionClear();coopMicPermission=false;}
            if(attachedHere)vm->DetachCurrentThread();
        }
        if(coop.connect(*config,key,nonce,coopNow()))log("Co-op join requested; awaiting host admission");
        else log("Co-op join failed closed");
        if(key)scale::voice::wipeKey(*key);
    }
    GLuint handVao{},handVbo{},selectionVao{},selectionVbo{};
    scalevr::LabWorld world{true};
    scalevr::StreamPlan stream;
    scalevr::PhysicalResidency physicalResidency;
    bool physicalHeadKnown=false;
    scalevr::ChunkWorker chunkWorker;
    scalevr::VisibilityCache visibilityCache;
    scalevr::VisibilityPlan visibility;
    std::optional<Vec> landingDemand;
    struct Mesh {GLuint vao{},vbo{};GLsizei count{};};
    struct Chunk {Mesh terrain,blocks;};
    Mesh coopTerrain,coopDevices,coopTorchMesh,coopScoutMesh,coopChestMesh,coopWitnessMesh,coopNorthMesh,coopStatusMesh;
    std::array<Mesh,3> coopAvatarMesh{},coopRadioMesh{};
    void initCoopMeshes(){
        for(unsigned i=0;i<3;++i)uploadMesh(coopAvatarMesh[i],scalevr::coop::vertices(scale::coop_art::avatar(i)));
        const auto radios=scale::coop_art::radios();
        for(unsigned i=0;i<3;++i)uploadMesh(coopRadioMesh[i],scalevr::coop::vertices(radios[i]));
        Geometry g;g.tube({0,0,0},{0,0,-.24},.025,Stone,{.87f,.95f,.67f},12);
        uploadMesh(coopTorchMesh,scalevr::coop::vertices(g));g={};
        g.box({-.70,-.3,-1.4},{.70,.35,1.4},Stone,{.27f,.36f,.37f});g.stone({0,.35,-.65},.45,Stone,{.14f,.65f,.65f},12,18);
        uploadMesh(coopScoutMesh,scalevr::coop::vertices(g));g={};
        g.box({-.32,0,-.23},{.32,.36,.23},Timber,{.4f,.29f,.18f});g.box({-.34,.34,-.25},{.34,.48,.25},Stone,{.27f,.36f,.37f});
        uploadMesh(coopChestMesh,scalevr::coop::vertices(g));g={};
        g.tube({0,0,0},{0,1.42,0},.12,Stone,{.075f,.075f,.08f},12);g.stone({0,1.60,0},.16,Stone,{.15f,.15f,.15f},12,20);
        g.stone({-.055,1.63,-.13},.026,Stone,{.98f,.08f,.12f});g.stone({.055,1.63,-.13},.026,Stone,{.98f,.08f,.12f});
        uploadMesh(coopWitnessMesh,scalevr::coop::vertices(g));g={};
        g.box({-.3,0,-.2},{.3,.6,.2},Stone,{.8f,.09f,.53f});uploadMesh(coopNorthMesh,scalevr::coop::vertices(g));g={};
        g.stone({0,0,0},.045,Stone,{.25f,.90f,.65f});uploadMesh(coopStatusMesh,scalevr::coop::vertices(g));
    }
    void updateCoopMesh(uint64_t now){
        if(!coop.ready())return;
        const auto center=coop.local().feet+Vec{0,coop.local().height*.5,0};
        const double radius=std::clamp(12.*coop.local().height/PlayerHeight,.05,12.);
        if(coopMeshRevision==coop.revision&&length(center-coopMeshOrigin)<radius*.24&&
           std::abs(radius-coopMeshRadius)<radius*.25)return;
        if(coopMeshRevision==coop.revision&&now-coopMeshAt<140)return;
        coopMeshOrigin=center;coopMeshRadius=radius;coopMeshRevision=coop.revision;coopMeshAt=now;
        uploadMesh(coopTerrain,scalevr::coop::terrainMesh(*coop.terrain(),center,radius));
        uploadMesh(coopDevices,scalevr::coop::devices(*coop.snapshot(),center,radius));
    }
    void drawCoopEye(const scalevr::Matrix& m,Vec eye){
        if(!coop.ready())return;
        glUniform1f(fogRadius,0);glUniform1i(realismMaterial,0);
        glUniform3f(realismEye,float(eye.x),float(eye.y),float(eye.z));
        glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        auto draw=[](const Mesh& mesh){if(mesh.count){glBindVertexArray(mesh.vao);glDrawArrays(GL_TRIANGLES,0,mesh.count);}};
        draw(coopTerrain);draw(coopDevices);
        auto part=[&](const Mesh& mesh,Vec p,double size,double heading,double pitch=0.){
            auto q=scalevr::compose({0,std::sin(heading*.5),0,std::cos(heading*.5)},{std::sin(pitch*.5),0,0,std::cos(pitch*.5)});
            auto transform=scalevr::model({p-coopMeshOrigin,q});
            for(int c=0;c<3;++c)for(int r=0;r<3;++r)transform[c*4+r]*=float(size);
            const auto mat=scalevr::multiply(m,transform);
            glUniformMatrix4fv(matrix,1,GL_FALSE,mat.data());
            const auto local=scalevr::rotate({-q.x,-q.y,-q.z,q.w},eye-(p-coopMeshOrigin))/size;
            glUniform3f(realismEye,float(local.x),float(local.y),float(local.z));draw(mesh);
        };
        const auto& scene=coop.scene();const auto now=coopNow();
        for(uint8_t i=0;i<4;++i){
            const auto& u=scene.radios.units[i];
            if(u.tier&&u.dropped)part(coopRadioMesh[u.tier-1],u.point,u.scale,0.);
            if(i==coop.local().slot)continue;
            if(auto a=coop.visual(i,now)){
                const double size=a->height/PlayerHeight;
                const unsigned pose=scene.life[i].downed||a->posture==scale::net::Posture::Crouch?1:a->posture==scale::net::Posture::Swim?2:0;
                part(coopAvatarMesh[pose],a->feet,size,-a->yaw,pose==2?-.9:0.);
                if(a->torch)part(coopTorchMesh,a->feet+Vec{0,1.33*size,0},size,-a->yaw,a->pitch);
                if(u.tier&&!u.dropped)part(coopRadioMesh[u.tier-1],a->feet+Vec{std::cos(a->yaw)*.24*size,.63*size,std::sin(a->yaw)*.24*size},size,-a->yaw);
                if(scene.life[i].downed)part(coopStatusMesh,a->feet+Vec{0,a->height,0},size,0.);
            }
        }
        if(coop.local().slot<4){
            const auto& u=scene.radios.units[coop.local().slot];
            if(u.tier&&!u.dropped&&coop.radioRoute()){
                const double size=coop.local().height/PlayerHeight,heading=coop.local().yaw;
                const auto eyeAt=scale::net::lifeEye(coop.local().feet,coop.local().height);
                part(coopRadioMesh[u.tier-1],eyeAt+viewDirection(heading,coop.local().pitch)*(.54*size)+Vec{std::cos(heading)*.19*size,-.27*size,std::sin(heading)*.19*size},size,-heading);
            }
        }
        if(scene.radios.relay)part(coopRadioMesh[2],scene.radios.tower,1,0);
        if(scene.scoutPresent)part(coopScoutMesh,scene.scout,1,-scene.scoutYaw);
        if(scene.chestPresent)part(coopChestMesh,scene.chest,1,0);
        if(scene.witnessPresent)part(coopWitnessMesh,scene.witness,scene.witnessScale,-scene.witnessYaw);
        if(scene.northPresent&&scene.northAnomaly)part(coopNorthMesh,scene.northHome,1,0);
    }

    leviathan::WaterArea pool{world};
    leviathan::TrackedSwimmer swim;
    Mesh waterMesh,miniatureMesh,wristGauge,miningCracks;
    scalevr::LabMiningStroke mining;
    int miningDrawStage=-1;
    scalevr::QuestWitnessArt witnessArt;
    Mesh witnessBody,witnessMantle,witnessHead;
    std::array<Mesh,2> witnessEyes;
    std::array<std::array<Mesh,fractal_fauna_art::GaitFrames>,3> faunaMeshes,faunaShadowMeshes;
    fractal_fauna::Colony fauna;
    Vec sharedViewer{};
    double witnessDread{};
    std::uint64_t witnessWorldGeneration=~std::uint64_t(0);
    std::array<Mesh,3> miniatureMarkers;
    static constexpr auto miniatureLocations=scalevr::QuestMiniatureLocations;
    std::array<Mesh,16> johnParts{};
    std::array<Mesh,2> reefFishParts{};
    std::array<Chunk,scalevr::ChunkCount> chunks{};
    Vec streamCenter{};
    unsigned streamLoads{},streamEvictions{},streamAsync{},streamStale{},streamUrgent{};
    double visibleRadius{};
    static void freeMesh(Mesh& m){if(m.vbo)glDeleteBuffers(1,&m.vbo);if(m.vao)glDeleteVertexArrays(1,&m.vao);m={};}
    static void uploadMesh(Mesh& m,const std::vector<scalevr::TerrainVertex>& vertices){
        if(vertices.empty()){freeMesh(m);return;}
        if(!m.vao){
            glGenVertexArrays(1,&m.vao);glGenBuffers(1,&m.vbo);
            glBindVertexArray(m.vao);glBindBuffer(GL_ARRAY_BUFFER,m.vbo);
            glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(scalevr::TerrainVertex),nullptr);
            glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(scalevr::TerrainVertex),reinterpret_cast<void*>(3*sizeof(float)));
        }else glBindBuffer(GL_ARRAY_BUFFER,m.vbo);
        glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(scalevr::TerrainVertex),vertices.data(),GL_STATIC_DRAW);
        m.count=GLsizei(vertices.size());
    }
    void initWater(){
        const float x0=leviathan::WaterArea::MinX,x1=leviathan::WaterArea::MaxX,z0=leviathan::WaterArea::MinZ,z1=leviathan::WaterArea::MaxZ,y=float(pool.surface);
        auto v=[&](float x,float z){return scalevr::TerrainVertex{x,y,z,.035f,.30f,.43f};};
        uploadMesh(waterMesh,{v(x0,z0),v(x0,z1),v(x1,z1),v(x0,z0),v(x1,z1),v(x1,z0)});
        if(swim.enableSharedTerrainWater(world,pool,true))
            log("VR_SWIM shared canonical terrain-water field + autonomous reef creature ready");
        else
            log("VR_SWIM shared canonical terrain-water admission failed; swimming remains fail-closed");
        auto source=leviathan::johnProxy();
        std::array<std::vector<scalevr::TerrainVertex>,16> parts;
        for(auto index:source.indices){auto p=source.vertices[index];float shade=float(.60+.40*std::max(0.,p.normal.y));
            bool skin=p.bone==2||p.bone==3||p.bone==6||p.bone==9;
            parts[p.bone].push_back({float(p.position.x),float(p.position.y),float(p.position.z),
                (skin?.72f:.13f)*shade,(skin?.52f:.15f)*shade,(skin?.39f:.18f)*shade});
        }
        for(size_t i=0;i<parts.size();++i)uploadMesh(johnParts[i],parts[i]);
        auto fishSegment=[](double length,double volume,bool tail,float r,float g,float b){
            std::vector<scalevr::TerrainVertex> vertices;
            const double axial=length*.5;
            const double minor=std::sqrt(3.*volume/(4.*Pi*axial));
            const std::array<std::pair<double,double>,5> rings{{
                {-.5,.04},{-.34,.78},{0.,1.},{.34,.78},{.5,.05}}};
            constexpr int sides=12;
            auto vertex=[&](double z,double angle,double radius){
                return scalevr::TerrainVertex{float(std::cos(angle)*minor*radius),
                    float(std::sin(angle)*minor*radius),float(z*length),r,g,b};
            };
            for(size_t ring=0;ring+1<rings.size();++ring)for(int side=0;side<sides;++side){
                const double a0=2.*Pi*side/sides;
                const double a1=2.*Pi*(side+1)/sides;
                const auto p0=vertex(rings[ring].first,a0,rings[ring].second);
                const auto p1=vertex(rings[ring].first,a1,rings[ring].second);
                const auto p2=vertex(rings[ring+1].first,a1,rings[ring+1].second);
                const auto p3=vertex(rings[ring+1].first,a0,rings[ring+1].second);
                vertices.insert(vertices.end(),{p0,p1,p2,p0,p2,p3});
            }
            if(tail){
                const double z=length*.43,fin=length*.20;
                const auto root=scalevr::TerrainVertex{0,0,float(z),r,g,b};
                for(double side:{-1.,1.}){
                    const auto tip=scalevr::TerrainVertex{float(side*minor*1.9f),0.f,
                        float(z+fin),r*.72f,g*.82f,b};
                    const auto outer=scalevr::TerrainVertex{float(side*minor*1.2f),
                        float(minor*.75),float(z+fin*.35),r*.72f,g*.82f,b};
                    vertices.insert(vertices.end(),{root,outer,tip});
                }
            }
            return vertices;
        };
        const double trunk=leviathan::ReefFish.length*(1.-leviathan::DynamicTail::TailLengthFraction);
        const double tail=leviathan::ReefFish.length*leviathan::DynamicTail::TailLengthFraction;
        uploadMesh(reefFishParts[0],fishSegment(trunk,leviathan::ReefFish.volume*(1.-leviathan::DynamicTail::TailFraction),false,.10f,.68f,.82f));
        uploadMesh(reefFishParts[1],fishSegment(tail,leviathan::ReefFish.volume*leviathan::DynamicTail::TailFraction,true,.06f,.48f,.68f));
        log("VR_SWIM pool, John proxy and autonomous reef creature meshes ready");
    }
    void drawWater(const scalevr::Matrix& m){
        if(arenaMode)return;
        glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        if(swim.wet){
            Vec center=pool.world(swim.swimmer.rigid.body.position);
            // Head/neck hidden in first person. Never apply body roll to the eye camera.
            for(int bone=0;bone<16;++bone)if(bone!=2&&bone!=3&&johnParts[bone].count){
                const auto model=scalevr::model(leviathan::proxyPart(swim.swimmer,center,bone));
                auto transform=scalevr::multiply(m,model);glUniformMatrix4fv(matrix,1,GL_FALSE,transform.data());
                glBindVertexArray(johnParts[bone].vao);glDrawArrays(GL_TRIANGLES,0,johnParts[bone].count);
            }
            glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        }
        if(swim.autonomyEnabled&&swim.autonomousAnimal){
            const auto& fish=*swim.autonomousAnimal;
            const std::array<const leviathan::RigidSwimBody*,2> segments{{&fish.torso,&fish.tail}};
            for(size_t i=0;i<segments.size();++i){
                const scalevr::Pose pose{pool.world(segments[i]->body.position),segments[i]->orientation};
                const auto model=scalevr::model(pose);
                const auto transform=scalevr::multiply(m,model);
                glUniformMatrix4fv(matrix,1,GL_FALSE,transform.data());
                glBindVertexArray(reefFishParts[i].vao);
                glDrawArrays(GL_TRIANGLES,0,reefFishParts[i].count);
            }
            glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        }
        // Shared eye-space optical response; no changed pool collision or
        // vertex displacement, and no temporal smearing of headset motion.
        glUniform1i(realismMaterial,2);
        glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);glBindVertexArray(waterMesh.vao);glDrawArrays(GL_TRIANGLES,0,waterMesh.count);
        glDepthMask(GL_TRUE);glDisable(GL_BLEND);glUniform1i(realismMaterial,0);
    }
    void updateLabArt(Vec viewer,double dt){
        sharedViewer=viewer;
        if(arenaMode||swim.wet){fauna.reset();witnessDread=0.;return;}
        if(witnessWorldGeneration!=world.saveGeneration){
            witnessWorldGeneration=world.saveGeneration;
            const auto support=witnessArt.anchorChosen?world.height(witnessArt.anchor):std::nullopt;
            const bool unchanged=witnessArt.ready&&support&&world.landing(witnessArt.anchor)&&std::abs(*support-witnessArt.anchor.y)<1e-6;
            if(!unchanged&&witnessArt.build(world)){
                uploadMesh(witnessBody,witnessArt.body);uploadMesh(witnessMantle,witnessArt.mantle);uploadMesh(witnessHead,witnessArt.head);
                for(unsigned i=0;i<2;++i)uploadMesh(witnessEyes[i],witnessArt.eyes[i]);
            }else if(!unchanged){witnessBody.count=witnessMantle.count=witnessHead.count=0;for(auto& eye:witnessEyes)eye.count=0;}
        }
        const Vec head=witnessArt.worldPoint(witnessArt.skull);
        const Vec to=head-viewer;const double range=length(to);
        bool visible=witnessArt.ready&&range>.01&&range<28.;
        if(visible){
            const auto ray=unit(to);
            visible=!world.terrainRay(viewer,ray,range-.01)&&!world.hitBlock(viewer,ray,range-.01);
        }
        witnessDread=dread::lockStep(witnessDread,dread::lockTarget(range,0.,visible),dt);
        scalevr::updateQuestFauna(fauna,world,miniature,viewer-Vec{0,1.5*rig.scale,0},dt);
    }
    void drawLabArt(const scalevr::Matrix& m,Vec eye){
        if(arenaMode||swim.wet)return;
        auto part=[&](const Mesh& mesh,Vec p,scalevr::Quaternion q,int material){
            if(!mesh.count)return;
            const auto transform=scalevr::multiply(m,scalevr::model({p,q}));
            glUniformMatrix4fv(matrix,1,GL_FALSE,transform.data());glUniform1i(realismMaterial,material);
            const auto local=scalevr::rotate({-q.x,-q.y,-q.z,q.w},eye-p);
            glUniform3f(realismEye,float(local.x),float(local.y),float(local.z));
            glBindVertexArray(mesh.vao);glDrawArrays(GL_TRIANGLES,0,mesh.count);
        };
        if(witnessArt.ready&&length(witnessArt.anchor-sharedViewer)<28.){
            const auto heading=scalevr::questYaw(witnessArt.heading);
            part(witnessBody,witnessArt.anchor,heading,5);
            part(witnessHead,witnessArt.worldPoint(witnessArt.skull),heading,5);
            for(unsigned i=0;i<2;++i)
                part(witnessEyes[i],witnessArt.worldPoint(witnessArt.skull+witnessArt.sockets[i]),witnessArt.eyeOrientation(i,sharedViewer),0);
            glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
            part(witnessMantle,witnessArt.anchor,heading,4);
            glDepthMask(GL_TRUE);glDisable(GL_BLEND);
        }
        for(const auto& animal:fauna.animals)if(animal.alive){
            const auto frame=unsigned(std::floor(animal.clock*(animal.alarm>0.?11.:6.)))%fractal_fauna_art::GaitFrames;
            const auto heading=scalevr::questYaw(animal.heading);
            const bool flying=animal.kind==fractal_fauna::Species::Mote;
            if(miniature.parent){
                if(const auto ground=fractal_fauna_art::shadowGround(*miniature.parent,miniature.parentDeferred,animal.feet)){
                    glUniform1f(realismFaunaShadowOpacity,flying?.56f:float(1.-.65*std::clamp(fractal_fauna::poseLift(animal)/.0035,0.,1.)));
                    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
                    part(faunaShadowMeshes[unsigned(animal.kind)][frame],{animal.feet.x,*ground,animal.feet.z},heading,6);
                    glDepthMask(GL_TRUE);glDisable(GL_BLEND);
                }
            }
            part(faunaMeshes[unsigned(animal.kind)][frame],animal.feet+Vec{0,fractal_fauna::poseLift(animal)-(flying?0.:.00020),0},heading,7);
        }
        glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());glUniform1i(realismMaterial,0);
        glUniform3f(realismEye,float(eye.x),float(eye.y),float(eye.z));
    }
    void updateSwimming(XrTime time,Vec head,const scalevr::TrackingRig::Hands& raw,std::array<std::optional<scalevr::Pose>,2>& controllers){
        Vec worldHead=rig.toWorld({head,{}}).position;
        Vec center=worldHead-Vec{0,leviathan::WaterArea::EyeOffset,0};
        const bool wasWet=swim.wet;
        leviathan::TrackedPalms palms;
        for(size_t i=0;i<2;++i)if(controllers[i]&&raw[i]){
            palms[i]=leviathan::TrackedPalm{controllers[i]->position-center,scalevr::rotate(controllers[i]->orientation,{0,0,-1}),
                scalevr::rotate(rig.orientation(),raw[i]->position)};
        }
        const Vec delta=swim.frame(pool,center,rig.orientation(),palms,time,focused&&!arenaMode&&rig.scale==1.,
            [](Vec)->std::optional<double>{return {};},leviathan::SwimTerrainContact{world},&world);
        rig.origin+=delta; // translation only, both eye orientations remain tracked
        for(auto& h:controllers)if(h)h->position+=delta;
        if(wasWet!=swim.wet)__android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM wet=%d ticks=%u",int(swim.wet),swim.ticks);
    }
    void loadChunk(int id){
        uploadMesh(chunks[id].terrain,scalevr::chunkTerrain(world,id));
        uploadMesh(chunks[id].blocks,scalevr::chunkStructures(world,id));++streamLoads;
    }
    void evictChunk(int id){freeMesh(chunks[id].terrain);freeMesh(chunks[id].blocks);++streamEvictions;}
    void streamWorld(Vec head,const std::array<XrView,2>& views,double dt){
        if(!scalevr::finite(head))return;
        // Physics demand remains separate from stereo visibility.
        Vec ahead=head;
        if(physicalHeadKnown && std::isfinite(dt) && dt>0){
            Vec motion=head-streamCenter;
            if(length(motion)<4*rig.scale){
                motion=motion*std::min(4.,.25/dt);
                const double speed=length(motion);
                if(speed>4*rig.scale)motion=motion*(4*rig.scale/speed);
                ahead=head+motion;
            }
        }
        physicalHeadKnown=true;
        std::array<scalevr::PhysicalInterest,4> physical{};
        std::size_t count=0;
        physical[count++]=scalevr::sweptInterest(head,head,2*rig.scale,scalevr::PhysicalReason::Player);
        physical[count++]=scalevr::sweptInterest(head,ahead,2*rig.scale,scalevr::PhysicalReason::Motion);
        if(arenaMode&&arena.active()){
            const auto walker=arena.walker();
            physical[count++]=scalevr::sweptInterest(walker,walker,8.,scalevr::PhysicalReason::Actor);
        }
        if(landingDemand)physical[count++]=scalevr::sweptInterest(*landingDemand,*landingDemand,2.,scalevr::PhysicalReason::Landing);
        physicalResidency.update(std::span<const scalevr::PhysicalInterest>(physical).first(count),dt);
        streamCenter=head;
        stream.radius=scalevr::streamRadius(rig.scale,arenaMode);
        visibilityCache.refresh(world);
        std::array<scalevr::EyeInterest,2> viewInterest{};
        for(size_t i=0;i<2;++i){const auto& f=views[i].fov;
            viewInterest[i]={rig.toWorld(pose(views[i].pose)),{f.angleLeft,f.angleRight,f.angleDown,f.angleUp}};
        }
        const std::array<scalevr::EntityInterest,1> actors{{{arena.walker(),8.}}};
        const auto interests=arenaMode&&arena.active()?std::span<const scalevr::EntityInterest>(actors):std::span<const scalevr::EntityInterest>{};
        visibility.classify(visibilityCache,world,stream,head,viewInterest,interests,landingDemand,dt);
        stream.observeDemand(visibility.wanted);
        for(int id=0;id<scalevr::ChunkCount;++id)
            if(stream.resident[id]&&visibility.evict(id,stream,head)){
                evictChunk(id);stream.resident[id]=false;stream.invalidateRender(id);
            }
        uploadChanges();
        // Emergency near-field only (startup or unexpected physical movement).
        // Normally the preloaded landing gate and warm ring avoid this path.
        for(int id=0;id<scalevr::ChunkCount;++id)
            if(!stream.resident[id]&&scalevr::chunkDistance(id,head)<=2.0){
                loadChunk(id);stream.resident[id]=true;++streamUrgent;
            }
        // At most one background result upload per rendered stereo frame.
        if(auto result=chunkWorker.poll()){
            if(result->currentDemand(world,stream)){
                uploadMesh(chunks[result->id].terrain,result->terrain);
                uploadMesh(chunks[result->id].blocks,result->blocks);
                stream.resident[result->id]=true;++streamLoads;++streamAsync;
            }else ++streamStale;
        }
        int next=visibility.next(stream,head);
        if(next>=0)chunkWorker.request(next,world,stream.requestEpoch[next]);
        visibleRadius=visibility.radius(stream,head);
    }
    void drawWorld(){
        glUniform1i(realismMaterial,arenaMode?0:1);
        glUniform2f(fogCenter,float(streamCenter.x),float(streamCenter.z));
        glUniform1f(fogRadius,float(visibleRadius));
        glUniform3f(fogTint,arenaMode?.085f:swim.wet?.025f:.48f,arenaMode?.040f:swim.wet?.14f:.60f,arenaMode?.12f:swim.wet?.22f:.65f);
        for(int id=0;id<scalevr::ChunkCount;++id)if(stream.resident[id]&&(visibility.visible[id]||scalevr::chunkDistance(id,streamCenter)<=2.)&&scalevr::chunkDistance(id,streamCenter)<=visibleRadius){
            for(const auto* mesh:{&chunks[id].terrain,&chunks[id].blocks})if(mesh->count){
                glBindVertexArray(mesh->vao);glDrawArrays(GL_TRIANGLES,0,mesh->count);
            }
        }
        glUniform1f(fogRadius,0);glUniform1i(realismMaterial,0);
    }
    bool arenaMode=true;
    scalevr::Arena arena;
    GLuint horizonVao{},horizonVbo{},arenaVao{},arenaVbo{};
    GLsizei horizonCount{},arenaCount{};
    std::vector<scalevr::TerrainVertex> arenaMesh;
    std::array<scalevr::SelectionTrigger,9> buttons{};
    Vec walkerBase()const{
        Vec p=arena.walker();
        p.y=world.height(p).value_or(-1.65);
        return p;
    }
    void uploadArena(const std::optional<scalevr::Pose>& hand){
        if(!arenaMode)return;
        scalevr::arenaLive(arenaMesh,arena,walkerBase(),rig.scale,hand,world);
        arenaCount=GLsizei(arenaMesh.size());
        glBindBuffer(GL_ARRAY_BUFFER,arenaVbo);
        glBufferData(GL_ARRAY_BUFFER,arenaMesh.size()*sizeof(scalevr::TerrainVertex),arenaMesh.data(),GL_STREAM_DRAW);
    }
    void vibrate(float strength){
        XrHapticActionInfo hi=xrStruct<XrHapticActionInfo>(XR_TYPE_HAPTIC_ACTION_INFO);hi.action=haptic;hi.subactionPath=hands[1];
        XrHapticVibration pulse=xrStruct<XrHapticVibration>(XR_TYPE_HAPTIC_VIBRATION);pulse.duration=35000000;
        pulse.frequency=XR_FREQUENCY_UNSPECIFIED;pulse.amplitude=strength;
        xrApplyHapticFeedback(session,&hi,reinterpret_cast<XrHapticBaseHeader*>(&pulse));
    }
    std::optional<scalevr::SurfaceHit> selected,landingPreview;
    std::unique_ptr<scalevr::SaveWorker<scalevr::LabWorld::SaveSnapshot>> saveWriter;
    scalevr::SaveSchedule saveSchedule;
    void disarm(){if(coopRequested)coopSuspend();witnessDread=0.;mining.cancel();miningDrawStage=-1;miningCracks.count=0;comfortScale.clear();scaleGesture.clear();wristGauge.count=0;swim.suspend();landingDemand.reset();landingPreview.reset();rig.turnInput.clear();for(auto& button:buttons)button.press(0,false);}
    void persist(scalevr::SaveSchedule::Time now=scalevr::SaveSchedule::Clock::now()){
        if(!saveWriter||!world.saveDirty)return;
        if(saveWriter->savedGeneration()==world.saveGeneration){
            world.saveDirty=false;saveSchedule.clear();return;
        }
        saveWriter->submit(world.saveGeneration,world.snapshot());
        saveSchedule.attempted(now);
    }
    void periodicSave(){
        if(!saveWriter||!world.saveDirty)return;
        const auto now=scalevr::SaveSchedule::Clock::now();
        if(saveSchedule.due(now))persist(now);
    }
    unsigned terrainDirtyEntries=0,terrainUploadCalls=0;
    void uploadChanges(){
        std::array<bool,scalevr::ChunkCount> dirty{},blocksDirty{};
        terrainDirtyEntries+=static_cast<unsigned>(world.dirtyCells.size());
        for(int id:world.dirtyCells)if(id>=0&&id<scalevr::GridSide*scalevr::GridSide)
            dirty[scalevr::chunkForCell(id)]=true;
        for(int id:world.dirtyBlocks)if(id>=0&&id<scalevr::GridSide*scalevr::GridSide)
            blocksDirty[scalevr::chunkForCell(id)]=true;
        for(int id=0;id<scalevr::ChunkCount;++id)if(stream.resident[id]){
            if(dirty[id]){uploadMesh(chunks[id].terrain,scalevr::chunkTerrain(world,id));++terrainUploadCalls;}
            if(blocksDirty[id])uploadMesh(chunks[id].blocks,scalevr::chunkStructures(world,id));
        }
        world.dirtyCells.clear();world.dirtyBlocks.clear();world.structuresDirty=false;
    }
    scalevr::QuestGpuTimer gpuTimer;
    scalevr::FrameTiming frameTiming;
    void reportTiming(){
        using T=scalevr::TimingSamples;
        const T& cpu=frameTiming.submitWall;
        const T& gpu=frameTiming.stereoGpu;
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest",
            "VR_TIMING frames=%u submitted=%u runtime_skip=%u invalid_views=%u image_wait=%u "
            "submit_wall_mean_ms=%.2f submit_wall_peak_ms=%.2f submit_over_budget=%u target_120hz_misses=%u "
            "predicted_period_ms=%.2f gpu_timer=%s gpu_samples=%u stereo_gpu_mean_ms=%.2f stereo_gpu_peak_ms=%.2f "
            "terrain_dirty_entries=%u terrain_uploads=%u",
            frameTiming.frames,cpu.count,frameTiming.runtimeSkips,frameTiming.invalidViews,
            frameTiming.imageWaits,cpu.meanMs(),cpu.peakMs,frameTiming.submitOverBudget,frameTiming.target120Misses,
            double(frameTiming.lastPeriodNs)/1e6,gpuTimer.supported()?"available":"unavailable",
            gpu.count,gpu.meanMs(),gpu.peakMs,terrainDirtyEntries,terrainUploadCalls);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_STREAM resident=%u total=%d loads=%u evictions=%u radius=%.1f visible=%.1f async=%u stale=%u urgent=%u",
            stream.count(),scalevr::ChunkCount,streamLoads,streamEvictions,stream.radius,visibleRadius,streamAsync,streamStale,streamUrgent);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_RESIDENCY persistent=%u collision=%u render=%u physical_interest=%u",
            physicalResidency.persistentCount(),physicalResidency.collisionCount(),stream.count(),physicalResidency.requestCount());
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_VISIBILITY occluded=%u offscreen=%u entity_pinned=%u",
            visibility.hiddenCount,visibility.offscreenCount,visibility.entityCount);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM wet=%d ticks=%u dropped=%u speed=%.3f immersion=%.3f contacts=%u",
            int(swim.wet),swim.ticks,swim.dropped,length(swim.swimmer.rigid.body.velocity),swim.wetFraction,swim.contacts);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM canonical_terrain_ticks=%u domain_advance_ms=%.3f",swim.terrainTicks,swim.sharedDomainMilliseconds);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM face_support rejects=%u missing_com=%u first=(%.3f,%.3f,%.3f)",swim.sharedSupportRejects,swim.sharedSupportMissingCenters,swim.sharedSupportFirstUnsupported.x,swim.sharedSupportFirstUnsupported.y,swim.sharedSupportFirstUnsupported.z);
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM palm_wet admitted=%u geometry_blocked=%u dry=%u stencil_rejected=%u stale_mask=%u invalid=%u",swim.sharedPalmAdmitted,swim.sharedPalmGeometryBlocked,swim.sharedPalmNoImmersion,swim.sharedPalmStencilRejects,swim.sharedPalmGeometryChanged,swim.sharedPalmInvalidRejects);
        const auto& maskCache=swim.sharedDomain.cacheCounters();
        __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_SWIM mask_cache hits=%llu rebuilds=%llu rejects=%llu watched_pages=%zu",static_cast<unsigned long long>(maskCache.hits),static_cast<unsigned long long>(maskCache.rebuilds),static_cast<unsigned long long>(maskCache.rejections),swim.sharedDomain.watchedPageCount());
        if(swim.autonomyEnabled&&swim.autonomousAnimal)
            __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_AUTONOMY ticks=%u rejected=%u deferred=%u mode=%d x=%.3f y=%.3f z=%.3f motor_J=%.6f thrust_J=%.6f refund_J=%.6f route_q=%u route_cells=%u",
                swim.autonomyTicks,swim.autonomyRejected,swim.autonomyDeferredTurns,
                int(swim.autonomyMemory.mode),swim.autonomousAnimal->center().x,
                swim.autonomousAnimal->center().y,swim.autonomousAnimal->center().z,
                swim.autonomyMotorWork,swim.autonomyThrustWork,swim.autonomyRefundedWork,
                swim.autonomyRouteQueries,swim.autonomyRouteCells);
        streamLoads=streamEvictions=streamAsync=streamStale=streamUrgent=0;
        terrainDirtyEntries=terrainUploadCalls=0;
        frameTiming={};
    }
    static scalevr::Pose pose(XrPosef p){
        return {{p.position.x,p.position.y,p.position.z},{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w}};
    }
    ~Lab(){
        coopAudio.close();coop.close();
        persist();
        if(context!=EGL_NO_CONTEXT&&eglGetCurrentContext()==context){
            // The runtime owns the color images. Finish outstanding GLES
            // work before destroying their swapchains, never in the frame loop.
            glFinish();
            gpuTimer.release();
            for(auto& e:eyes){glDeleteFramebuffers(1,&e.fbo);glDeleteRenderbuffers(1,&e.depth);}
            glDeleteBuffers(1,&arenaVbo);glDeleteVertexArrays(1,&arenaVao);
            glDeleteBuffers(1,&horizonVbo);glDeleteVertexArrays(1,&horizonVao);
            freeMesh(coopTerrain);freeMesh(coopDevices);freeMesh(coopTorchMesh);freeMesh(coopScoutMesh);freeMesh(coopChestMesh);freeMesh(coopWitnessMesh);freeMesh(coopNorthMesh);freeMesh(coopStatusMesh);
            for(auto& mesh:coopAvatarMesh){freeMesh(mesh);}
            for(auto& mesh:coopRadioMesh){freeMesh(mesh);}
            freeMesh(waterMesh);freeMesh(miningCracks);freeMesh(witnessBody);freeMesh(witnessMantle);freeMesh(witnessHead);
            for(auto& eye:witnessEyes)freeMesh(eye);
            for(auto* cache:{&faunaMeshes,&faunaShadowMeshes}){for(auto& species:*cache)for(auto& mesh:species)freeMesh(mesh);}
            freeMesh(miniatureMesh);freeMesh(wristGauge);glDeleteProgram(comfortProgram);glDeleteProgram(skyProgram);for(auto& marker:miniatureMarkers)freeMesh(marker);for(auto& part:johnParts)freeMesh(part);for(auto& part:reefFishParts)freeMesh(part);
            for(auto& chunk:chunks){freeMesh(chunk.terrain);freeMesh(chunk.blocks);}
            glDeleteBuffers(1,&selectionVbo);glDeleteVertexArrays(1,&selectionVao);
            glDeleteBuffers(1,&handVbo);glDeleteVertexArrays(1,&handVao);
            glDeleteBuffers(1,&vbo);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);
        }
        pinchReader.release();
        for(auto& e:eyes)if(e.swap!=XR_NULL_HANDLE)xrDestroySwapchain(e.swap);
        for(auto hand:handSpaces)if(hand!=XR_NULL_HANDLE)xrDestroySpace(hand);
        if(space!=XR_NULL_HANDLE)xrDestroySpace(space);
        if(session!=XR_NULL_HANDLE)xrDestroySession(session);
        if(controls!=XR_NULL_HANDLE)xrDestroyActionSet(controls);
        if(instance!=XR_NULL_HANDLE)xrDestroyInstance(instance);
        if(display!=EGL_NO_DISPLAY){eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
            if(surface!=EGL_NO_SURFACE)eglDestroySurface(display,surface);
            if(context!=EGL_NO_CONTEXT)eglDestroyContext(display,context);eglTerminate(display);}
    }
    GLuint shader(GLenum kind,const char* source){
        GLuint s=glCreateShader(kind);glShaderSource(s,1,&source,nullptr);glCompileShader(s);
        GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
        if(!ok){char message[512]{};glGetShaderInfoLog(s,sizeof(message),nullptr,message);glDeleteShader(s);throw std::runtime_error(message);}
        return s;
    }
    void initGraphics(){
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);require(display!=EGL_NO_DISPLAY&&eglInitialize(display,nullptr,nullptr),"EGL initialize");
        require(eglBindAPI(EGL_OPENGL_ES_API),"EGL API");
        EGLint attr[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,
          EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
        EGLint count=0;require(eglChooseConfig(display,attr,&config,1,&count)&&count==1,"EGL config");
        EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};context=eglCreateContext(display,config,EGL_NO_CONTEXT,ca);
        EGLint pa[]={EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE};surface=eglCreatePbufferSurface(display,config,pa);
        require(context!=EGL_NO_CONTEXT&&surface!=EGL_NO_SURFACE&&eglMakeCurrent(display,surface,surface,context),"EGL context");
        GLuint vs=shader(GL_VERTEX_SHADER,scalevr::realism::Vertex);
        GLuint fs=shader(GL_FRAGMENT_SHADER,scalevr::realism::Fragment);
        program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);
        glDeleteShader(vs);glDeleteShader(fs);GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);require(ok,"shader link");matrix=glGetUniformLocation(program,"m");
        fogCenter=glGetUniformLocation(program,"fogCenter");fogRadius=glGetUniformLocation(program,"fogRadius");fogTint=glGetUniformLocation(program,"fogTint");
        realismEye=glGetUniformLocation(program,"eye");realismClock=glGetUniformLocation(program,"clockSeconds");
        realismWet=glGetUniformLocation(program,"wet");realismMaterial=glGetUniformLocation(program,"materialMode");realismDread=glGetUniformLocation(program,"dread");realismWitnessInvScale=glGetUniformLocation(program,"witnessInvScale");realismFaunaShadowOpacity=glGetUniformLocation(program,"faunaShadowOpacity");
        const GLuint cvs=shader(GL_VERTEX_SHADER,"#version 300 es\nout vec2 uv; void main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));uv=p*2.0-1.0;gl_Position=vec4(uv,0,1);}");
        const GLuint cfs=shader(GL_FRAGMENT_SHADER,"#version 300 es\nprecision mediump float; in vec2 uv; uniform float strength; out vec4 c; void main(){c=vec4(0,0,0,smoothstep(.36,1.0,length(uv))*strength);}");
        comfortProgram=glCreateProgram();glAttachShader(comfortProgram,cvs);glAttachShader(comfortProgram,cfs);glLinkProgram(comfortProgram);
        glDeleteShader(cvs);glDeleteShader(cfs);glGetProgramiv(comfortProgram,GL_LINK_STATUS,&ok);require(ok,"comfort vignette link");
        comfortStrength=glGetUniformLocation(comfortProgram,"strength");
        vs=shader(GL_VERTEX_SHADER,scalevr::realism::SkyVertex);
        fs=shader(GL_FRAGMENT_SHADER,scalevr::realism::SkyFragment);
        skyProgram=glCreateProgram();glAttachShader(skyProgram,vs);glAttachShader(skyProgram,fs);glLinkProgram(skyProgram);
        glDeleteShader(vs);glDeleteShader(fs);glGetProgramiv(skyProgram,GL_LINK_STATUS,&ok);require(ok,"world sky link");
        skyTangents=glGetUniformLocation(skyProgram,"tangents");skyForward=glGetUniformLocation(skyProgram,"forwardRay");
        skyRight=glGetUniformLocation(skyProgram,"rightRay");skyUp=glGetUniformLocation(skyProgram,"upRay");
        skyClock=glGetUniformLocation(skyProgram,"clockSeconds");skyWet=glGetUniformLocation(skyProgram,"wet");skyDread=glGetUniformLocation(skyProgram,"dread");
        for(unsigned kind=0;kind<faunaMeshes.size();++kind)
            for(unsigned frame=0;frame<faunaMeshes[kind].size();++frame){
                const auto species=static_cast<fractal_fauna::Species>(kind);
                uploadMesh(faunaMeshes[kind][frame],scalevr::questFaunaMesh(species,frame));
                uploadMesh(faunaShadowMeshes[kind][frame],scalevr::questFaunaShadow(species,frame));
            }

        // No full-world mesh: allocate resident chunks on the first valid stereo frame.
        world.dirtyCells.clear();world.dirtyBlocks.clear();world.structuresDirty=false;
        auto meshBuffer=[](GLuint& vao,GLuint& vbo){
            glGenVertexArrays(1,&vao);glBindVertexArray(vao);
            glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
            glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(scalevr::TerrainVertex),nullptr);
            glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(scalevr::TerrainVertex),reinterpret_cast<void*>(3*sizeof(float)));
        };
        meshBuffer(horizonVao,horizonVbo);
        std::vector<scalevr::TerrainVertex> horizon;
        scalevr::arenaScenery(horizon);horizonCount=GLsizei(horizon.size());
        glBufferData(GL_ARRAY_BUFFER,horizon.size()*sizeof(scalevr::TerrainVertex),horizon.data(),GL_STATIC_DRAW);
        meshBuffer(arenaVao,arenaVbo);arenaMesh.reserve(2048);
        initWater();updateMiniatureMarkers();
        // Stationary landmark, not a head-locked reticle or artificial motion.
        std::vector<float> vertices;
        auto point=[&](float x,float y,float z){vertices.insert(vertices.end(),{x,y,z});};
        // A single metre-wide landmark two metres forward.
        point(-.5f,0,-2);point(.5f,0,-2);point(.5f,0,-2);point(.5f,1,-2);
        point(.5f,1,-2);point(-.5f,1,-2);point(-.5f,1,-2);point(-.5f,0,-2);
        vertexCount=GLsizei(vertices.size()/3);
        glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(float),vertices.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
        // Small tracked aim marker and forward line; no synthetic hand pose.
        const float marker[]={-.035f,0,0,.035f,0,0,0,-.035f,0,0,.035f,0,0,0,0,0,0,-.35f};
        glGenVertexArrays(1,&handVao);glBindVertexArray(handVao);glGenBuffers(1,&handVbo);
        glBindBuffer(GL_ARRAY_BUFFER,handVbo);glBufferData(GL_ARRAY_BUFFER,sizeof(marker),marker,GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
        // World-space selection ring; allocate once, no per-eye uploads.
        std::array<float,16*3> ring{};
        for(int i=0;i<16;++i){double a=i*2*Pi/16;ring[i*3]=float(.12*std::cos(a));ring[i*3+2]=float(.12*std::sin(a));}
        glGenVertexArrays(1,&selectionVao);glBindVertexArray(selectionVao);glGenBuffers(1,&selectionVbo);
        glBindBuffer(GL_ARRAY_BUFFER,selectionVbo);glBufferData(GL_ARRAY_BUFFER,sizeof(ring),ring.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
    }
    GLsizei vertexCount{};
    XrPath path(const char* name){XrPath p;XR(xrStringToPath(instance,name,&p));return p;}
    void initControls(){
        hands={path("/user/hand/left"),path("/user/hand/right")};
        XrActionSetCreateInfo set=xrStruct<XrActionSetCreateInfo>(XR_TYPE_ACTION_SET_CREATE_INFO);
        std::strcpy(set.actionSetName,"gameplay");std::strcpy(set.localizedActionSetName,"Gameplay");
        XR(xrCreateActionSet(instance,&set,&controls));
        XrActionCreateInfo ac=xrStruct<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);
        ac.actionType=XR_ACTION_TYPE_POSE_INPUT;ac.countSubactionPaths=2;ac.subactionPaths=hands.data();
        std::strcpy(ac.actionName,"hand_aim");std::strcpy(ac.localizedActionName,"Controller aim");
        XR(xrCreateAction(controls,&ac,&aim));
        ac=xrStruct<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);ac.actionType=XR_ACTION_TYPE_VECTOR2F_INPUT;
        ac.countSubactionPaths=1;ac.subactionPaths=&hands[1];
        std::strcpy(ac.actionName,"snap_turn");std::strcpy(ac.localizedActionName,"Snap turn");
        XR(xrCreateAction(controls,&ac,&turn));
        ac=xrStruct<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);ac.actionType=XR_ACTION_TYPE_FLOAT_INPUT;
        ac.countSubactionPaths=1;ac.subactionPaths=&hands[1];
        std::strcpy(ac.actionName,"terrain_select");std::strcpy(ac.localizedActionName,"Select terrain");
        XR(xrCreateAction(controls,&ac,&select));
        auto action=[&](XrAction& a,XrActionType type,const char* name,const char* label,size_t hand){
            XrActionCreateInfo info=xrStruct<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);info.actionType=type;info.countSubactionPaths=1;info.subactionPaths=&hands[hand];
            std::strcpy(info.actionName,name);std::strcpy(info.localizedActionName,label);XR(xrCreateAction(controls,&info,&a));
        };
        action(walk,XR_ACTION_TYPE_VECTOR2F_INPUT,"walk","Smooth locomotion",0);
        action(comfortAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"comfort_turn","Toggle snap or smooth turn",0);
        action(teleportAction,XR_ACTION_TYPE_FLOAT_INPUT,"teleport","Teleport",0);
        action(fillAction,XR_ACTION_TYPE_FLOAT_INPUT,"fill","Fill terrain",1);
        action(shrinkAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"shrink","Shrink",1);
        action(growAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"grow","Grow",1);
        action(buildAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"build","Place block",0);
        action(removeAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"remove","Remove block",0);
        action(haptic,XR_ACTION_TYPE_VIBRATION_OUTPUT,"feedback","Feedback",1);
        action(modeAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"arena_toggle","Switch arena or sandbox",0);
        std::array<XrActionSuggestedBinding,14> bindings{{
            {aim,path("/user/hand/left/input/aim/pose")},
            {aim,path("/user/hand/right/input/aim/pose")},
            {turn,path("/user/hand/right/input/thumbstick")},
            {walk,path("/user/hand/left/input/thumbstick")},
            {comfortAction,path("/user/hand/left/input/thumbstick/click")},
            {select,path("/user/hand/right/input/trigger/value")},
            {teleportAction,path("/user/hand/left/input/trigger/value")},
            {fillAction,path("/user/hand/right/input/squeeze/value")},
            {shrinkAction,path("/user/hand/right/input/a/click")},
            {growAction,path("/user/hand/right/input/b/click")},
            {buildAction,path("/user/hand/left/input/x/click")},
            {removeAction,path("/user/hand/left/input/y/click")},
            {modeAction,path("/user/hand/left/input/thumbstick/click")},
            {haptic,path("/user/hand/right/output/haptic")}}};
        XrInteractionProfileSuggestedBinding profile=xrStruct<XrInteractionProfileSuggestedBinding>(XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING);
        profile.interactionProfile=path("/interaction_profiles/oculus/touch_controller");
        profile.countSuggestedBindings=uint32_t(bindings.size());profile.suggestedBindings=bindings.data();
        XR(xrSuggestInteractionProfileBindings(instance,&profile));
        for(size_t i=0;i<hands.size();++i){
            XrActionSpaceCreateInfo sc=xrStruct<XrActionSpaceCreateInfo>(XR_TYPE_ACTION_SPACE_CREATE_INFO);sc.action=aim;
            sc.subactionPath=hands[i];sc.poseInActionSpace.orientation.w=1;
            XR(xrCreateActionSpace(session,&sc,&handSpaces[i]));
        }
        XrSessionActionSetsAttachInfo attach=xrStruct<XrSessionActionSetsAttachInfo>(XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO);
        attach.countActionSets=1;attach.actionSets=&controls;XR(xrAttachSessionActionSets(session,&attach));
    }
    void updateMiniatureMarkers(){
        for(unsigned i=0;i<miniatureLocations.size();++i){
            const auto p=miniatureLocations[i];std::vector<scalevr::TerrainVertex> v;
            const auto y=world.height(p);
            if(y&&world.landing({p.x,*y,p.z})){
                const auto base=Vec{p.x,*y+.035,p.z};
                const Vec tint=i==0?Vec{.36,.44,.49}:i==1?Vec{.44,.28,.13}:Vec{.48,.50,.51};
                scalevr::arenaBox(v,base,{.14,.07,.14},tint);
                scalevr::arenaBox(v,base+Vec{0,.037,0},{.08,.006,.045},i==1?Vec{.85,.49,.09}:Vec{.12,.68,.72});
            }
            uploadMesh(miniatureMarkers[i],v);
        }
    }
    void updateMiniature(Vec head,double terrain,double x,double y,bool tracked,double elapsed){
        Vec eye=rig.toWorld({head,{}}).position;
        Vec feet{eye.x,miniatureFloor.value_or(terrain),eye.z};
        if(!miniature.parentActive){
            const auto& locations=miniatureLocations;
            double best=fractal::LeaveRadius;int found=-1;
            for(unsigned i=0;i<locations.size();++i){
                const auto p=locations[i];const double d=std::hypot(p.x-feet.x,p.z-feet.z);
                if(d<best&&world.landing({p.x,terrain,p.z})){best=d;found=int(i);}
            }
            if(found>=0&&(!miniature.parent||miniature.parent->anchor.kind!=fractal::Kind(found))){
                auto site=fractal::conform({fractal::Kind(found),locations[unsigned(found)],unsigned(8265+found)},
                    [&](double px,double pz){return world.height({px,0,pz}).value_or(std::numeric_limits<double>::quiet_NaN());});
                if(site)miniature.admit(std::move(*site));
            }
        }
        miniature.refresh(feet,rig.scale);
        if(tracked){
            const auto d=scalevr::locomotion(x,y,rig.yaw,rig.scale,elapsed);
            for(int axis:{0,2})if(std::abs(d[axis])>1e-10){
                Vec candidate=feet;candidate[axis]+=d[axis];
                const auto base=world.height(candidate);
                if(!base||!world.landing(candidate)||*base>feet.y+.65*rig.scale)continue;
                const auto actual=scalevr::stepHorizontal(miniature,feet,rig.scale,axis,d[axis],*base);
                feet+=actual;rig.origin+=actual;
            }
        }
        if(rig.scale<=fractal::RevealSize){
            const auto base=world.height(feet).value_or(terrain);
            const auto dy=scalevr::settleFeet(miniature,feet,rig.scale,base,elapsed,miniatureFall);
            feet.y+=dy;rig.origin.y+=dy;miniatureFloor=feet.y;
        }else{
            const double ground=world.height(feet).value_or(terrain);
            rig.origin.y+=ground-feet.y;feet.y=ground;miniatureFloor.reset();miniatureFall=0;
        }
        miniature.refresh(feet,rig.scale);
    }
    std::array<std::optional<scalevr::Pose>,2> updateControls(XrTime time,Vec head,bool headTracked,double elapsed){
        std::array<std::optional<scalevr::Pose>,2> out{};
        if(!focused||!headTracked){disarm();if(coopRequested)coop.tick(coopNow(),false);return out;}
        XrActiveActionSet active{controls,XR_NULL_PATH};
        XrActionsSyncInfo sync=xrStruct<XrActionsSyncInfo>(XR_TYPE_ACTIONS_SYNC_INFO);sync.countActiveActionSets=1;sync.activeActionSets=&active;
        XrResult result=xrSyncActions(session,&sync);
        if(result==XR_SESSION_NOT_FOCUSED){disarm();return out;}check(result,"xrSyncActions");
        XrActionStateGetInfo get=xrStruct<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);get.action=turn;get.subactionPath=hands[1];
        XrActionStateVector2f stick=xrStruct<XrActionStateVector2f>(XR_TYPE_ACTION_STATE_VECTOR2F);XR(xrGetActionStateVector2f(session,&get,&stick));
        for(size_t i=0;i<hands.size();++i){
            get.action=aim;get.subactionPath=hands[i];XrActionStatePose state=xrStruct<XrActionStatePose>(XR_TYPE_ACTION_STATE_POSE);
            XR(xrGetActionStatePose(session,&get,&state));if(!state.isActive)continue;
            XrSpaceLocation location=xrStruct<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);XR(xrLocateSpace(handSpaces[i],space,time,&location));
            constexpr auto required=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|
                XR_SPACE_LOCATION_POSITION_TRACKED_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
            if((location.locationFlags&required)==required)out[i]=pose(location.pose);
        }
        const auto rawHands=out;
        const auto pinches=pinchReader.sample(space,time);
        const double oldYaw=rig.yaw;
        if(smoothTurning){
            rig.smoothTurn(stick.currentState.x,head,stick.isActive&&out[1].has_value(),elapsed);
            for(auto& hand:out)if(hand)hand=rig.toWorld(*hand);
        }else out=rig.turnAndLocateHands(stick.currentState.x,stick.currentState.y,head,stick.isActive,out,
            scalevr::SnapTurnInput::Clock::now());
        if(rig.yaw!=oldYaw)swim.suspend();
        auto press=[&](size_t idx,XrAction action,size_t hand,bool analog,bool tracked){
            get.action=action;get.subactionPath=hands[hand];
            if(analog){XrActionStateFloat s=xrStruct<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);XR(xrGetActionStateFloat(session,&get,&s));return buttons[idx].press(s.currentState,s.isActive&&tracked);}
            XrActionStateBoolean s=xrStruct<XrActionStateBoolean>(XR_TYPE_ACTION_STATE_BOOLEAN);XR(xrGetActionStateBoolean(session,&get,&s));return buttons[idx].press(s.currentState?1:0,s.isActive&&tracked);
        };
        const bool right=out[1].has_value(),left=out[0].has_value();
        if(press(8,comfortAction,0,false,left)){smoothTurning=!smoothTurning;rig.turnInput.clear();}
        get.action=walk;get.subactionPath=hands[0];
        XrActionStateVector2f walking=xrStruct<XrActionStateVector2f>(XR_TYPE_ACTION_STATE_VECTOR2F);XR(xrGetActionStateVector2f(session,&get,&walking));
        bool dig=press(0,select,1,true,right),fill=press(1,fillAction,1,true,right);
        get.action=select;get.subactionPath=hands[1];
        XrActionStateFloat digTrigger=xrStruct<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);
        XR(xrGetActionStateFloat(session,&get,&digTrigger));
        const bool digHeld=right&&digTrigger.isActive&&std::isfinite(digTrigger.currentState)&&digTrigger.currentState>=.75f;
        get.action=teleportAction;get.subactionPath=hands[0];
        XrActionStateFloat teleportTrigger=xrStruct<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);
        XR(xrGetActionStateFloat(session,&get,&teleportTrigger));
        const bool teleportActive=teleportTrigger.isActive&&left;
        const bool jump=buttons[2].press(teleportTrigger.currentState,teleportActive);
        const bool preview=teleportActive&&(jump||(buttons[2].armed&&teleportTrigger.currentState>=.20f));
        bool shrink=press(3,shrinkAction,1,false,right),grow=press(4,growAction,1,false,right);
        if(!arenaMode){
            const int handGesture=scaleGesture.hands(pinches);
            const int stickGesture=scaleGesture.thumbstick(stick.currentState.x,stick.currentState.y,stick.isActive&&right);
            const int direction=handGesture?handGesture:stickGesture;
            if(direction){shrink|=direction<0;grow|=direction>0;}
        }
        bool build=press(5,buildAction,0,false,left&&right),remove=press(6,removeAction,0,false,left&&right);
        if(coopRequested){
            const auto now=coopNow();coop.tick(now,true);
            if(!coop.ready()){coopAudio.close();coopLastHead.reset();return {};}
            if(!coopInitialPose){coopInitialPose=true;coopTargetHeight=coop.local().height;log("Co-op host world admitted and synchronized");}
            if(shrink)coopTargetHeight=std::max(scale::net::MinHeight,coopTargetHeight/4.);
            if(grow)coopTargetHeight=std::min(PlayerHeight,coopTargetHeight*4.);
            const auto direction=scalevr::rotate(scalevr::compose(rig.orientation(),coopHeadOrientation),{0,0,-1});
            const double heading=std::atan2(direction.x,-direction.z);
            const double pitch=std::asin(std::clamp(direction.y,-1.,1.));
            const double dt=std::clamp(elapsed,0.,.05),size=coop.local().height/PlayerHeight;
            Vec delta{};
            if(coopLastHead){delta=scalevr::rotate(rig.orientation(),head-*coopLastHead)*size;delta.y=0.;}
            coopLastHead=head;
            if(left&&walking.isActive){
                const double x=std::clamp(double(walking.currentState.x),-1.,1.),y=std::clamp(double(walking.currentState.y),-1.,1.);
                if(std::hypot(x,y)>.2)delta+=Vec{std::cos(heading)*x+std::sin(heading)*y,0,std::sin(heading)*x-std::cos(heading)*y}*(2.1*size*dt);
                if(coop.local().posture==scale::net::Posture::Swim)delta.y+=direction.y*y*size*dt;
            }
            const double step=std::exp(2.6*dt);
            const double next=std::clamp(coopTargetHeight,coop.local().height/step,coop.local().height*step);
            coop.move(delta,next,heading,pitch,coopTorch);
            if(fill){if(!coop.radioRoute()||!coop.interactRadio(now))coop.interact(now);}
            if(dig)coop.requestEdit(false,now);
            if(build)coop.requestEdit(true,now);
            if(remove){coop.toggleRoute();coopAudio.close();}
            if(press(7,modeAction,0,false,left)){
                const auto& u=coop.scene().radios.units[coop.local().slot];
                if(teleportActive&&teleportTrigger.currentState>=.75f){coop.toggleMute();coopAudio.close();log(coop.muted()?"Co-op voice muted":"Co-op voice unmuted");}
                else if(coop.radioRoute()&&u.tier)coop.radioAction(scale::radio::Action::Channel,uint8_t(1+u.channel%4),now);
                else coopTorch=!coopTorch;
            }
            if(coop.carried()||coop.downed())coopTargetHeight=coop.local().height;
            // Camera and both hands retain a common world-space host anchor.
            rig.scale=coop.local().height/PlayerHeight;
            const auto eye=scale::net::lifeEye(coop.local().feet,coop.local().height);
            rig.origin=eye-scalevr::rotate(rig.orientation(),head)*rig.scale;
            for(unsigned i=0;i<2;++i)out[i]=rawHands[i]?std::optional<scalevr::Pose>(rig.toWorld(*rawHands[i])):std::nullopt;
            const bool held=teleportActive&&teleportTrigger.currentState>=.75f;
            coopAudio.frame(coop,now,coopMicPermission&&coop.wantsCapture(held));
            updateCoopMesh(now);
            return out;
        }
        Vec worldHead=rig.toWorld({head,{}}).position;
        auto floor=world.height(worldHead);
        swim.syncRegion(pool,worldHead-Vec{0,leviathan::WaterArea::EyeOffset,0},rig.orientation(),!arenaMode&&rig.scale==1.,&world);
        if(press(7,modeAction,0,false,left)&&rig.scale>=.125){
            arenaMode=!arenaMode;arena=scalevr::Arena{};selected.reset();disarm();swim.leave();
            if(!arenaMode&&rig.scale>1.)rig.rescale(1.,head,floor.value_or(worldHead.y-1.65*rig.scale));
            return {};
        }
        if(arenaMode){
            Vec foot=worldHead;foot.y=floor.value_or(worldHead.y-1.65*rig.scale)+.12;
            arena.step(elapsed,foot);
        }
        landingPreview.reset();landingDemand.reset();
        if(floor&&preview){
            const auto& hand=*out[0];
            const auto dir=scalevr::rotate(hand.orientation,{0,0,-1});
            landingPreview=world.teleportTarget(hand.position,dir,arenaMode?std::max(4.,12*rig.scale):12*rig.scale);
            if(landingPreview&&std::hypot(landingPreview->point.x-worldHead.x,landingPreview->point.z-worldHead.z)<=stream.radius)landingDemand=landingPreview->point;
            if(landingPreview&&(!physicalResidency.collisionReady(landingPreview->point)||!stream.readyAround(landingPreview->point,2.0)||
                std::hypot(landingPreview->point.x-worldHead.x,landingPreview->point.z-worldHead.z)>visibleRadius*.9||
                (arenaMode&&!arena.room(landingPreview->point,rig.scale))))landingPreview.reset();
        }
        bool changed=false,moved=false;
        if((!floor||swim.wet||arenaMode)&&comfortScale.active)comfortScale.clear();
        if(floor&&!swim.wet&&!arenaMode){
            updateMiniature(head,*floor,walking.currentState.x,walking.currentState.y,walking.isActive&&left&&!comfortScale.active&&shrink==grow,elapsed);
            if(shrink!=grow||comfortScale.active){
                const auto stance=miniatureFloor.value_or(world.height(rig.toWorld({head,{}}).position).value_or(*floor));
                if(shrink!=grow)comfortScale.request(rig,miniature,head,stance,shrink?-1:1);
                moved=comfortScale.advance(rig,miniature,head,stance,elapsed,
                    headTracked&&(left||right||(pinches[0]&&pinches[1])));
                if(moved&&rig.scale<=fractal::RevealSize)miniatureFloor=stance;
            }
            if(fill&&right&&!moved&&miniature.parentActive){
                const auto hand=rig.toWorld(*rawHands[1]);
                if(miniature.interact(hand.position,scalevr::rotate(hand.orientation,{0,0,-1}),4.*rig.scale))vibrate(.25f);
            }
            if(miniature.revision!=miniatureDrawRevision){uploadMesh(miniatureMesh,miniature.mesh());miniatureDrawRevision=miniature.revision;}
        }
        if(floor&&!swim.wet&&arenaMode&&(shrink!=grow)){
            const double next=std::clamp(rig.scale*(shrink?.5:2.),.125,arenaMode?4.:1.);
            if(world.landing(worldHead)&&(!arenaMode||arena.room(worldHead,next)))moved=rig.rescale(next,head,*floor);
        }else if(floor&&jump&&rig.scale>=.125&&!moved){
            if(landingPreview)moved=rig.teleport(landingPreview->point,head,swim.wet?worldHead.y-1.65:*floor);
        }else if(arenaMode){
            if(dig&&right){
                if(!arena.integrity){arena=scalevr::Arena{};}
                else{
                    const auto& hand=*out[1];const auto dir=scalevr::rotate(hand.orientation,{0,0,-1});
                    double cover=35.;
                    if(auto hit=world.terrainRay(hand.position,dir,cover))cover=hit->distance;
                    if(auto hit=world.hitBlock(hand.position,dir,cover))cover=hit->second;
                    auto shot=arena.shoot(hand.position,dir,rig.scale,walkerBase(),cover);
                    vibrate(shot==scalevr::Arena::Shot::hit||shot==scalevr::Arena::Shot::cleared?.32f:.12f);
                    __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","VR_ARENA wave=%u seals=%d integrity=%d shot=%d",
                        arena.wave,arena.seals,arena.integrity,int(shot));
                }
            }
        }else if(!swim.wet&&!moved&&!comfortScale.active&&!preview&&rig.scale>=.125&&right&&(dig||fill||build||remove||mining.vertex)){
            const auto& hand=*out[1];auto dir=scalevr::rotate(hand.orientation,{0,0,-1});
            selected=world.terrainRay(hand.position,dir,8*rig.scale);
            auto block=world.hitBlock(hand.position,dir,8*rig.scale);
            bool blockFirst=block&&(!selected||block->second<selected->distance);
            if(blockFirst){
                mining.cancel();selected.reset();
                if(remove&&!build&&!dig&&!fill)changed=world.build(block->first,-1,worldHead);
                else if(build&&!remove&&!dig&&!fill)changed=world.build(block->first,1,worldHead);
            }else if(selected){
                auto p=selected->point;
                if(fill||build||remove)mining.cancel();
                if(dig&&!fill&&!build&&!remove){
                    mining.begin(world,selected);miningDrawStage=-1;
                }else if(fill&&!dig&&!build&&!remove)changed=world.edit(p,1,worldHead);
                else if(!dig&&!fill&&!build&&!remove&&mining.vertex)
                    changed=mining.advance(world,selected,worldHead,elapsed,digHeld);
                else if(build&&!remove&&!dig&&!fill&&scalevr::LabWorld::interior(p)){
                    int x=int(std::floor(p.x))+scalevr::TerrainRadius,z=int(std::floor(p.z))+scalevr::TerrainRadius;
                    changed=world.build(z*scalevr::GridSide+x,1,worldHead);
                }
                if(changed)selected.reset();
            }else mining.cancel();
        }
        if(moved||arenaMode||swim.wet||!right||!digHeld||comfortScale.active||preview)mining.cancel();
        const int crackStage=mining.stage();
        if(crackStage!=miningDrawStage){
            if(crackStage<0)miningCracks.count=0;
            else uploadMesh(miningCracks,mining.cracks(world));
            miningDrawStage=crackStage;
        }
        if(!moved){out=rawHands;for(auto& hand:out)if(hand)hand=rig.toWorld(*hand);}
        if(moved){swim.suspend();out={};selected.reset();landingPreview.reset();if(!comfortScale.active)__android_log_print(ANDROID_LOG_INFO,"ScaleQuest","Rig scale=%.3f",rig.scale);}
        if(changed){
            if(!miniature.parentActive)miniature.clear();
            updateMiniatureMarkers();landingPreview.reset();
            saveSchedule.edited(scalevr::SaveSchedule::Clock::now());
            __android_log_print(ANDROID_LOG_INFO,"ScaleQuest","World edit resources=%d",world.resources);
            vibrate(.25f);
        }
        updateSwimming(time,head,rawHands,out);
        const auto wrist=pinches[0]?std::optional<scalevr::Pose>(pinches[0]->wrist):rawHands[0];
        if(wrist)uploadMesh(wristGauge,scalevr::wristScaleGauge(rig.toWorld(*wrist),rig.scale,rig.yaw));
        else wristGauge.count=0;

        return out;
    }
    void init(android_app* app){
        PFN_xrInitializeLoaderKHR loader{};
        XR(xrGetInstanceProcAddr(XR_NULL_HANDLE,"xrInitializeLoaderKHR",reinterpret_cast<PFN_xrVoidFunction*>(&loader)));
        XrLoaderInitInfoAndroidKHR li=xrStruct<XrLoaderInitInfoAndroidKHR>(XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR);li.applicationVM=app->activity->vm;li.applicationContext=app->activity->clazz;
        require(loader!=nullptr,"Android OpenXR loader unavailable");XR(loader(reinterpret_cast<XrLoaderInitInfoBaseHeaderKHR*>(&li)));
        const char* extensions[]={XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME};
        XrInstanceCreateInfoAndroidKHR ai=xrStruct<XrInstanceCreateInfoAndroidKHR>(XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR);ai.applicationVM=app->activity->vm;ai.applicationActivity=app->activity->clazz;
        XrInstanceCreateInfo ci=xrStruct<XrInstanceCreateInfo>(XR_TYPE_INSTANCE_CREATE_INFO);ci.next=&ai;
        std::strncpy(ci.applicationInfo.applicationName,"!Scale Quest Lab",XR_MAX_APPLICATION_NAME_SIZE-1);
        ci.applicationInfo.applicationVersion=10;ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
        uint32_t extCount{};XR(xrEnumerateInstanceExtensionProperties(nullptr,0,&extCount,nullptr));
        require(extCount<=1024,"OpenXR extension count out of range");
        std::vector<XrExtensionProperties> available(extCount,xrStruct<XrExtensionProperties>(XR_TYPE_EXTENSION_PROPERTIES));
        if(extCount)XR(xrEnumerateInstanceExtensionProperties(nullptr,extCount,&extCount,available.data()));
        const bool handsAvailable=std::any_of(available.begin(),available.end(),[](const auto& e){
            return std::string_view(e.extensionName)==XR_EXT_HAND_TRACKING_EXTENSION_NAME;});
        std::vector<const char*> chosen{extensions[0],extensions[1]};
        if(handsAvailable)chosen.push_back(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
        ci.enabledExtensionCount=uint32_t(chosen.size());ci.enabledExtensionNames=chosen.data();XR(xrCreateInstance(&ci,&instance));
        XrSystemGetInfo si=xrStruct<XrSystemGetInfo>(XR_TYPE_SYSTEM_GET_INFO);si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;XR(xrGetSystem(instance,&si,&system));
        PFN_xrGetOpenGLESGraphicsRequirementsKHR requirements{};
        XR(xrGetInstanceProcAddr(instance,"xrGetOpenGLESGraphicsRequirementsKHR",reinterpret_cast<PFN_xrVoidFunction*>(&requirements)));
        require(requirements!=nullptr,"GLES requirements unavailable");
        XrGraphicsRequirementsOpenGLESKHR req=xrStruct<XrGraphicsRequirementsOpenGLESKHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR);XR(requirements(instance,system,&req));
        loadCoop(app);
        if(!coopRequested&&app->activity->internalDataPath){
            const auto savePath=std::filesystem::path(app->activity->internalDataPath)/"quest-world-v1.txt";
            std::error_code ec;
            bool exists=std::filesystem::exists(savePath,ec);
            if(ec||(exists&&!world.load(savePath)))log("Existing Quest save unreadable; leaving it untouched");
            else saveWriter=std::make_unique<scalevr::SaveWorker<scalevr::LabWorld::SaveSnapshot>>(
                [savePath](const auto& snapshot){
                    bool ok=false;
                    try{ok=snapshot.save(savePath);}catch(const std::exception&){}
                    log(ok?"VR_SAVE background commit":"VR_SAVE write failed; previous file retained");
                    return ok;
                });
        }
        initGraphics();
        if(coopRequested)initCoopMeshes();
        (void)gpuTimer.init();
        GLint major=0,minor=0;glGetIntegerv(GL_MAJOR_VERSION,&major);glGetIntegerv(GL_MINOR_VERSION,&minor);
        auto version=XR_MAKE_VERSION(major,minor,0);require(version>=req.minApiVersionSupported&&version<=req.maxApiVersionSupported,"Unsupported GLES version");
        XrGraphicsBindingOpenGLESAndroidKHR binding=xrStruct<XrGraphicsBindingOpenGLESAndroidKHR>(XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR);binding.display=display;binding.config=config;binding.context=context;
        XrSessionCreateInfo sc=xrStruct<XrSessionCreateInfo>(XR_TYPE_SESSION_CREATE_INFO);sc.next=&binding;sc.systemId=system;XR(xrCreateSession(instance,&sc,&session));
        if(pinchReader.open(handsAvailable,instance,system,session,xrGetInstanceProcAddr))log("OpenXR hand tracking ready for release/reacquire scale pinch.");

        XrReferenceSpaceCreateInfo rs=xrStruct<XrReferenceSpaceCreateInfo>(XR_TYPE_REFERENCE_SPACE_CREATE_INFO);rs.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;rs.poseInReferenceSpace.orientation.w=1;
        XR(xrCreateReferenceSpace(session,&rs,&space));
        initControls();
        uint32_t count=0;XR(xrEnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,0,&count,nullptr));require(count==2,"Expected stereo views");
        std::array<XrViewConfigurationView,2> views{xrStruct<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW),xrStruct<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW)};
        XR(xrEnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,&count,views.data()));
        XR(xrEnumerateSwapchainFormats(session,0,&count,nullptr));std::vector<int64_t> formats(count);XR(xrEnumerateSwapchainFormats(session,count,&count,formats.data()));
        int64_t format=GL_RGBA8;if(std::find(formats.begin(),formats.end(),format)==formats.end())format=GL_SRGB8_ALPHA8;
        require(std::find(formats.begin(),formats.end(),format)!=formats.end(),"No supported color format");
        for(size_t i=0;i<2;++i){
            auto& e=eyes[i];e.width=int(views[i].recommendedImageRectWidth);e.height=int(views[i].recommendedImageRectHeight);
            XrSwapchainCreateInfo sw=xrStruct<XrSwapchainCreateInfo>(XR_TYPE_SWAPCHAIN_CREATE_INFO);sw.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;sw.format=format;
            sw.sampleCount=1;sw.width=e.width;sw.height=e.height;sw.faceCount=1;sw.arraySize=1;sw.mipCount=1;
            XR(xrCreateSwapchain(session,&sw,&e.swap));XR(xrEnumerateSwapchainImages(e.swap,0,&count,nullptr));
            e.images.assign(count,xrStruct<XrSwapchainImageOpenGLESKHR>(XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR));
            XR(xrEnumerateSwapchainImages(e.swap,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(e.images.data())));
            glGenFramebuffers(1,&e.fbo);glGenRenderbuffers(1,&e.depth);glBindRenderbuffer(GL_RENDERBUFFER,e.depth);
            glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,e.width,e.height);
        }
        log("Native OpenXR stereo session initialized");
    }
    void events(){
        XrEventDataBuffer e=xrStruct<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);XrResult result;
        while((result=xrPollEvent(instance,&e))==XR_SUCCESS){
            if(e.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){
                auto state=reinterpret_cast<XrEventDataSessionStateChanged*>(&e)->state;
                using S=scalevr::SessionEvent;
                const auto mapped=state==XR_SESSION_STATE_READY?S::ready:state==XR_SESSION_STATE_FOCUSED?S::focused:
                    state==XR_SESSION_STATE_VISIBLE?S::visible:state==XR_SESSION_STATE_SYNCHRONIZED?S::synchronized:
                    state==XR_SESSION_STATE_STOPPING?S::stopping:state==XR_SESSION_STATE_EXITING?S::exiting:
                    state==XR_SESSION_STATE_LOSS_PENDING?S::loss:S::idle;
                lifecycle.event(mapped,[&]{XrSessionBeginInfo begin=xrStruct<XrSessionBeginInfo>(XR_TYPE_SESSION_BEGIN_INFO);begin.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;XR(xrBeginSession(session,&begin));},
                    [&]{XR(xrEndSession(session));},[&]{disarm();gpuTimer.invalidate();persist();});
            }else if(e.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)exit=true;
            e=xrStruct<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);
        }
        if(result!=XR_EVENT_UNAVAILABLE)check(result,"xrPollEvent");
    }
    uint32_t acquireEye(size_t eye){
        XrSwapchainImageAcquireInfo acquire=xrStruct<XrSwapchainImageAcquireInfo>(XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO);
        uint32_t index=0;
        XR(xrAcquireSwapchainImage(eyes[eye].swap,&acquire,&index));
        return index;
    }
    bool waitEye(size_t eye,XrDuration timeout){
        XrSwapchainImageWaitInfo wait=xrStruct<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);
        wait.timeout=timeout;
        const auto result=xrWaitSwapchainImage(eyes[eye].swap,&wait);
        check(result,"xrWaitSwapchainImage");
        return result==XR_SUCCESS;
    }
    void releaseEye(size_t eye){
        XrSwapchainImageReleaseInfo release=xrStruct<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);
        XR(xrReleaseSwapchainImage(eyes[eye].swap,&release));
    }
    void drawEye(size_t i,const XrView& eyeView,uint32_t index,
                 const std::array<std::optional<scalevr::Pose>,2>& controllers,
                 XrCompositionLayerProjectionView& layerView){
        const auto& p=eyeView.pose;const auto& f=eyeView.fov;auto& e=eyes[i];
        auto m=scalevr::multiply(scalevr::projection({f.angleLeft,f.angleRight,f.angleDown,f.angleUp},.05*rig.scale,
            miniature.childActive?.16:miniature.parentActive?1.2:100.),
            scalevr::view(rig.toWorld(pose(p))));
        if(coopRequested){
            auto viewPose=rig.toWorld(pose(p));viewPose.position=viewPose.position-coopMeshOrigin;
            m=scalevr::multiply(scalevr::projection({f.angleLeft,f.angleRight,f.angleDown,f.angleUp},.05*rig.scale,100.),scalevr::view(viewPose));
        }
        glBindFramebuffer(GL_FRAMEBUFFER,e.fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,e.images.at(index).image,0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,e.depth);
        require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Eye framebuffer incomplete");
        glViewport(0,0,e.width,e.height);glEnable(GL_DEPTH_TEST);glClearColor(arenaMode?.085f:.035f,arenaMode?.040f:.055f,arenaMode?.12f:.075f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        if(!arenaMode){
            const auto orientation=rig.toWorld(pose(p)).orientation;
            const Vec forward=scalevr::rotate(orientation,{0,0,-1}),right=scalevr::rotate(orientation,{1,0,0}),up=scalevr::rotate(orientation,{0,1,0});
            glUseProgram(skyProgram);glUniform4f(skyTangents,std::tan(f.angleLeft),std::tan(f.angleRight),std::tan(f.angleDown),std::tan(f.angleUp));
            glUniform3f(skyForward,float(forward.x),float(forward.y),float(forward.z));glUniform3f(skyRight,float(right.x),float(right.y),float(right.z));
            glUniform3f(skyUp,float(up.x),float(up.y),float(up.z));glUniform1f(skyClock,realismTime);glUniform1f(skyWet,coopRequested?(coop.ready()&&coop.local().posture==scale::net::Posture::Swim?1.f:0.f):(swim.wet?1.f:0.f));glUniform1f(skyDread,float(witnessDread));
            glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glBindVertexArray(vao);glDrawArrays(GL_TRIANGLES,0,3);
            glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);
        }
        glUseProgram(program);glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        const auto eyeWorld=rig.toWorld(pose(p)).position;
        glUniform3f(realismEye,float(eyeWorld.x),float(eyeWorld.y),float(eyeWorld.z));
        glUniform1f(realismClock,realismTime);glUniform1f(realismWet,(!arenaMode&&swim.wet)?1.f:0.f);glUniform1f(realismDread,float(witnessDread));glUniform1f(realismWitnessInvScale,float(1./std::max(rig.scale,1.e-12)));
        glUniform1i(realismMaterial,0);
        if(coopRequested){
            glUniform1f(realismClock,coop.ready()?float(coop.scene().solarClock):realismTime);
            glUniform1f(realismWet,coop.ready()&&coop.local().posture==scale::net::Posture::Swim?1.f:0.f);
            drawCoopEye(m,eyeWorld-coopMeshOrigin);
            if(coop.ready()){
                glBindVertexArray(handVao);
                for(size_t hand=0;hand<controllers.size();++hand)if(controllers[hand]){
                    auto relative=*controllers[hand];relative.position=relative.position-coopMeshOrigin;
                    auto handModel=scalevr::model(relative);
                    for(int c=0;c<3;++c)for(int r=0;r<3;++r)handModel[c*4+r]*=float(rig.scale);
                    const auto handMatrix=scalevr::multiply(m,handModel);
                    glUniformMatrix4fv(matrix,1,GL_FALSE,handMatrix.data());
                    glVertexAttrib3f(1,hand==0?(coop.radioRoute()?1.f:.2f):1.f,coop.voiceReady()?.9f:.4f,.6f);
                    glDrawArrays(GL_LINES,0,6);
                }
            }
        }else{
        drawWorld();
        if(!arenaMode){
            glUniform1i(realismMaterial,1);
            if(miningCracks.count){glBindVertexArray(miningCracks.vao);glDrawArrays(GL_TRIANGLES,0,miningCracks.count);}
            glUniform1i(realismMaterial,3);
            for(unsigned marker=0;marker<miniatureMarkers.size();++marker){
                auto& mesh=miniatureMarkers[marker];
                if(mesh.count&&(!miniature.parentActive||!miniature.parent||unsigned(miniature.parent->anchor.kind)!=marker)){
                    glBindVertexArray(mesh.vao);glDrawArrays(GL_TRIANGLES,0,mesh.count);
                }
            }
            if(miniatureMesh.count){glBindVertexArray(miniatureMesh.vao);glDrawArrays(GL_TRIANGLES,0,miniatureMesh.count);}
            glUniform1i(realismMaterial,0);
        }
        drawLabArt(m,eyeWorld);
        glUniform3f(realismEye,float(eyeWorld.x),float(eyeWorld.y),float(eyeWorld.z));
        if(arenaMode){
            glBindVertexArray(horizonVao);glDrawArrays(GL_TRIANGLES,0,horizonCount);
            glBindVertexArray(arenaVao);glDrawArrays(GL_TRIANGLES,0,arenaCount);
        }
        drawWater(m);
        glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());
        glBindVertexArray(vao);glVertexAttrib3f(1,.30f,.85f,.56f);glDrawArrays(GL_LINES,0,vertexCount);
        if(selected){
            const auto marker=scalevr::multiply(m,scalevr::model({selected->point+Vec{0,.035,0},{}}));
            glUniformMatrix4fv(matrix,1,GL_FALSE,marker.data());glBindVertexArray(selectionVao);
            glVertexAttrib3f(1,1.f,.8f,.12f);glDrawArrays(GL_LINE_LOOP,0,16);
        }
        if(landingPreview){
            auto markModel=scalevr::model({landingPreview->point+Vec{0,.055*rig.scale,0},{}});
            markModel[0]*=float(rig.scale);markModel[10]*=float(rig.scale);
            const auto marker=scalevr::multiply(m,markModel);
            glUniformMatrix4fv(matrix,1,GL_FALSE,marker.data());glBindVertexArray(selectionVao);
            glVertexAttrib3f(1,.27f,.95f,1.f);glDrawArrays(GL_LINE_LOOP,0,16);
        }
        glBindVertexArray(handVao);
        for(size_t hand=0;hand<controllers.size();++hand)if(controllers[hand]){
            auto handModel=scalevr::model(*controllers[hand]);
            for(int col=0;col<3;++col)for(int row=0;row<3;++row)handModel[col*4+row]*=float(rig.scale);
            const auto handMatrix=scalevr::multiply(m,handModel);
            glUniformMatrix4fv(matrix,1,GL_FALSE,handMatrix.data());
            glVertexAttrib3f(1,hand==0?.2f:1.f,.7f,hand==0?1.f:.2f);
            glDrawArrays(GL_LINES,0,6);
        }
        if(wristGauge.count){
            glUniformMatrix4fv(matrix,1,GL_FALSE,m.data());glBindVertexArray(wristGauge.vao);
            glDrawArrays(GL_TRIANGLES,0,wristGauge.count);
        }
        }
        if(comfortScale.vignette>0.f){
            glUseProgram(comfortProgram);glUniform1f(comfortStrength,comfortScale.vignette);
            glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            glBindVertexArray(vao);glDrawArrays(GL_TRIANGLES,0,3);
            glDisable(GL_BLEND);glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);glUseProgram(program);
        }
        // Depth is private scratch, cleared before the next draw.
        // Preserve the runtime color attachment for composition.
        constexpr GLenum scratch=GL_DEPTH_ATTACHMENT;
        glInvalidateFramebuffer(GL_FRAMEBUFFER,1,&scratch);
        glBindFramebuffer(GL_FRAMEBUFFER,0);glFlush();
        layerView.pose=p;layerView.fov=f;layerView.subImage.swapchain=e.swap;layerView.subImage.imageRect.extent={e.width,e.height};
    }
    void frame(){
        XrFrameWaitInfo wait=xrStruct<XrFrameWaitInfo>(XR_TYPE_FRAME_WAIT_INFO);XrFrameState state=xrStruct<XrFrameState>(XR_TYPE_FRAME_STATE);XR(xrWaitFrame(session,&wait,&state));
        const auto cpuStart=std::chrono::steady_clock::now();
        XrFrameBeginInfo begin=xrStruct<XrFrameBeginInfo>(XR_TYPE_FRAME_BEGIN_INFO);XR(xrBeginFrame(session,&begin));
        FrameEnd end(session,state.predictedDisplayTime);
        realismTime=float(std::fmod(double(state.predictedDisplayTime)*1.e-9,1200.));
        auto acquire=[this](size_t eye){return acquireEye(eye);};
        auto ready=[this](size_t eye,XrDuration timeout){return waitEye(eye,timeout);};
        auto release=[this](size_t eye){releaseEye(eye);};
        std::array<XrCompositionLayerProjectionView,2> layers{xrStruct<XrCompositionLayerProjectionView>(XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW),xrStruct<XrCompositionLayerProjectionView>(XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW)};
        XrCompositionLayerProjection layer=xrStruct<XrCompositionLayerProjection>(XR_TYPE_COMPOSITION_LAYER_PROJECTION);layer.space=space;
        const XrCompositionLayerBaseHeader* submitted=nullptr;
        auto outcome=scalevr::FrameOutcome::runtimeSkip;
        if(state.shouldRender){
            outcome=scalevr::FrameOutcome::invalidViews;
            const auto gpu=gpuTimer.collect();
            frameTiming.stereoGpu.count+=gpu.count;
            frameTiming.stereoGpu.totalMs+=gpu.totalMs;
            frameTiming.stereoGpu.peakMs=std::max(frameTiming.stereoGpu.peakMs,gpu.peakMs);
            std::array<XrView,2> views{xrStruct<XrView>(XR_TYPE_VIEW),xrStruct<XrView>(XR_TYPE_VIEW)};XrViewState vs=xrStruct<XrViewState>(XR_TYPE_VIEW_STATE);uint32_t count=0;
            XrViewLocateInfo locate=xrStruct<XrViewLocateInfo>(XR_TYPE_VIEW_LOCATE_INFO);locate.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;locate.displayTime=state.predictedDisplayTime;locate.space=space;
            XR(xrLocateViews(session,&locate,&vs,2,&count,views.data()));
            if(count==2&&(vs.viewStateFlags&XR_VIEW_STATE_POSITION_VALID_BIT)&&(vs.viewStateFlags&XR_VIEW_STATE_ORIENTATION_VALID_BIT)){
                const bool rendered=stereoImages.render(state.predictedDisplayPeriod,acquire,ready,release,
                    [&](const std::array<uint32_t,2>& indices){
                        const Vec head=(pose(views[0].pose).position+pose(views[1].pose).position)*.5;
                        constexpr auto tracked=XR_VIEW_STATE_POSITION_TRACKED_BIT|XR_VIEW_STATE_ORIENTATION_TRACKED_BIT;
                        coopHeadOrientation=pose(views[0].pose).orientation;
                        const auto controllers=updateControls(state.predictedDisplayTime,head,(vs.viewStateFlags&tracked)==tracked,
                            double(state.predictedDisplayPeriod)*1e-9);
                        if(!coopRequested){
                            streamWorld(rig.toWorld({head,{}}).position,views,double(state.predictedDisplayPeriod)*1e-9);
                            uploadArena(controllers[1]);
                            updateLabArt(rig.toWorld({head,{}}).position,double(state.predictedDisplayPeriod)*1e-9);
                        }
                        const auto measured=gpuTimer.measure();
                        for(size_t i=0;i<2;++i)
                            drawEye(i,views[i],indices[i],controllers,layers[i]);
                    });
                if(rendered){
                    outcome=scalevr::FrameOutcome::submitted;
                    consecutiveImageMisses=0;
                    layer.viewCount=2;layer.views=layers.data();
                    submitted=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
                }else{
                    outcome=scalevr::FrameOutcome::imageWait;
                    // Don't apply a terrain edit or snap turn to an unseen frame.
                    disarm();
                    if(++consecutiveImageMisses==1||consecutiveImageMisses%72==0)
                        __android_log_print(ANDROID_LOG_WARN,"ScaleQuest","Stereo image deadline missed (%u); retrying the same images",consecutiveImageMisses);
                }
            }else{
                disarm();
                stereoImages.recycle(ready,release);
            }
        }else{
            disarm();
            stereoImages.recycle(ready,release);
        }
        if(coopRequested&&outcome!=scalevr::FrameOutcome::submitted){coopSuspend();coop.tick(coopNow(),false);}
        end.submit(submitted);
        // Wall time spent preparing and submitting, not CPU busy time. It
        // excludes xrWaitFrame and the later save enqueue, and is not displayed FPS.
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now()-cpuStart).count();
        frameTiming.finish(outcome,static_cast<std::uint64_t>(ns),state.predictedDisplayPeriod);
        if(frameTiming.frames>=180) reportTiming();
    }
};
}
void android_main(android_app* app){
    try{
        Lab lab;lab.init(app);
        while(!app->destroyRequested&&!lab.exit){
            int events=0;android_poll_source* source=nullptr;
            int timeout=lab.running?0:100;
            while(ALooper_pollOnce(timeout,nullptr,&events,reinterpret_cast<void**>(&source))>=0){
                if(source)source->process(app,source);if(app->destroyRequested)break;timeout=0;
            }
            if(app->destroyRequested)break;
            lab.events();if(lab.running&&!lab.exit)lab.frame();
            if(!lab.exit)lab.periodicSave();
        }
    }catch(const std::exception& e){__android_log_print(ANDROID_LOG_ERROR,"ScaleQuest","%s",e.what());}
    if(!app->destroyRequested)ANativeActivity_finish(app->activity);
    while(!app->destroyRequested){
        int events=0;android_poll_source* source=nullptr;
        if(ALooper_pollOnce(100,nullptr,&events,reinterpret_cast<void**>(&source))>=0&&source)source->process(app,source);
    }
}

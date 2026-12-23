#pragma once
// Optional vendor SDK, never required by the public build. This boundary owns
// only live DX12 evaluation: no network downloads, settings or save writes.
#include "dx-temporal-motion.hpp"
#include <optional>
#include <filesystem>
#include <cwctype>
#include <vector>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef _WIN32
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#undef near
#undef far
#if defined(SCALE_ENABLE_STREAMLINE)
#include <sl.h>
#include <sl_dlss.h>
#include <sl_security.h>
#endif
namespace dxsl {
struct Input {
    ID3D12Resource *color{},*depth{},*motion{},*reactive{},*output{};
    ID3D12GraphicsCommandList* commands{};
    View current{},previous{};bool reset{},hdr{};
    unsigned mode{},width{},height{},outputWidth{},outputHeight{};
    std::array<float,2> jitter{};
};
class Runtime {
#if defined(SCALE_ENABLE_STREAMLINE)
    HMODULE module{};
    std::vector<HANDLE> verifiedFiles;
    bool initialized=false,ready=false;
    uint32_t frame=0;
    sl::ViewportHandle viewport{0};
    PFun_slInit* init{};PFun_slShutdown* shutdown{};
    PFun_slSetD3DDevice* setDevice{};PFun_slIsFeatureSupported* supported{};
    PFun_slGetFeatureFunction* feature{};PFun_slGetNewFrameToken* token{};
    PFun_slSetConstants* constants{};PFun_slSetTagForFrame* tags{};
    PFun_slEvaluateFeature* evaluate{};PFun_slUpgradeInterface* upgrade{};
    PFun_slFreeResources* freeResources{};
    PFun_slDLSSSetOptions* options{};PFun_slDLSSGetOptimalSettings* optimal{};
    template<class T> bool get(T*& out,const char* name){out=reinterpret_cast<T*>(GetProcAddress(module,name));return out!=nullptr;}
    static bool good(sl::Result r){return r==sl::Result::eOk;}
    static sl::DLSSOptions settings(unsigned mode,unsigned w,unsigned h,bool hdr){
        sl::DLSSOptions o{};
        o.mode=mode==1?sl::DLSSMode::eMaxQuality:mode==2?sl::DLSSMode::eBalanced:mode==3?sl::DLSSMode::eMaxPerformance:mode==4?sl::DLSSMode::eDLAA:sl::DLSSMode::eOff;
        o.outputWidth=w;o.outputHeight=h;o.colorBuffersHDR=hdr?sl::Boolean::eTrue:sl::Boolean::eFalse;
        o.useAutoExposure=sl::Boolean::eTrue;return o;
    }
    static sl::float4x4 convert(const dxframe::Matrix& m){
        sl::float4x4 out;for(unsigned i=0;i<4;++i)out.setRow(i,{m.at(i,0),m.at(i,1),m.at(i,2),m.at(i,3)});return out;
    }
    static sl::float3 vec(Vec v){return {float(v.x),float(v.y),float(v.z)};}
#endif
public:
    Runtime()=default;Runtime(const Runtime&)=delete;Runtime& operator=(const Runtime&)=delete;
    ~Runtime(){
#if defined(SCALE_ENABLE_STREAMLINE)
        finish();
        if(module)FreeLibrary(module);
        for(auto file:verifiedFiles)CloseHandle(file);
#endif
    }
    void finish(){
#if defined(SCALE_ENABLE_STREAMLINE)
        if(initialized&&shutdown){(void)shutdown();initialized=false;ready=false;}
#endif
    }
    bool available()const{
#if defined(SCALE_ENABLE_STREAMLINE)
        return ready;
#else
        return false;
#endif
    }
    bool initialize(bool warp){
#if defined(SCALE_ENABLE_STREAMLINE)
        if(warp)return false;
        wchar_t exe[32768]{};const DWORD n=GetModuleFileNameW(nullptr,exe,DWORD(std::size(exe)));
        if(!n||n>=std::size(exe))return false;
        const auto dir=std::filesystem::path(exe).parent_path()/L"streamline";
        const auto attr=GetFileAttributesW(dir.c_str());
        if(attr==INVALID_FILE_ATTRIBUTES||(attr&FILE_ATTRIBUTE_REPARSE_POINT)||!(attr&FILE_ATTRIBUTE_DIRECTORY))return false;
        std::error_code ec;
        for(const auto& entry:std::filesystem::directory_iterator(dir,ec)){
            if(ec)return false;
            auto ext=entry.path().extension().wstring();for(auto& c:ext)c=wchar_t(towlower(c));
            if(ext!=L".dll")continue;
            const DWORD flags=GetFileAttributesW(entry.path().c_str());
            if(flags==INVALID_FILE_ATTRIBUTES||(flags&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return false;
            // Deny writes/delete while checking and loading executable modules.
            HANDLE f=CreateFileW(entry.path().c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(f==INVALID_HANDLE_VALUE)return false;
            verifiedFiles.push_back(f);
            if(!sl::security::verifyEmbeddedSignature(entry.path().c_str()))return false;
        }
        if(ec||verifiedFiles.empty())return false;
        const auto dll=dir/L"sl.interposer.dll";
        if(!sl::security::verifyEmbeddedSignature(dll.c_str()))return false;
        module=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module)return false;
#define SCALE_SL_GET(var,name) if(!get(var,#name))return false
        SCALE_SL_GET(init,slInit);SCALE_SL_GET(shutdown,slShutdown);SCALE_SL_GET(setDevice,slSetD3DDevice);
        SCALE_SL_GET(supported,slIsFeatureSupported);SCALE_SL_GET(feature,slGetFeatureFunction);
        SCALE_SL_GET(token,slGetNewFrameToken);SCALE_SL_GET(constants,slSetConstants);
        SCALE_SL_GET(tags,slSetTagForFrame);SCALE_SL_GET(evaluate,slEvaluateFeature);
        SCALE_SL_GET(upgrade,slUpgradeInterface);SCALE_SL_GET(freeResources,slFreeResources);
#undef SCALE_SL_GET
        const wchar_t* paths[]{dir.c_str()};const sl::Feature features[]{sl::kFeatureDLSS};
        sl::Preferences p{};p.pathsToPlugins=paths;p.numPathsToPlugins=1;p.featuresToLoad=features;p.numFeaturesToLoad=1;
        p.flags=sl::PreferenceFlags::eDisableCLStateTracking|sl::PreferenceFlags::eUseManualHooking|
            sl::PreferenceFlags::eUseFrameBasedResourceTagging|sl::PreferenceFlags::eDisableDebugText;
        p.engine=sl::EngineType::eCustom;p.engineVersion="0.8.28";p.projectId="70ed199a-3b89-48fb-b950-2173f09da62b";
        p.renderAPI=sl::RenderAPI::eD3D12;
        initialized=good(init(p,sl::kSDKVersion));return initialized;
#else
        (void)warp;return false;
#endif
    }
    bool bind(ID3D12Device* device,DXGI_ADAPTER_DESC1 adapter){
#if defined(SCALE_ENABLE_STREAMLINE)
        if(!initialized||adapter.VendorId!=0x10de||!good(setDevice(device)))return false;
        sl::AdapterInfo info{};info.deviceLUID=reinterpret_cast<uint8_t*>(&adapter.AdapterLuid);info.deviceLUIDSizeInBytes=sizeof(LUID);
        if(!good(supported(sl::kFeatureDLSS,info)))return false;
        void* f=nullptr;if(!good(feature(sl::kFeatureDLSS,"slDLSSSetOptions",f))||!f)return false;
        options=reinterpret_cast<PFun_slDLSSSetOptions*>(f);
        f=nullptr;if(!good(feature(sl::kFeatureDLSS,"slDLSSGetOptimalSettings",f))||!f)return false;
        optimal=reinterpret_cast<PFun_slDLSSGetOptimalSettings*>(f);
        ready=true;return true;
#else
        (void)device;(void)adapter;return false;
#endif
    }
    bool hook(void** swapchain){
#if defined(SCALE_ENABLE_STREAMLINE)
        if(!ready)return false;ready=good(upgrade(swapchain));return ready;
#else
        (void)swapchain;return false;
#endif
    }
    void reset(){
#if defined(SCALE_ENABLE_STREAMLINE)
        if(ready)freeResources(sl::kFeatureDLSS,viewport);
#endif
    }
    std::optional<std::array<unsigned,2>> dimensions(unsigned mode,unsigned w,unsigned h,bool hdr)const{
#if defined(SCALE_ENABLE_STREAMLINE)
        if(!ready||!mode)return {};
        sl::DLSSOptimalSettings s{};
        if(!good(optimal(settings(mode,w,h,hdr),s))||!s.optimalRenderWidth||!s.optimalRenderHeight||
            s.optimalRenderWidth>w||s.optimalRenderHeight>h)return {};
        return std::array<unsigned,2>{s.optimalRenderWidth,s.optimalRenderHeight};
#else
        (void)mode;(void)w;(void)h;(void)hdr;return {};
#endif
    }
    bool run(const Input& in){
#if defined(SCALE_ENABLE_STREAMLINE)
        if(!ready||!in.mode||!in.commands||!in.output||!in.color||!in.depth||!in.motion||!in.reactive||
           dxframe::logarithmicDepth(in.current)||!in.width||!in.height||!in.outputWidth||!in.outputHeight)return false;
        const auto dims=dimensions(in.mode,in.outputWidth,in.outputHeight,in.hdr);
        if(!dims||(*dims)[0]!=in.width||(*dims)[1]!=in.height)return false;
        if(!good(options(viewport,settings(in.mode,in.outputWidth,in.outputHeight,in.hdr))))return false;
        const auto transforms=dxtemporal::clipBridge(in.current,in.reset?in.current:in.previous,in.width,in.height);
        if(!transforms)return false;
        sl::Constants c{};c.cameraViewToClip=convert(transforms->projection);c.clipToCameraView=convert(transforms->inverseProjection);
        c.clipToPrevClip=convert(transforms->toPrevious);c.prevClipToClip=convert(transforms->toCurrent);
        c.jitterOffset={in.jitter[0],in.jitter[1]};c.mvecScale={1,1};
        c.cameraPinholeOffset={0,0};c.cameraPos=vec(in.current.camera);c.cameraUp=vec(in.current.up);
        c.cameraRight=vec(in.current.right);c.cameraFwd=vec(in.current.forward);
        c.cameraNear=float(in.current.near);c.cameraFar=float(in.current.far);
        c.cameraFOV=2.f*std::atan(1.f/in.current.fov);c.cameraAspectRatio=float(in.width)/in.height;
        c.depthInverted=sl::Boolean::eFalse;c.cameraMotionIncluded=sl::Boolean::eTrue;c.motionVectors3D=sl::Boolean::eFalse;
        c.motionVectorsJittered=sl::Boolean::eFalse;c.reset=in.reset?sl::Boolean::eTrue:sl::Boolean::eFalse;
        sl::FrameToken* t=nullptr;const uint32_t index=frame++;
        if(!good(token(t,&index))||!t||!good(constants(c,*t,viewport)))return false;
        constexpr auto read=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        sl::Resource r[]{
            {sl::ResourceType::eTex2d,in.color,read},{sl::ResourceType::eTex2d,in.depth,read},
            {sl::ResourceType::eTex2d,in.motion,read},{sl::ResourceType::eTex2d,in.reactive,read},
            {sl::ResourceType::eTex2d,in.output,D3D12_RESOURCE_STATE_UNORDERED_ACCESS}};
        sl::Extent input{0,0,in.width,in.height},output{0,0,in.outputWidth,in.outputHeight};
        constexpr auto life=sl::ResourceLifecycle::eValidUntilEvaluate;
        const sl::ResourceTag tag[]{
            {&r[0],sl::kBufferTypeScalingInputColor,life,&input},{&r[1],sl::kBufferTypeDepth,life,&input},
            {&r[2],sl::kBufferTypeMotionVectors,life,&input},{&r[3],sl::kBufferTypeReactiveMaskHint,life,&input},
            {&r[4],sl::kBufferTypeScalingOutputColor,life,&output}};
        auto* cmd=reinterpret_cast<sl::CommandBuffer*>(in.commands);
        const sl::BaseStructure* inputs[]{&viewport};
        return good(tags(*t,viewport,tag,5,cmd))&&good(evaluate(sl::kFeatureDLSS,*t,inputs,1,cmd));
#else
        (void)in;return false;
#endif
    }
};
}
#endif

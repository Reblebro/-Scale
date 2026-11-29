#pragma once
// Optional direct NVIDIA NGX Vulkan adapter. Requires the official SDK headers
// and library; no runtime or SDK redistribution in the regular game.
#include <vulkan/vulkan.h>
#include <nvsdk_ngx_helpers_vk.h>
#include <nvsdk_ngx_helpers.h>
#include <array>
#include <vector>
#include <string>
#include <cmath>
#include <stdexcept>
namespace ngxsr {
inline void require(NVSDK_NGX_Result r,const char* stage){
    if(!NVSDK_NGX_SUCCEED(r))throw std::runtime_error(std::string(stage)+": NGX result "+std::to_string(static_cast<unsigned>(r)));
}
struct Extent{unsigned width{},height{};bool operator==(const Extent&)const=default;};
struct Image{
    VkImage image{};VkImageView view{};VkFormat format=VK_FORMAT_UNDEFINED;
    VkImageSubresourceRange range{};Extent extent{};
    bool valid()const{return image&&view&&format!=VK_FORMAT_UNDEFINED&&extent.width&&extent.height&&range.levelCount==1&&range.layerCount==1&&range.aspectMask;}
    NVSDK_NGX_Resource_VK resource(bool write=false)const{
        return NVSDK_NGX_Create_ImageView_Resource_VK(view,image,range,format,extent.width,extent.height,write);
    }
};
struct Frame{
    Image color,depth,motion,output;
    float jitterX{},jitterY{},deltaMs{};
    bool reset{};
};
class Session{
    VkDevice device{};NVSDK_NGX_Parameter* params{};NVSDK_NGX_Handle* feature{};
    Extent input{},output{};bool resetNext=true;
public:
    Session()=default;
    Session(const Session&)=delete;Session& operator=(const Session&)=delete;
    ~Session(){close();}
    // The owner must enable the feature's required instance/device extensions
    // before calling open; the renderer owns synchronization/layout transitions.
    void open(VkInstance instance,VkPhysicalDevice physical,VkDevice logical,const char* project,const wchar_t* data){
        if(device||!instance||!physical||!logical||!project||!*project||!data)throw std::invalid_argument("invalid NGX initialization");
        require(NVSDK_NGX_VULKAN_Init_with_ProjectID(project,NVSDK_NGX_ENGINE_TYPE_CUSTOM,"Scale",data,instance,physical,logical,vkGetInstanceProcAddr,vkGetDeviceProcAddr),"NGX initialization");
        device=logical;
        try{
            require(NVSDK_NGX_VULKAN_GetCapabilityParameters(&params),"NGX capabilities");
            if(!params)throw std::runtime_error("NGX capability parameters missing");
            int available=0;require(params->Get(NVSDK_NGX_Parameter_SuperSampling_Available,&available),"DLSS availability");
            if(!available)throw std::runtime_error("DLSS SR unavailable");
        }catch(...){close();throw;}
    }
    Extent recommended(Extent display,NVSDK_NGX_PerfQuality_Value mode){
        if(!params||!display.width||!display.height)throw std::invalid_argument("missing DLSS output extent");
        Extent optimal{},maximum{},minimum{};float sharpness=0;
        require(NGX_DLSS_GET_OPTIMAL_SETTINGS(params,display.width,display.height,mode,
            &optimal.width,&optimal.height,&maximum.width,&maximum.height,&minimum.width,&minimum.height,&sharpness),"DLSS recommended render extent");
        if(!optimal.width||!optimal.height||optimal.width>display.width||optimal.height>display.height)throw std::runtime_error("invalid NGX recommended extent");
        return optimal;
    }
    // Call on a recording command buffer, then submit and wait for its fence
    // before evaluate. The caller owns this dependency, not the NGX adapter.
    void create(VkCommandBuffer cmd,Extent render,Extent display,NVSDK_NGX_PerfQuality_Value mode,bool hdr=true){
        if(!device||!params||!cmd||feature||!render.width||!render.height||render.width>display.width||render.height>display.height)
            throw std::invalid_argument("invalid DLSS feature creation");
        NVSDK_NGX_DLSS_Create_Params p{};
        p.Feature.InWidth=render.width;p.Feature.InHeight=render.height;
        p.Feature.InTargetWidth=display.width;p.Feature.InTargetHeight=display.height;
        p.Feature.InPerfQualityValue=mode;
        // Color is linear HDR; motion in unjittered render-pixel units;
        // regular (non-reversed) normalized depth; NGX auto exposure.
        p.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
        if(hdr)p.InFeatureCreateFlags|=NVSDK_NGX_DLSS_Feature_Flags_IsHDR|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
        require(NGX_VULKAN_CREATE_DLSS_EXT1(device,cmd,1,1,&feature,params,&p),"DLSS feature creation");
        if(!feature)throw std::runtime_error("NGX returned no feature");
        input=render;output=display;resetNext=true;
    }
    void evaluate(VkCommandBuffer cmd,const Frame& f){
        if(!feature||!cmd||!f.color.valid()||!f.depth.valid()||!f.motion.valid()||!f.output.valid()||
            f.color.extent!=input||f.depth.extent!=input||f.motion.extent!=input||f.output.extent!=output||
            f.output.image==f.color.image||f.output.image==f.depth.image||f.output.image==f.motion.image||
            !std::isfinite(f.jitterX)||!std::isfinite(f.jitterY)||std::abs(f.jitterX)>.5f||std::abs(f.jitterY)>.5f||
            !std::isfinite(f.deltaMs)||f.deltaMs<=0||f.deltaMs>500)
            throw std::invalid_argument("invalid DLSS resources or temporal constants");
        auto color=f.color.resource(),depth=f.depth.resource(),motion=f.motion.resource(),out=f.output.resource(true);
        NVSDK_NGX_VK_DLSS_Eval_Params p{};
        p.Feature.pInColor=&color;p.Feature.pInOutput=&out;p.pInDepth=&depth;p.pInMotionVectors=&motion;
        p.InRenderSubrectDimensions.Width=input.width;p.InRenderSubrectDimensions.Height=input.height;
        p.InJitterOffsetX=f.jitterX;p.InJitterOffsetY=f.jitterY;
        p.InMVScaleX=1;p.InMVScaleY=1;p.InReset=resetNext||f.reset;
        p.InPreExposure=1;p.InExposureScale=1;p.InFrameTimeDeltaInMsec=f.deltaMs;
        resetNext=true;
        require(NGX_VULKAN_EVALUATE_DLSS_EXT(cmd,feature,params,&p),"DLSS evaluation");
        resetNext=false;
    }
    void invalidateHistory(){resetNext=true;}
    void close()noexcept{
        if(!device)return;
        vkDeviceWaitIdle(device);
        if(feature)NVSDK_NGX_VULKAN_ReleaseFeature(feature);
        if(params)NVSDK_NGX_VULKAN_DestroyParameters(params);
        NVSDK_NGX_VULKAN_Shutdown1(device);
        feature=nullptr;params=nullptr;device={};resetNext=true;
    }
};
}

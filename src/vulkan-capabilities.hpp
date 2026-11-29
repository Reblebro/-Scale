#pragma once
// !Scale Vulkan capability discovery for the planned optional native backend.
// Driver discovery is deliberately separate from rendering: the OpenGL 3.3
// renderer has no Vulkan swapchain, acceleration structures, or NGX buffers.
// Thus an RTX-capable GPU must NOT be reported as active ray-traced rendering.
// No Vulkan SDK or Vulkan linker dependency is required to build the game.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>
// SDL2 provides these runtime loader functions on both Linux and Windows.
extern "C" void* SDL_LoadObject(const char* sofile);
extern "C" void* SDL_LoadFunction(void* handle,const char* name);
extern "C" void SDL_UnloadObject(void* handle);

namespace graphicsbackend {
namespace vkprobe {
using Result=std::int32_t;
using Handle=void*;
struct ApplicationInfo {
    std::uint32_t type=0;const void* next=nullptr;
    const char* application="!Scale";std::uint32_t applicationVersion=1;
    const char* engine="!Scale";std::uint32_t engineVersion=1;
    std::uint32_t apiVersion=(1u<<22); // Vulkan 1.0: sufficient for extension discovery.
};
struct InstanceInfo {
    std::uint32_t type=1;const void* next=nullptr;std::uint32_t flags=0;
    const ApplicationInfo* application=nullptr;
    std::uint32_t layerCount=0;const char* const* layers=nullptr;
    std::uint32_t extensionCount=0;const char* const* extensions=nullptr;
};
struct Extension { char name[256];std::uint32_t version; };
using Proc=void(*)();
using GetProc=Proc(*)(Handle,const char*);
using CreateInstance=Result(*)(const InstanceInfo*,const void*,Handle*);
using DestroyInstance=void(*)(Handle,const void*);
using EnumeratePhysicalDevices=Result(*)(Handle,std::uint32_t*,Handle*);
using EnumerateDeviceExtensions=Result(*)(Handle,const char*,std::uint32_t*,Extension*);
using DeviceProperties=void(*)(Handle,void*);
// VkQueueFamilyProperties in Vulkan 1.0: flags, count, timestampValidBits,
// and a 3-component minimum image-transfer granularity (24 bytes).
inline bool has(const std::vector<Extension>& extensions,const char* name){
    return std::any_of(extensions.begin(),extensions.end(),[&](const Extension& e){
        return std::strncmp(e.name,name,sizeof(e.name))==0;
    });
}
struct QueueFamilyProperties {
    std::uint32_t flags=0,count=0,timestampBits=0;
    std::uint32_t granularity[3]{};
};
static_assert(sizeof(QueueFamilyProperties)==24);
using EnumerateQueueFamilies=void(*)(Handle,std::uint32_t*,QueueFamilyProperties*);
struct DeviceReadiness {
    bool swapchain=false,graphicsQueue=false;
    bool accelerationStructure=false,rayQuery=false,rayPipeline=false;
    bool dynamicRendering=false,synchronization2=false;
    bool nativeRasterPrerequisites=false,rayExtensionCandidate=false;
};
inline DeviceReadiness assess(const std::vector<Extension>& ex,bool hasGraphicsQueue){
    DeviceReadiness status;
    status.swapchain=has(ex,"VK_KHR_swapchain");
    status.graphicsQueue=hasGraphicsQueue;
    status.accelerationStructure=has(ex,"VK_KHR_acceleration_structure");
    status.rayQuery=has(ex,"VK_KHR_ray_query");
    status.rayPipeline=has(ex,"VK_KHR_ray_tracing_pipeline");
    status.dynamicRendering=has(ex,"VK_KHR_dynamic_rendering");
    status.synchronization2=has(ex,"VK_KHR_synchronization2");
    status.nativeRasterPrerequisites=status.swapchain && status.graphicsQueue;
    status.rayExtensionCandidate=status.accelerationStructure && (status.rayQuery || status.rayPipeline);
    return status;
}
} // namespace vkprobe
inline void reportCapabilities(std::ostream& out){
    out<<"!Scale graphics backend: OpenGL 3.3 (implemented; no graphics context created for this probe)\n";
    out<<"RTX hardware ray tracing: NOT IMPLEMENTED in the OpenGL renderer\n";
    out<<"NVIDIA DLSS: NOT IMPLEMENTED (requires Vulkan/DX + NGX and temporal inputs)\n";
#ifdef _WIN32
    void* loader=SDL_LoadObject("vulkan-1.dll");
#else
    void* loader=SDL_LoadObject("libvulkan.so.1");
#endif
    if(!loader){out<<"Vulkan: no loader available\n";return;}
    struct Close{void* h;~Close(){if(h)SDL_UnloadObject(h);}} close{loader};
    using namespace vkprobe;
    const auto get=reinterpret_cast<GetProc>(SDL_LoadFunction(loader,"vkGetInstanceProcAddr"));
    if(!get){out<<"Vulkan: driver entry point unavailable\n";return;}
    auto create=reinterpret_cast<CreateInstance>(get(nullptr,"vkCreateInstance"));
    if(!create){out<<"Vulkan: instance creation entry point unavailable\n";return;}
    ApplicationInfo app{};InstanceInfo info{};info.application=&app;
    Handle instance=nullptr;
    const Result instanceResult=create(&info,nullptr,&instance);
    if(instanceResult!=0 || !instance){
        out<<"Vulkan: could not create a probe instance (VkResult "<<instanceResult<<")";
        if(instanceResult==-9)out<<"; no compatible Vulkan driver/ICD";
        out<<"\n";
        return;
    }
    auto destroy=reinterpret_cast<DestroyInstance>(get(instance,"vkDestroyInstance"));
    struct End{Handle instance;DestroyInstance destroy;~End(){if(instance && destroy)destroy(instance,nullptr);}} end{instance,destroy};
    auto devices=reinterpret_cast<EnumeratePhysicalDevices>(get(instance,"vkEnumeratePhysicalDevices"));
    auto extensions=reinterpret_cast<EnumerateDeviceExtensions>(get(instance,"vkEnumerateDeviceExtensionProperties"));
    auto properties=reinterpret_cast<DeviceProperties>(get(instance,"vkGetPhysicalDeviceProperties"));
    auto queues=reinterpret_cast<EnumerateQueueFamilies>(get(instance,"vkGetPhysicalDeviceQueueFamilyProperties"));
    if(!devices || !extensions || !queues){out<<"Vulkan: required device and queue enumeration unavailable\n";return;}
    std::uint32_t count=0;
    if(devices(instance,&count,nullptr)!=0 || count==0){out<<"Vulkan: no physical devices found\n";return;}
    count=std::min(count,32u);std::vector<Handle> physical(count);
    const auto deviceResult=devices(instance,&count,physical.data());
    if(deviceResult!=0 && deviceResult!=5){out<<"Vulkan: failed to enumerate GPUs\n";return;}
    count=std::min<std::uint32_t>(count,static_cast<std::uint32_t>(physical.size()));
    for(std::uint32_t i=0;i<count;i++){
        std::string gpu="GPU "+std::to_string(i);
        if(properties){
            // VkPhysicalDeviceProperties begins with five uint32s, followed
            // by the fixed 256-byte UTF-8 deviceName. Reserve excess space
            // for the full Vulkan-defined limits/properties tail.
            alignas(16) std::array<std::uint8_t,8192> raw{};
            properties(physical[i],raw.data());
            const char* name=reinterpret_cast<const char*>(raw.data()+20);
            const char* endName=static_cast<const char*>(std::memchr(name,0,256));
            const auto length=endName?static_cast<std::size_t>(endName-name):0;
            if(length>0 && length<256)gpu.assign(name,length);
        }
        std::uint32_t n=0;
        if(extensions(physical[i],nullptr,&n,nullptr)!=0){out<<gpu<<": extensions unavailable\n";continue;}
        n=std::min(n,2048u);std::vector<Extension> list(n);
        if(n){
            const auto status=extensions(physical[i],nullptr,&n,list.data());
            if(status!=0 && status!=5){out<<gpu<<": failed querying extensions\n";continue;}
            list.resize(std::min<std::uint32_t>(n,static_cast<std::uint32_t>(list.size())));
        }
        std::uint32_t queueCount=0;
        queues(physical[i],&queueCount,nullptr);
        queueCount=std::min(queueCount,128u);
        std::vector<QueueFamilyProperties> queueList(queueCount);
        if(queueCount){
            queues(physical[i],&queueCount,queueList.data());
            queueList.resize(std::min<std::uint32_t>(queueCount,static_cast<std::uint32_t>(queueList.size())));
        }
        const bool graphicsQueue=std::any_of(queueList.begin(),queueList.end(),
            [](const QueueFamilyProperties& q){return q.count>0 && (q.flags&1u)!=0;});
        const auto readiness=assess(list,graphicsQueue);
        out<<"Vulkan GPU: "<<gpu<<"\n";
        out<<"  Graphics queue: "<<(readiness.graphicsQueue?"yes":"no")<<"\n";
        out<<"  VK_KHR_swapchain: "<<(readiness.swapchain?"yes":"no")<<"\n";
        out<<"  Native raster prerequisites: "<<(readiness.nativeRasterPrerequisites?"detected":"missing")
           <<" (surface/present compatibility and scene renderer still unimplemented)\n";
        out<<"  VK_KHR_dynamic_rendering: "<<(readiness.dynamicRendering?"yes":"no")<<"\n";
        out<<"  VK_KHR_synchronization2: "<<(readiness.synchronization2?"yes":"no")<<"\n";
        out<<"  VK_KHR_acceleration_structure: "<<(readiness.accelerationStructure?"yes":"no")<<"\n";
        out<<"  VK_KHR_ray_query: "<<(readiness.rayQuery?"yes":"no")<<"\n";
        out<<"  VK_KHR_ray_tracing_pipeline: "<<(readiness.rayPipeline?"yes":"no")<<"\n";
        out<<"  RTX extension candidate: "<<(readiness.rayExtensionCandidate?"yes":"no")
           <<" (device features, GPU acceleration and rendering not enabled)\n";
    }
}
} // namespace graphicsbackend

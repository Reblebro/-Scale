// Genuine NVIDIA NGX SR dispatch on an NVIDIA Vulkan device.
// Synthetic flat-color frame only. No game integration or fake upscaler.
#include "../../src/ngx-vulkan-sr.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>
#include <vector>
#include <filesystem>
#include <stdexcept>
namespace {
void vkcheck(VkResult r,const char* stage){if(r!=VK_SUCCESS)throw std::runtime_error(std::string(stage)+": "+std::to_string(r));}
struct Resource{ngxsr::Image image{};VkDeviceMemory memory{};};
struct Device{
    VkInstance instance{};VkPhysicalDevice physical{};VkDevice device{};
    VkQueue queue{};uint32_t family{};VkCommandPool pool{};VkCommandBuffer cmd{};
    std::array<Resource,4> images{};
    VkBuffer readback{};VkDeviceMemory readMemory{};
    ~Device(){
        if(device){
            vkDeviceWaitIdle(device);
            if(pool)vkDestroyCommandPool(device,pool,nullptr);
            if(readback)vkDestroyBuffer(device,readback,nullptr);
            if(readMemory)vkFreeMemory(device,readMemory,nullptr);
            for(auto& r:images){
                if(r.image.view)vkDestroyImageView(device,r.image.view,nullptr);
                if(r.image.image)vkDestroyImage(device,r.image.image,nullptr);
                if(r.memory)vkFreeMemory(device,r.memory,nullptr);
            }
            vkDestroyDevice(device,nullptr);
        }
        if(instance)vkDestroyInstance(instance,nullptr);
    }
    static std::vector<const char*> extensions(uint32_t n,VkExtensionProperties* p){
        std::vector<const char*> result;
        for(uint32_t i=0;i<n;++i)result.push_back(p[i].extensionName);
        return result;
    }
    bool open(const NVSDK_NGX_FeatureDiscoveryInfo& discovery){
        uint32_t n=0;VkExtensionProperties* p=nullptr;
        ngxsr::require(NVSDK_NGX_VULKAN_GetFeatureInstanceExtensionRequirements(&discovery,&n,&p),"NGX instance extensions");
        auto names=extensions(n,p);
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName="!Scale DLSS proof";app.apiVersion=VK_API_VERSION_1_2;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo=&app;ci.enabledExtensionCount=static_cast<uint32_t>(names.size());ci.ppEnabledExtensionNames=names.data();
        vkcheck(vkCreateInstance(&ci,nullptr,&instance),"instance");
        uint32_t count=0;vkcheck(vkEnumeratePhysicalDevices(instance,&count,nullptr),"devices");
        std::vector<VkPhysicalDevice> devices(count);
        if(count)vkcheck(vkEnumeratePhysicalDevices(instance,&count,devices.data()),"device list");
        for(auto d:devices){
            VkPhysicalDeviceProperties info{};vkGetPhysicalDeviceProperties(d,&info);
            if(info.vendorID!=0x10de||info.apiVersion<VK_API_VERSION_1_2)continue;
            uint32_t qn=0;vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,nullptr);
            std::vector<VkQueueFamilyProperties> qs(qn);vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,qs.data());
            for(uint32_t i=0;i<qn;++i)if(qs[i].queueCount&&(qs[i].queueFlags&VK_QUEUE_GRAPHICS_BIT)&&(qs[i].queueFlags&VK_QUEUE_COMPUTE_BIT)){
                physical=d;family=i;std::cout<<"NGX device: "<<info.deviceName<<"\n";break;
            }
            if(physical)break;
        }
        if(!physical)return false;
        n=0;p=nullptr;
        ngxsr::require(NVSDK_NGX_VULKAN_GetFeatureDeviceExtensionRequirements(instance,physical,&discovery,&n,&p),"NGX device extensions");
        names=extensions(n,p);
        VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceFeatures2 supported{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};supported.pNext=&v12;
        vkGetPhysicalDeviceFeatures2(physical,&supported);
        VkPhysicalDeviceFeatures enabled{};
        enabled.shaderStorageImageReadWithoutFormat=supported.features.shaderStorageImageReadWithoutFormat;
        enabled.shaderStorageImageWriteWithoutFormat=supported.features.shaderStorageImageWriteWithoutFormat;
        enabled.shaderStorageImageExtendedFormats=supported.features.shaderStorageImageExtendedFormats;
        VkPhysicalDeviceVulkan12Features requested{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        requested.shaderFloat16=v12.shaderFloat16;requested.shaderInt8=v12.shaderInt8;
        requested.storageBuffer8BitAccess=v12.storageBuffer8BitAccess;
        requested.bufferDeviceAddress=v12.bufferDeviceAddress;
        float priority=1;VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};qc.queueFamilyIndex=family;qc.queueCount=1;qc.pQueuePriorities=&priority;
        VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};dc.pNext=&requested;
        dc.pEnabledFeatures=&enabled;dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&qc;
        dc.enabledExtensionCount=static_cast<uint32_t>(names.size());dc.ppEnabledExtensionNames=names.data();
        vkcheck(vkCreateDevice(physical,&dc,nullptr,&device),"device");vkGetDeviceQueue(device,family,0,&queue);
        VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pc.queueFamilyIndex=family;
        vkcheck(vkCreateCommandPool(device,&pc,nullptr,&pool),"command pool");
        VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ca.commandPool=pool;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ca.commandBufferCount=1;
        vkcheck(vkAllocateCommandBuffers(device,&ca,&cmd),"command buffer");return true;
    }
    uint32_t memory(uint32_t bits,VkMemoryPropertyFlags flags){
        VkPhysicalDeviceMemoryProperties p{};vkGetPhysicalDeviceMemoryProperties(physical,&p);
        for(uint32_t i=0;i<p.memoryTypeCount;++i)if((bits&(1u<<i))&&(p.memoryTypes[i].propertyFlags&flags)==flags)return i;
        throw std::runtime_error("no compatible memory type");
    }
    void allocate(unsigned i,ngxsr::Extent extent,VkFormat format){
        auto& r=images.at(i);auto& x=r.image;x.extent=extent;x.format=format;
        x.range={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};c.imageType=VK_IMAGE_TYPE_2D;c.format=format;
        c.extent={extent.width,extent.height,1};c.mipLevels=1;c.arrayLayers=1;c.samples=VK_SAMPLE_COUNT_1_BIT;
        c.tiling=VK_IMAGE_TILING_OPTIMAL;c.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        c.sharingMode=VK_SHARING_MODE_EXCLUSIVE;c.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties(physical,format,&fp);
        if(!(fp.optimalTilingFeatures&VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT))throw std::runtime_error("storage image format unsupported");
        vkcheck(vkCreateImage(device,&c,nullptr,&x.image),"image");
        VkMemoryRequirements m{};vkGetImageMemoryRequirements(device,x.image,&m);
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=m.size;a.memoryTypeIndex=memory(m.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vkcheck(vkAllocateMemory(device,&a,nullptr,&r.memory),"image memory");
        vkcheck(vkBindImageMemory(device,x.image,r.memory,0),"bind image");
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};v.image=x.image;v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=format;v.subresourceRange=x.range;
        vkcheck(vkCreateImageView(device,&v,nullptr,&x.view),"image view");
    }
    void begin(){
        vkcheck(vkResetCommandPool(device,pool,0),"reset");
        VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};b.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkcheck(vkBeginCommandBuffer(cmd,&b),"begin");
    }
    void submit(){
        vkcheck(vkEndCommandBuffer(cmd),"end");
        VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};s.commandBufferCount=1;s.pCommandBuffers=&cmd;
        vkcheck(vkQueueSubmit(queue,1,&s,VK_NULL_HANDLE),"submit");vkcheck(vkQueueWaitIdle(queue),"wait");
    }
    void transition(const ngxsr::Image& im,VkImageLayout old,VkImageLayout next,VkAccessFlags src,VkAccessFlags dst,VkPipelineStageFlags before,VkPipelineStageFlags after){
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=old;b.newLayout=next;b.srcAccessMask=src;b.dstAccessMask=dst;
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=im.image;b.subresourceRange=im.range;
        vkCmdPipelineBarrier(cmd,before,after,0,0,nullptr,0,nullptr,1,&b);
    }
    void clear(unsigned i,std::array<float,4> color){
        auto& im=images[i].image;
        transition(im,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkClearColorValue c{};std::copy(color.begin(),color.end(),c.float32);
        vkCmdClearColorImage(cmd,im.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&c,1,&im.range);
        transition(im,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }
    void readCenter(){
        auto& im=images[3].image;
        VkBufferCreateInfo c{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};c.size=8;c.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        vkcheck(vkCreateBuffer(device,&c,nullptr,&readback),"readback buffer");
        VkMemoryRequirements m{};vkGetBufferMemoryRequirements(device,readback,&m);
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=m.size;a.memoryTypeIndex=memory(m.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vkcheck(vkAllocateMemory(device,&a,nullptr,&readMemory),"readback memory");vkcheck(vkBindBufferMemory(device,readback,readMemory,0),"readback bind");
        begin();
        transition(im,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageOffset={int(im.extent.width/2),int(im.extent.height/2),0};copy.imageExtent={1,1,1};
        vkCmdCopyImageToBuffer(cmd,im.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,readback,1,&copy);
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&barrier,0,nullptr,0,nullptr);
        submit();
        void* p{};vkcheck(vkMapMemory(device,readMemory,0,8,0,&p),"readback map");uint16_t rgb[4];std::memcpy(rgb,p,8);vkUnmapMemory(device,readMemory);
        auto half=[](uint16_t h){int e=(h>>10)&31;double v=e?std::ldexp(1.+double(h&1023)/1024,e-15):std::ldexp(double(h&1023)/1024,-14);return e==31?NAN:(h&0x8000?-v:v);};
        double r=half(rgb[0]),g=half(rgb[1]),b=half(rgb[2]);
        std::cout<<"NGX output center: "<<r<<", "<<g<<", "<<b<<"\n";
        if(!std::isfinite(r)||!std::isfinite(g)||!std::isfinite(b)||std::abs(r-.25)>.15||std::abs(g-.5)>.15||std::abs(b-.75)>.15)
            throw std::runtime_error("DLSS output did not reconstruct known input");
    }
};
}
int main(int argc,char** argv){
    // A caller-provided project GUID and writable SDK data directory are
    // required; never impersonate a registered game.
    if(argc!=3){std::cerr<<"usage: ngx-proof PROJECT_GUID DATA_DIRECTORY\n";return 2;}
    try{
        auto path=std::filesystem::path(argv[2]).wstring();
        NVSDK_NGX_FeatureDiscoveryInfo discovery{};
        discovery.SDKVersion=NVSDK_NGX_Version_API;discovery.FeatureID=NVSDK_NGX_Feature_SuperSampling;
        discovery.Identifier.IdentifierType=NVSDK_NGX_Application_Identifier_Type_Project_Id;
        discovery.Identifier.v.ProjectDesc={argv[1],NVSDK_NGX_ENGINE_TYPE_CUSTOM,"Scale"};
        discovery.ApplicationDataPath=path.c_str();
        Device d;if(!d.open(discovery)){std::cout<<"SKIP: no suitable NVIDIA Vulkan device\n";return 77;}
        ngxsr::Session session;session.open(d.instance,d.physical,d.device,argv[1],path.c_str());
        ngxsr::Extent output{1280,720};auto input=session.recommended(output,NVSDK_NGX_PerfQuality_Value_MaxQuality);
        d.allocate(0,input,VK_FORMAT_R16G16B16A16_SFLOAT);d.allocate(1,input,VK_FORMAT_R32_SFLOAT);
        d.allocate(2,input,VK_FORMAT_R16G16_SFLOAT);d.allocate(3,output,VK_FORMAT_R16G16B16A16_SFLOAT);
        d.begin();session.create(d.cmd,input,output,NVSDK_NGX_PerfQuality_Value_MaxQuality);d.submit();
        d.begin();d.clear(0,{.25f,.5f,.75f,1});d.clear(1,{.5f,0,0,0});d.clear(2,{0,0,0,0});d.clear(3,{0,0,0,0});d.submit();
        ngxsr::Frame f{d.images[0].image,d.images[1].image,d.images[2].image,d.images[3].image,0,0,16.667f,true};
        d.begin();session.evaluate(d.cmd,f);d.submit();d.readCenter();
        std::cout<<"PASS: actual NVIDIA DLSS evaluation "<<input.width<<"x"<<input.height<<" -> "<<output.width<<"x"<<output.height<<"\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}

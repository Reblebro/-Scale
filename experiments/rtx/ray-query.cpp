// Optional native Vulkan ray query proof; never replaces the OpenGL game.
#include <vulkan/vulkan.h>
#include <array>
#include <vector>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <algorithm>
#include <cstdint>
#include <string>
#include <memory>
#include <cstdlib>
#include "../../src/rt-shadow-bridge.hpp"
void check(VkResult r,const char* what){if(r!=VK_SUCCESS)throw std::runtime_error(std::string(what)+": "+std::to_string(r));}
struct Probe{
    VkInstance instance{};VkDevice dev{};VkPhysicalDevice gpu{};VkQueue queue{};uint32_t family{};
    VkCommandPool pool{};VkCommandBuffer cmd{};
    VkDescriptorSetLayout layout{};VkDescriptorPool descriptors{};VkPipelineLayout pipelineLayout{};
    VkShaderModule shader{};VkPipeline pipeline{};
    PFN_vkCreateAccelerationStructureKHR createAS{};PFN_vkDestroyAccelerationStructureKHR destroyAS{};
    PFN_vkGetAccelerationStructureBuildSizesKHR sizesAS{};PFN_vkCmdBuildAccelerationStructuresKHR buildAS{};
    PFN_vkGetAccelerationStructureDeviceAddressKHR addressAS{};
    struct Buffer{VkBuffer handle{};VkDeviceMemory mem{};VkDeviceAddress address{};};
    std::vector<Buffer> buffers;std::vector<VkAccelerationStructureKHR> structures;
    VkDeviceSize scratchAlignment=1;
    // Retain an exact geometry snapshot and the bound output for repeated
    // frames. The camera constants may change without rebuilding the scene.
    std::vector<float> cachedVertices;
    std::vector<size_t> cachedEnds;
    std::vector<rtbridge::Transform> cachedTransforms;
    struct Block {std::vector<float> vertices;std::vector<Buffer> memory;VkAccelerationStructureKHR as{};bool used{};};
    std::vector<Block> blocks;
    std::string cachedShader;
    Buffer cachedOutput{};
    VkDescriptorSet cachedSet{};
    rtbridge::Stats stats{};
    void submit(){
        check(vkEndCommandBuffer(cmd),"end");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
        check(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE),"submit");
        check(vkQueueWaitIdle(queue),"wait");
    }
    void begin(){
        check(vkResetCommandPool(dev,pool,0),"reset commands");
        VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};info.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cmd,&info),"begin");
    }
    void readMask(Buffer output,std::vector<float>& mask){
        constexpr size_t count=rtbridge::Width*rtbridge::Height*2;
        mask.resize(count);
        void* map{};
        check(vkMapMemory(dev,output.mem,0,VK_WHOLE_SIZE,0,&map),"read mask");
        std::memcpy(mask.data(),static_cast<const char*>(map)+20*sizeof(float),count*sizeof(float));
        vkUnmapMemory(dev,output.mem);
        for(size_t i=0;i<mask.size();i+=2)
            if(!std::isfinite(mask[i])||mask[i]<0||(mask[i+1]!=0.f&&mask[i+1]!=1.f))
                throw std::runtime_error("invalid shadow readback");
    }
    void dispatchCached(const rtbridge::Request& request,std::vector<float>& mask){
        void* map{};
        check(vkMapMemory(dev,cachedOutput.mem,0,VK_WHOLE_SIZE,0,&map),"update camera");
        std::memcpy(map,request.camera.data(),20*sizeof(float));
        vkUnmapMemory(dev,cachedOutput.mem);
        begin();
        // Prior submission completed, but retain an explicit dependency for
        // AS memory and the host-written camera constants.
        barrier(VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipelineLayout,0,1,&cachedSet,0,nullptr);
        vkCmdDispatch(cmd,(rtbridge::Width+7)/8,(rtbridge::Height+7)/8,1);
        barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_HOST_READ_BIT);
        submit();readMask(cachedOutput,mask);++stats.reuses;
    }
    void freeBlock(Block& block){
        if(block.as)destroyAS(dev,block.as,nullptr);
        for(auto b:block.memory){if(b.handle)vkDestroyBuffer(dev,b.handle,nullptr);if(b.mem)vkFreeMemory(dev,b.mem,nullptr);}
        block.as={};block.memory.clear();
    }
    void clearFrame(bool keepPipeline=false){
        if(dev){vkDeviceWaitIdle(dev);
            if(descriptors)vkDestroyDescriptorPool(dev,descriptors,nullptr);
            descriptors={};
            if(!keepPipeline){
                if(pipeline)vkDestroyPipeline(dev,pipeline,nullptr);
                if(shader)vkDestroyShaderModule(dev,shader,nullptr);
                if(pipelineLayout)vkDestroyPipelineLayout(dev,pipelineLayout,nullptr);
                if(layout)vkDestroyDescriptorSetLayout(dev,layout,nullptr);
                pipeline={};shader={};pipelineLayout={};layout={};
            }
            if(pool)vkResetCommandPool(dev,pool,0);
            for(auto it=structures.rbegin();it!=structures.rend();++it)destroyAS(dev,*it,nullptr);
            for(auto b:buffers){if(b.handle)vkDestroyBuffer(dev,b.handle,nullptr);if(b.mem)vkFreeMemory(dev,b.mem,nullptr);}
            structures.clear();buffers.clear();cachedVertices.clear();cachedEnds.clear();cachedTransforms.clear();cachedShader.clear();cachedOutput={};cachedSet={};
        }
    }
    ~Probe(){
        clearFrame();
        if(dev){for(auto& b:blocks)freeBlock(b);blocks.clear();if(pool)vkDestroyCommandPool(dev,pool,nullptr);vkDestroyDevice(dev,nullptr);}
        if(instance)vkDestroyInstance(instance,nullptr);
    }
    bool init(){
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};app.pApplicationName="Scale RT proof";app.apiVersion=VK_API_VERSION_1_2;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ci.pApplicationInfo=&app;
        check(vkCreateInstance(&ci,nullptr,&instance),"instance");
        uint32_t n=0;check(vkEnumeratePhysicalDevices(instance,&n,nullptr),"device count");
        std::vector<VkPhysicalDevice> devices(n);if(n)check(vkEnumeratePhysicalDevices(instance,&n,devices.data()),"devices");
        const std::array<const char*,3> needed={VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,VK_KHR_RAY_QUERY_EXTENSION_NAME,VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME};
        const bool requireNvidia=std::getenv("SCALE_RT_REQUIRE_NVIDIA")!=nullptr;
        for(auto p:devices){
            VkPhysicalDeviceProperties prop{};vkGetPhysicalDeviceProperties(p,&prop);
            if(requireNvidia&&(prop.vendorID!=0x10de||prop.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU))continue;
            if(prop.apiVersion<VK_API_VERSION_1_2)continue;
            uint32_t e=0;check(vkEnumerateDeviceExtensionProperties(p,nullptr,&e,nullptr),"extensions");
            std::vector<VkExtensionProperties> ex(e);if(e)check(vkEnumerateDeviceExtensionProperties(p,nullptr,&e,ex.data()),"extension list");
            if(!std::all_of(needed.begin(),needed.end(),[&](auto name){return std::any_of(ex.begin(),ex.end(),[&](auto x){return std::strcmp(x.extensionName,name)==0;});}))continue;
            VkPhysicalDeviceRayQueryFeaturesKHR ray{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
            VkPhysicalDeviceAccelerationStructureFeaturesKHR accel{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};accel.pNext=&ray;
            VkPhysicalDeviceBufferDeviceAddressFeatures bda{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};bda.pNext=&accel;
            VkPhysicalDeviceFeatures2 f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};f.pNext=&bda;vkGetPhysicalDeviceFeatures2(p,&f);
            if(!ray.rayQuery||!accel.accelerationStructure||!bda.bufferDeviceAddress)continue;
            uint32_t q=0;vkGetPhysicalDeviceQueueFamilyProperties(p,&q,nullptr);std::vector<VkQueueFamilyProperties> qs(q);vkGetPhysicalDeviceQueueFamilyProperties(p,&q,qs.data());
            for(uint32_t i=0;i<q;i++)if(qs[i].queueCount&&(qs[i].queueFlags&VK_QUEUE_COMPUTE_BIT)){
                // Prefer a real discrete NVIDIA device over a software/other ICD.
                if(!gpu||prop.vendorID==0x10de){gpu=p;family=i;}
                break;
            }
            if(gpu==p&&prop.vendorID==0x10de)break;
        }
        if(!gpu)return false;
        VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(gpu,&props);
        std::cout<<"Vulkan ray query device: "<<props.deviceName<<" vendor="<<props.vendorID<<" type="<<props.deviceType<<"\n";
        VkPhysicalDeviceAccelerationStructurePropertiesKHR asProps{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
        VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};p2.pNext=&asProps;vkGetPhysicalDeviceProperties2(gpu,&p2);scratchAlignment=asProps.minAccelerationStructureScratchOffsetAlignment;
        VkPhysicalDeviceRayQueryFeaturesKHR ray{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};ray.rayQuery=VK_TRUE;
        VkPhysicalDeviceAccelerationStructureFeaturesKHR accel{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};accel.pNext=&ray;accel.accelerationStructure=VK_TRUE;
        VkPhysicalDeviceBufferDeviceAddressFeatures bda{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};bda.pNext=&accel;bda.bufferDeviceAddress=VK_TRUE;
        float priority=1;VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};qc.queueFamilyIndex=family;qc.queueCount=1;qc.pQueuePriorities=&priority;
        VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};dc.pNext=&bda;dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&qc;dc.enabledExtensionCount=needed.size();dc.ppEnabledExtensionNames=needed.data();
        check(vkCreateDevice(gpu,&dc,nullptr,&dev),"ray device");vkGetDeviceQueue(dev,family,0,&queue);
#define LOAD(field,type,name) field=reinterpret_cast<type>(vkGetDeviceProcAddr(dev,name));if(!field)throw std::runtime_error(name)
        LOAD(createAS,PFN_vkCreateAccelerationStructureKHR,"vkCreateAccelerationStructureKHR");
        LOAD(destroyAS,PFN_vkDestroyAccelerationStructureKHR,"vkDestroyAccelerationStructureKHR");
        LOAD(sizesAS,PFN_vkGetAccelerationStructureBuildSizesKHR,"vkGetAccelerationStructureBuildSizesKHR");
        LOAD(buildAS,PFN_vkCmdBuildAccelerationStructuresKHR,"vkCmdBuildAccelerationStructuresKHR");
        LOAD(addressAS,PFN_vkGetAccelerationStructureDeviceAddressKHR,"vkGetAccelerationStructureDeviceAddressKHR");
#undef LOAD
        VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pc.queueFamilyIndex=family;check(vkCreateCommandPool(dev,&pc,nullptr,&pool),"command pool");
        VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ca.commandPool=pool;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ca.commandBufferCount=1;check(vkAllocateCommandBuffers(dev,&ca,&cmd),"command buffer");
        return true;
    }
    Buffer buffer(VkDeviceSize bytes,VkBufferUsageFlags usage,VkMemoryPropertyFlags required,const void* data=nullptr){
        buffers.emplace_back();auto& b=buffers.back();
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=bytes;bi.usage=usage;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateBuffer(dev,&bi,nullptr,&b.handle),"buffer");
        VkMemoryRequirements mr{};vkGetBufferMemoryRequirements(dev,b.handle,&mr);
        VkPhysicalDeviceMemoryProperties mp{};vkGetPhysicalDeviceMemoryProperties(gpu,&mp);
        uint32_t type=mp.memoryTypeCount;for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((mr.memoryTypeBits&(1u<<i))&&(mp.memoryTypes[i].propertyFlags&required)==required){type=i;break;}
        if(type==mp.memoryTypeCount)throw std::runtime_error("no required memory type");
        VkMemoryAllocateFlagsInfo flags{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};flags.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ai.allocationSize=mr.size;ai.memoryTypeIndex=type;if(usage&VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)ai.pNext=&flags;
        check(vkAllocateMemory(dev,&ai,nullptr,&b.mem),"memory");check(vkBindBufferMemory(dev,b.handle,b.mem,0),"bind");
        if(data){void* map{};check(vkMapMemory(dev,b.mem,0,bytes,0,&map),"map");std::memcpy(map,data,size_t(bytes));vkUnmapMemory(dev,b.mem);}
        if(usage&VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT){VkBufferDeviceAddressInfo info{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};info.buffer=b.handle;b.address=vkGetBufferDeviceAddress(dev,&info);if(!b.address)throw std::runtime_error("zero buffer address");}
        return b;
    }
    void barrier(VkPipelineStageFlags src,VkAccessFlags write,VkPipelineStageFlags dst,VkAccessFlags read){
        VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};b.srcAccessMask=write;b.dstAccessMask=read;vkCmdPipelineBarrier(cmd,src,dst,0,1,&b,0,nullptr,0,nullptr);
    }
    VkAccelerationStructureKHR build(VkAccelerationStructureTypeKHR type,const VkAccelerationStructureGeometryKHR& geom,uint32_t count=1){
        VkAccelerationStructureBuildGeometryInfoKHR info{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
        info.type=type;info.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;info.mode=VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;info.geometryCount=1;info.pGeometries=&geom;
        VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        sizesAS(dev,VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,&info,&count,&sizes);
        auto backing=buffer(sizes.accelerationStructureSize,VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};ci.buffer=backing.handle;ci.size=sizes.accelerationStructureSize;ci.type=type;
        VkAccelerationStructureKHR as{};check(createAS(dev,&ci,nullptr,&as),"create AS");structures.push_back(as);
        auto scratch=buffer(sizes.buildScratchSize+scratchAlignment,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        info.dstAccelerationStructure=as;info.scratchData.deviceAddress=(scratch.address+scratchAlignment-1)&~(scratchAlignment-1);
        VkAccelerationStructureBuildRangeInfoKHR range{};range.primitiveCount=count;const VkAccelerationStructureBuildRangeInfoKHR* ranges[]={&range};buildAS(cmd,1,&info,ranges);
        return as;
    }
    VkAccelerationStructureKHR makeBlock(const float* vertices,size_t count,bool cache){
        constexpr auto host=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        constexpr auto input=VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        if(cache){
            for(auto& b:blocks)if(b.vertices.size()==count&&std::equal(b.vertices.begin(),b.vertices.end(),vertices)){
                b.used=true;++stats.blockReuses;return b.as;
            }
        }
        // Vertex, AS backing and scratch remain owned by the frame until
        // successfully transferred into a cache record.
        const size_t first=buffers.size();
        auto vertex=buffer(count*sizeof(float),input,host,vertices);
        VkAccelerationStructureGeometryKHR geom{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
        geom.geometryType=VK_GEOMETRY_TYPE_TRIANGLES_KHR;geom.flags=VK_GEOMETRY_OPAQUE_BIT_KHR;
        auto& tr=geom.geometry.triangles;tr.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
        tr.vertexFormat=VK_FORMAT_R32G32B32_SFLOAT;tr.vertexData.deviceAddress=vertex.address;tr.vertexStride=12;
        tr.maxVertex=static_cast<uint32_t>(count/3-1);tr.indexType=VK_INDEX_TYPE_NONE_KHR;
        auto as=build(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,geom,static_cast<uint32_t>(count/9));
        if(cache){
            Block block;block.vertices.assign(vertices,vertices+count);
            block.memory.assign(buffers.begin()+first,buffers.end());block.as=as;block.used=true;
            blocks.push_back(std::move(block));buffers.resize(first);structures.pop_back();++stats.blockBuilds;
        }
        return as;
    }
    void execute(const char* path,const char* imagePath=nullptr,const rtbridge::Request* request=nullptr,std::vector<float>* mask=nullptr){
        if(request&&cachedSet&&cachedShader==path&&cachedVertices==request->vertices&&cachedEnds==request->ends&&cachedTransforms==request->transforms){
            dispatchCached(*request,*mask);return;
        }
        if(cachedSet)clearFrame(cachedShader==path);
        constexpr auto host=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        constexpr auto input=VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        const float triangle[]={-1,-1,0,1,-1,0,0,1,0};
        // Two ground triangles and two wall triangles, shared by primary and shadow queries.
        const float scene[]={-12,0,-2,12,0,-2,12,0,15, -12,0,-2,12,0,15,-12,0,15,
            -.8f,0,4,.8f,0,4,.8f,2,4, -.8f,0,4,.8f,2,4,-.8f,2,4};
        begin();
        for(auto& block:blocks)block.used=false;
        std::vector<VkAccelerationStructureInstanceKHR> instances;
        auto add=[&](const float* vertices,size_t count,const rtbridge::Transform& transform=rtbridge::Identity){
            auto blas=makeBlock(vertices,count,request!=nullptr);
            VkAccelerationStructureDeviceAddressInfoKHR ai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};ai.accelerationStructure=blas;
            VkAccelerationStructureInstanceKHR inst{};
            std::memcpy(inst.transform.matrix,transform.data(),12*sizeof(float));
            inst.mask=0xff;inst.instanceCustomIndex=static_cast<uint32_t>(instances.size());
            inst.flags=VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
            inst.accelerationStructureReference=addressAS(dev,&ai);instances.push_back(inst);
        };
        if(request){
            size_t start=0;
            if(request->ends.empty())add(request->vertices.data(),request->vertices.size());
            else for(size_t i=0;i<request->ends.size();++i){
                const size_t end=request->ends[i];
                add(request->vertices.data()+start,end-start,request->transforms.empty()?rtbridge::Identity:request->transforms[i]);start=end;
            }
        }else add(imagePath?scene:triangle,imagePath?sizeof(scene)/sizeof(float):sizeof(triangle)/sizeof(float));
        // All new BLAS writes (and prior retained BLAS writes) are available
        // before the top-level structure reads them.
        barrier(VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
        auto instanceData=buffer(instances.size()*sizeof(instances[0]),input,host,instances.data());
        VkAccelerationStructureGeometryKHR ig{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};ig.geometryType=VK_GEOMETRY_TYPE_INSTANCES_KHR;ig.geometry.instances.sType=VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;ig.geometry.instances.data.deviceAddress=instanceData.address;
        auto tlas=build(VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,ig,static_cast<uint32_t>(instances.size()));
        barrier(VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
        const uint32_t width=request?rtbridge::Width:320,height=request?rtbridge::Height:180;
        std::vector<uint32_t> result(request?20+width*height*2:(imagePath?width*height:2),0xdeadbeefu);
        if(request)std::memcpy(result.data(),request->camera.data(),20*sizeof(float));
        const VkDeviceSize outputBytes=result.size()*sizeof(uint32_t);
        auto output=buffer(outputBytes,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,host,result.data());
        VkDescriptorSetLayoutBinding bindings[2]={{0,VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
        VkDescriptorSetLayoutCreateInfo lc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};lc.bindingCount=2;lc.pBindings=bindings;if(!layout)check(vkCreateDescriptorSetLayout(dev,&lc,nullptr,&layout),"layout");
        VkDescriptorPoolSize counts[2]={{VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};dp.maxSets=1;dp.poolSizeCount=2;dp.pPoolSizes=counts;check(vkCreateDescriptorPool(dev,&dp,nullptr,&descriptors),"pool");
        VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};da.descriptorPool=descriptors;da.descriptorSetCount=1;da.pSetLayouts=&layout;VkDescriptorSet set{};check(vkAllocateDescriptorSets(dev,&da,&set),"set");
        VkWriteDescriptorSetAccelerationStructureKHR aw{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};aw.accelerationStructureCount=1;aw.pAccelerationStructures=&tlas;
        VkDescriptorBufferInfo db{output.handle,0,outputBytes};
        VkWriteDescriptorSet writes[2]{};for(uint32_t i=0;i<2;i++){writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[i].dstSet=set;writes[i].dstBinding=i;writes[i].descriptorCount=1;}writes[0].descriptorType=VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;writes[0].pNext=&aw;writes[1].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;writes[1].pBufferInfo=&db;vkUpdateDescriptorSets(dev,2,writes,0,nullptr);
        if(!pipeline){
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&layout;check(vkCreatePipelineLayout(dev,&pl,nullptr,&pipelineLayout),"pipeline layout");
        std::ifstream file(path,std::ios::binary|std::ios::ate);if(!file)throw std::runtime_error("shader file missing");auto bytes=file.tellg();if(bytes<=0||bytes>1024*1024||bytes%4)throw std::runtime_error("bad shader size");
        std::vector<uint32_t> words(size_t(bytes)/4);file.seekg(0);if(!file.read(reinterpret_cast<char*>(words.data()),bytes))throw std::runtime_error("shader read");
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};sm.codeSize=size_t(bytes);sm.pCode=words.data();check(vkCreateShaderModule(dev,&sm,nullptr,&shader),"shader");
        VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cp.layout=pipelineLayout;cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=shader;cp.stage.pName="main";check(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline),"compute pipeline");
        ++stats.pipelineBuilds;
        }
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipelineLayout,0,1,&set,0,nullptr);vkCmdDispatch(cmd,(imagePath||request)?(width+7)/8:1,(imagePath||request)?(height+7)/8:1,1);
        barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_HOST_READ_BIT);
        submit();
        if(request){
            readMask(output,*mask);
            // Old TLAS was destroyed before recording. Queue completion
            // guarantees unused BLAS can be released safely now.
            for(auto& b:blocks)if(!b.used)freeBlock(b);
            std::erase_if(blocks,[](const Block& b){return !b.used;});
            // A BLAS only needs its backing allocation after build completes.
            for(auto& b:blocks)if(b.memory.size()==3){
                for(size_t idx:{size_t(0),size_t(2)}){
                    auto x=b.memory[idx];vkDestroyBuffer(dev,x.handle,nullptr);vkFreeMemory(dev,x.mem,nullptr);
                }
                b.memory={b.memory[1]};
            }
            cachedVertices=request->vertices;cachedEnds=request->ends;cachedTransforms=request->transforms;cachedShader=path;cachedOutput=output;cachedSet=set;++stats.builds;
            return;
        }
        void* map{};check(vkMapMemory(dev,output.mem,0,outputBytes,0,&map),"readback");std::memcpy(result.data(),map,size_t(outputBytes));vkUnmapMemory(dev,output.mem);
        if(!imagePath){
            if(result[0]!=1||result[1]!=0)throw std::runtime_error("ray hit/miss oracle mismatch");
            std::cout<<"PASS: native Vulkan BLAS/TLAS ray query GPU/ICD dispatch hit=1 miss=0 (not gameplay RTX)\n";
            return;
        }
        const auto count=[&](uint32_t c){return std::count(result.begin(),result.end(),c);};
        auto sky=count(0x799dc9u),lit=count(0x75a645u),shadow=count(0x283818u),wall=count(0xb99b81u);
        if(sky==0||lit==0||shadow==0||wall==0||sky+lit+shadow+wall!=result.size())
            throw std::runtime_error("ray image lacks expected primary/shadow categories");
        std::ofstream ppm(imagePath,std::ios::binary);ppm<<"P6\n"<<width<<" "<<height<<"\n255\n";
        for(uint32_t color:result){const unsigned char bytes[]={static_cast<unsigned char>(color>>16),static_cast<unsigned char>(color>>8),static_cast<unsigned char>(color)};ppm.write(reinterpret_cast<const char*>(bytes),3);}
        if(!ppm)throw std::runtime_error("image write failed");
        std::cout<<"PASS: native ray image sky="<<sky<<" lit="<<lit<<" shadow="<<shadow<<" wall="<<wall<<"\n";
    }
};
namespace rtbridge {
bool shadows(const Request& request,const char* path,std::vector<float>& result,std::string& error,Stats* stats){
    if(!valid(request)||!path||!*path){error="invalid ray frame";return false;}
    // Render-thread only. Identical geometry reuses the complete GPU scene;
    // changed geometry invalidates it before recording a new submission.
    static std::unique_ptr<Probe> device;
    try{
        if(!device){auto candidate=std::make_unique<Probe>();if(!candidate->init()){error="no ray-query Vulkan device";return false;}device=std::move(candidate);}
        device->execute(path,nullptr,&request,&result);
        if(stats)*stats=device->stats;
        return true;
    }catch(const std::exception& e){error=e.what();device.reset();result.clear();return false;}
}
}
#ifndef SCALE_RT_LIBRARY
int main(int argc,char** argv){
    if(argc!=2&&argc!=3){std::cerr<<"usage: scale-ray-proof shader.spv [ray-image.ppm]\n";return 2;}
    try{Probe p;if(!p.init()){std::cout<<"SKIP: no Vulkan 1.2 device with acceleration structure, ray query and buffer address features\n";return 77;}p.execute(argv[1],argc==3?argv[2]:nullptr);return 0;}
    catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}

#endif

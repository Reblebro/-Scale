#include "../src/vulkan-capabilities.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>
using graphicsbackend::vkprobe::Extension;
using graphicsbackend::vkprobe::assess;
static Extension ext(const char* name){
    Extension e{};
    std::strncpy(e.name,name,sizeof(e.name)-1);
    return e;
}
int main(){
    std::vector<Extension> none;
    auto empty=assess(none,false);
    assert(!empty.nativeRasterPrerequisites && !empty.rayExtensionCandidate);
    std::vector<Extension> sw={ext("VK_KHR_swapchain")};
    assert(!assess(sw,false).nativeRasterPrerequisites);
    assert(assess(sw,true).nativeRasterPrerequisites);
    std::vector<Extension> ray={ext("VK_KHR_swapchain"),ext("VK_KHR_ray_query")};
    assert(!assess(ray,true).rayExtensionCandidate);
    ray.push_back(ext("VK_KHR_acceleration_structure"));
    const auto candidate=assess(ray,true);
    assert(candidate.nativeRasterPrerequisites && candidate.rayExtensionCandidate);
    assert(candidate.rayQuery && !candidate.rayPipeline);
    ray.push_back(ext("VK_KHR_dynamic_rendering"));
    assert(assess(ray,true).dynamicRendering);
    std::cout<<"PASS: Vulkan queue/swapchain and RTX-extension prerequisite classification\n";
}

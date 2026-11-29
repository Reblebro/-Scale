#include "../src/ngx-vulkan-sr.hpp"
// Compile the real calls against the pinned SDK; do not link or run a fake NGX.
void compile_contract(VkInstance i,VkPhysicalDevice p,VkDevice d,VkCommandBuffer c,const ngxsr::Frame& f){
    ngxsr::Session s;
    s.open(i,p,d,"00000000-0000-4000-8000-000000000000",L".");
    auto optimal=s.recommended({1920,1080},NVSDK_NGX_PerfQuality_Value_MaxQuality);
    s.create(c,optimal,{1920,1080},NVSDK_NGX_PerfQuality_Value_MaxQuality);
    s.evaluate(c,f);
    s.invalidateHistory();
    s.close();
}

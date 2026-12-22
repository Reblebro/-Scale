// Linux-only fault injection; no driver/library changes.
// c++ -std=c++20 -O1 -Isrc tests/renderer-allocation-regression.cpp src/render.cpp -Wl,--wrap=SDL_GL_GetProcAddress -Wl,-l:libSDL2-2.0.so.0 -o /tmp/alloc-check
// LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a /tmp/alloc-check
#include "render.hpp"
#include "platform.hpp"
#include <cstring>
#include <iostream>
#include <stdexcept>
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
extern "C" void* __real_SDL_GL_GetProcAddress(const char*);
namespace {
bool failDepth=false,failMs=false;
int msRequests=0, depthRequests=0;
using Tex = void(*)(unsigned,int,int,int,int,int,unsigned,unsigned,const void*);
using Ms = void(*)(unsigned,int,unsigned,int,int);
Tex texStorage=nullptr;
Ms msStorage=nullptr;
void tex(unsigned target,int lod,int internal,int w,int h,int border,unsigned format,unsigned type,const void* data){
    if(format==0x1902u){++depthRequests;if(failDepth)w=-1;}
    texStorage(target,lod,internal,w,h,border,format,type,data);
}
void ms(unsigned target,int samples,unsigned internal,int w,int h){
    ++msRequests;
    msStorage(target,samples,internal,failMs?-1:w,h);
}
}
extern "C" void* __wrap_SDL_GL_GetProcAddress(const char* name){
    auto* p=__real_SDL_GL_GetProcAddress(name);
    if(p&&std::strcmp(name,"glTexImage2D")==0){texStorage=reinterpret_cast<Tex>(p);return reinterpret_cast<void*>(&tex);}
    if(p&&std::strcmp(name,"glRenderbufferStorageMultisample")==0){msStorage=reinterpret_cast<Ms>(p);return reinterpret_cast<void*>(&ms);}
    return p;
}
int main(){
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=320,h=180;
    auto* win=SDL_CreateWindow("allocation retry test",0,0,w,h,platform::OpenGL|platform::Hidden);
    require(win,SDL_GetError()); auto ctx=SDL_GL_CreateContext(win);require(ctx,SDL_GetError());
    {
        Renderer r("assets"); auto& g=r.graphics();g.preset(0);g.aa=2;g.resolution=100;
        View v;
        auto frame=[&]{r.start(v,w,h);r.finishHud();r.settle();};
        frame();
        require(r.activeSamples()>1,"software context needs MSAA for this test");
        failDepth=true;g.resolution=125;frame();
        require(r.postprocessingUnavailable()&&r.effectiveRenderScale()==100&&r.renderScale()==125&&
                r.internalRenderWidth()==w&&r.internalRenderHeight()==h,
                "direct fallback reports requested scale instead of actual scale");
        const int latched=depthRequests;frame();
        require(depthRequests==latched&&r.effectiveRenderScale()==100,"failed scene config was not latched");
        // A resize can replace a color attachment while depth fails, which
        // leaves the old size metadata pointing at two different textures.
        failDepth=false;g.resolution=100;frame();
        require(depthRequests>latched&&!r.postprocessingUnavailable(),"failed resize poisoned the old scene size");

        failMs=true;g.resolution=150;frame();
        require(r.activeSamples()==1&&r.internalRenderWidth()==w*150/100&&r.internalRenderHeight()==h*150/100,
                "failed MSAA did not preserve supersampled scene target");
        const int failedRequests=msRequests;frame();
        require(msRequests==failedRequests,"failed MSAA config was not latched");
        failMs=false;g.bloom=g.bloom?0:1;frame();
        require(msRequests>failedRequests&&r.activeSamples()>1,"MSAA retry reused a target with stale size");
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
    std::cout<<"PASS: truthful direct fallback, scene target rebuild after failed resize, and fresh MSAA storage on retry\n";
}

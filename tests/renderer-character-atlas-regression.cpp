// Linux renderer fault injection; function interception is local to this test.
// c++ -std=c++20 -O1 -Isrc tests/renderer-character-atlas-regression.cpp src/render.cpp -Wl,--wrap=SDL_GL_GetProcAddress -Wl,-l:libSDL2-2.0.so.0 -o /tmp/atlas-check
// LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a /tmp/atlas-check
#include "render.hpp"
#include "platform.hpp"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
extern "C" void* __real_SDL_GL_GetProcAddress(const char*);
namespace {
using Get = void(*)(unsigned,int*);
using Tex = void(*)(unsigned,int,int,int,int,int,unsigned,unsigned,const void*);
Get getReal=nullptr;
Tex texReal=nullptr;
int rejectedUploads=0;
std::vector<int> attempts;
void get(unsigned name,int* value){
    getReal(name,value);
    if(name==0x0d33u)*value=std::min(*value,1024);
}
void tex(unsigned target,int lod,int internal,int w,int h,int border,unsigned format,unsigned type,const void* data){
    if(internal==0x8229&&w==h&&w>=512){
        attempts.push_back(w);
        if(rejectedUploads){--rejectedUploads;w=-1;}
    }
    texReal(target,lod,internal,w,h,border,format,type,data);
}
void require(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
}
extern "C" void* __wrap_SDL_GL_GetProcAddress(const char* name){
    auto* p=__real_SDL_GL_GetProcAddress(name);
    if(p&&std::strcmp(name,"glGetIntegerv")==0){getReal=reinterpret_cast<Get>(p);return reinterpret_cast<void*>(&get);}
    if(p&&std::strcmp(name,"glTexImage2D")==0){texReal=reinterpret_cast<Tex>(p);return reinterpret_cast<void*>(&tex);}
    return p;
}
int main(){
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* win=SDL_CreateWindow("character atlas test",0,0,120,80,platform::OpenGL|platform::Hidden);
    require(win,SDL_GetError()); auto ctx=SDL_GL_CreateContext(win);require(ctx,SDL_GetError());
    using Active=void(*)(unsigned);using Level=void(*)(unsigned,int,unsigned,int*);
    auto active=reinterpret_cast<Active>(__real_SDL_GL_GetProcAddress("glActiveTexture"));
    auto level=reinterpret_cast<Level>(__real_SDL_GL_GetProcAddress("glGetTexLevelParameteriv"));
    require(active&&level,"OpenGL utilities unavailable");
    auto boundSize=[&]{
        active(0x84c2);int width=0;level(0xde1,0,0x1000,&width);active(0x84c0);return width;
    };
    for(int failures=0;failures<=2;++failures){
        Renderer r("assets");
        rejectedUploads=failures;attempts.clear();
        View view;
        r.start(view,120,80);require(boundSize()==256,"baseline fallback texture unavailable");
        r.setNorthTexture();
        require(attempts== (failures?std::vector<int>{1024,512}:std::vector<int>{1024}),
                "uploads did not honor cap and bounded fallback size");
        const int expected=failures==0?1024:failures==1?512:256;
        require(boundSize()==expected,"wrong texture after optional atlas upload");
        r.finishHud();r.start(view,120,80);
        require(boundSize()==expected,"fallback did not survive next frame");
        const auto previous=attempts;r.setNorthTexture();
        require(previous==attempts,"returning to the character rebuilt the atlas unnecessarily");
        r.finishHud();
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
    std::cout<<"PASS: character atlas honors advertised caps, retries at a smaller size, and preserves its working sampler after failure\n";
}

// Linux-only GL symbol interception in isolated SDL contexts.
// c++ -std=c++20 -O1 -Isrc tests/renderer-ownership-regression.cpp src/render.cpp -Wl,--wrap=SDL_GL_GetProcAddress -Wl,-l:libSDL2-2.0.so.0 -o /tmp/ownership-check
// LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a /tmp/ownership-check
#include "render.hpp"
#include "platform.hpp"
#include "world.hpp"
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <type_traits>
#include <utility>
static_assert(!std::is_copy_constructible_v<Renderer> && !std::is_copy_assignable_v<Renderer>,
              "unique context GPU handles cannot be copied");
extern "C" int SDL_GL_MakeCurrent(SDL_Window*,SDL_GLContext);
extern "C" void* __real_SDL_GL_GetProcAddress(const char*);
namespace {
using Location=int(*)(unsigned,const char*);
Location realLocation=nullptr;
unsigned lastHudProgram=0;
int hudLookups=0;
int location(unsigned program,const char* name){
    if(std::strcmp(name,"size")==0){++hudLookups;lastHudProgram=program;}
    return realLocation(program,name);
}
void require(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
}
extern "C" void* __wrap_SDL_GL_GetProcAddress(const char* name){
    auto* p=__real_SDL_GL_GetProcAddress(name);
    if(p&&std::strcmp(name,"glGetUniformLocation")==0){
        realLocation=reinterpret_cast<Location>(p);return reinterpret_cast<void*>(&location);
    }
    return p;
}
int main(){
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* win=SDL_CreateWindow("separate renderer contexts",0,0,160,90,platform::OpenGL|platform::Hidden);
    require(win,SDL_GetError());
    const auto first=SDL_GL_CreateContext(win);require(first,SDL_GetError());
    auto error=reinterpret_cast<unsigned(*)()>(__real_SDL_GL_GetProcAddress("glGetError"));
    require(error,"OpenGL errors unavailable");
    {
        Renderer renderer("assets");
        renderer.start(View{},160,90);renderer.finishHud();
        const int initial=hudLookups;
        const auto firstProgram=lastHudProgram;
        require(initial>0,"constructor did not reach HUD warm-up");
        {
            const auto second=SDL_GL_CreateContext(win);require(second,SDL_GetError());
            {
                Renderer another("assets");
                another.start(View{},160,90);another.finishHud();
                require(lastHudProgram==firstProgram,"Mesa fixture did not recreate equal program ids across contexts");
                require(hudLookups>initial,"other OpenGL context reused a prior renderer's shader locations");
                require(error()==0,"second context produced an OpenGL error");
            }
            SDL_GL_DeleteContext(second);
        }
        require(SDL_GL_MakeCurrent(win,first)==0,SDL_GetError());
        Geometry box;box.box({-.1,-.1,3},{.1,.1,3.5},Stone);
        Mesh source;source.upload(box);source.terrainSurface=source.twoSidedLeaf=true;
        Mesh destination(std::move(source));
        require(destination.vertices>0&&destination.vao&&destination.terrainSurface&&destination.twoSidedLeaf,
                "mesh constructor lost ownership");
        require(!source.vertices&&!source.vao&&!source.localSphere.valid&&!source.terrainSurface&&!source.twoSidedLeaf,
                "moved-from mesh constructor still advertises drawable geometry");
        Mesh final;final.upload(box);final=std::move(destination);
        require(!destination.vertices&&!destination.vao&&!destination.localSphere.valid,"move assignment left stale geometry");
        renderer.start(View{},160,90);
        renderer.draw(source);renderer.draw(destination);renderer.draw(final);
        renderer.finishHud();renderer.settle();
        require(error()==0,"moving and drawing meshes caused invalid GL state");
    }
    SDL_GL_DeleteContext(first);SDL_DestroyWindow(win);SDL_Quit();
    std::cout<<"PASS: separate context shader lookups, unique Renderer ownership, and inert moved-from meshes\n";
}

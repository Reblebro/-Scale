// Linux-only GL call-count instrumentation (no game/driver changes).
// c++ -std=c++20 -O1 -Isrc tests/renderer-post-steady-regression.cpp src/render.cpp -Wl,--wrap=SDL_GL_GetProcAddress -Wl,-l:libSDL2-2.0.so.0 -o /tmp/post-check
// LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a /tmp/post-check /tmp/post-evidence
#include "render.hpp"
#include "platform.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
extern "C" void* __real_SDL_GL_GetProcAddress(const char*);
namespace {
using OneI=void(*)(int,int);
using OneF=void(*)(int,float);
using TwoF=void(*)(int,float,float);
OneI realOneI=nullptr; OneF realOneF=nullptr; TwoF realTwoF=nullptr;
int updates=0;
void oneI(int loc,int x){++updates;realOneI(loc,x);}
void oneF(int loc,float x){++updates;realOneF(loc,x);}
void twoF(int loc,float x,float y){++updates;realTwoF(loc,x,y);}
void require(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
}
extern "C" void* __wrap_SDL_GL_GetProcAddress(const char* name){
    auto* p=__real_SDL_GL_GetProcAddress(name);
    if(p&&std::strcmp(name,"glUniform1i")==0){realOneI=reinterpret_cast<OneI>(p);return reinterpret_cast<void*>(&oneI);}
    if(p&&std::strcmp(name,"glUniform1f")==0){realOneF=reinterpret_cast<OneF>(p);return reinterpret_cast<void*>(&oneF);}
    if(p&&std::strcmp(name,"glUniform2f")==0){realTwoF=reinterpret_cast<TwoF>(p);return reinterpret_cast<void*>(&twoF);}
    return p;
}
int main(int argc,char** argv){
    require(argc==2,"pass a temporary evidence directory");
    const std::filesystem::path out=argv[1];std::filesystem::create_directories(out);
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=320,h=180;
    auto* win=SDL_CreateWindow("steady composition",0,0,w,h,platform::OpenGL|platform::Hidden);require(win,SDL_GetError());
    auto ctx=SDL_GL_CreateContext(win);require(ctx,SDL_GetError());
    using Get=void(*)(unsigned,int*);
    auto get=reinterpret_cast<Get>(__real_SDL_GL_GetProcAddress("glGetIntegerv"));require(get,"no glGetIntegerv");
    {
        Renderer r("assets");
        auto& g=r.graphics();g=GraphicsOptions{};g.aa=0; // explicitly exercise direct path, not Standard FXAA
        View v;v.sky={.13f,.45f,.67f};
        auto start=[&](int ww=320,int hh=180){
            r.start(v,ww,hh);
            r.rect(18,22,36,42,{.7f,.4f,.3f});
            r.text(40,72,"NOTICE",{1,1,1});
        };
        auto complete=[&](const char* name){
            r.finishHud();r.settle();
            r.screenshot(out/name);std::ifstream f(out/name,std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(f),{});
        };
        start();const auto simple=complete("direct.ppm");
        g.occlusion=4;g.aoPower=0;g.bloom=3;g.bloomPower=0;
        start();int fbo=-1;get(0x8ca6,&fbo);
        require(fbo==0,"zero-power effects still render through an offscreen target");
        require(simple==complete("zero-power.ppm"),"skipping zero-power effects changed pixels");
        g.resolution=75;start();const auto scaled=complete("scaled-first.ppm");
        require(scaled!=simple || r.effectiveRenderScale()==75,"new render scale was ignored");
        updates=0;start();require(scaled==complete("scaled-repeat.ppm"),"cached uniform output changed pixels");
        require(updates==0,"steady post and HUD still upload uniforms");
        for(int i=0;i<12;++i){v.effectTime+=1./60;start();r.finishHud();}
        require(updates==0,"unused frame-phase uniform keeps triggering driver calls");

        g.saturation=4;
        updates=0;start();auto grade=complete("grade.ppm");
        require(updates>0&&grade!=scaled,"changed option did not reconfigure post uniforms");
        g.grain=3;start();auto frame=complete("grain-first.ppm");
        v.effectTime+=.071;updates=0;start();auto later=complete("grain-later.ppm");
        require(updates==1&&frame!=later,"grain did not update its single animated phase uniform");
        g.grain=0;g.saturation=2;start();require(complete("return.ppm")==scaled,"leaving effects did not restore neutral pixels");
        g.resolution=100;
        updates=0;start(301,159);r.finishHud();
        require(updates==1,"direct HUD resize did not refresh exactly one size uniform");
        updates=0;start(301,159);r.finishHud();
        require(updates==0,"direct HUD kept reuploading its size");
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
    std::cout<<"PASS: steady post/HUD zero uniform updates; grain updates one; option and size refresh; pixel-identical zero-power effects\n";
}

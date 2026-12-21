// c++ -std=c++20 -O1 -Isrc tests/renderer-hud-regression.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/hud-check
// xvfb-run -a /tmp/hud-check /tmp/hud-evidence
#include "render.hpp"
#include "platform.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
namespace fs=std::filesystem;
void require(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
int main(int argc,char** argv){
    require(argc==2,"pass a directory for temporary captures");
    const fs::path out=argv[1];fs::create_directories(out);
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=317,h=160;
    auto* win=SDL_CreateWindow("HUD regression",0,0,w,h,platform::OpenGL|platform::Hidden);require(win,SDL_GetError());
    const auto ctx=SDL_GL_CreateContext(win);require(ctx,SDL_GetError());
#ifdef _WIN32
#define GL_CALL __stdcall
#else
#define GL_CALL
#endif
    auto get=reinterpret_cast<void(GL_CALL *)(unsigned,int*)>(SDL_GL_GetProcAddress("glGetIntegerv"));
    auto store=reinterpret_cast<void(GL_CALL *)(unsigned,int)>(SDL_GL_GetProcAddress("glPixelStorei"));
    auto read=reinterpret_cast<void(GL_CALL *)(int,int,int,int,unsigned,unsigned,void*)>(SDL_GL_GetProcAddress("glReadPixels"));
    auto setDepth=reinterpret_cast<void(GL_CALL *)(double)>(SDL_GL_GetProcAddress("glClearDepth"));
    require(get&&store&&read&&setDepth,"OpenGL utilities unavailable");
    {
        Renderer r("assets"); auto& g=r.graphics();g.preset(0);
        g.aa=g.bloom=g.occlusion=g.hdr=g.sharpen=g.grain=g.vignette=g.depthOfField=g.deband=g.toneCurve=0;
        g.contrast=g.gamma=g.saturation=g.temperature=2;g.resolution=100;
        View v;v.sky={.1f,.2f,.3f};
        auto frame=[&](const char* name,std::string_view text,bool cull){
            r.start(v,w,h);r.faceCulling(cull);
            r.rect(12,12,280,132,{.84f,.15f,.03f});
            r.text(20,25,text,{1,1,1});r.title(26,70,text,{1,1,1});
            r.finishHud();r.settle();r.screenshot(out/name);
            std::ifstream f(out/name,std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(f),{});
        };
        require(r.textWidth("it’s here")==r.textWidth("it's here"),"UTF-8 width doesn't match rendered ASCII");
        require(r.textWidth("A🌊B")==r.textWidth("A?B"),"one unsupported symbol must substitute exactly once");
        auto ordinary=frame("ascii.ppm","it's here",false);
        require(ordinary==frame("typographic.ppm","it’s here",false),"curly apostrophe did not render as ASCII");
        require(ordinary==frame("cull.ppm","it's here",true),"world culling affected HUD pixels");
        r.translucent(true);setDepth(.25);r.start(v,w,h);
        float depth=0;read(2,2,1,1,0x1902,0x1406,&depth);
        require(depth>.23f&&depth<.27f,"previous translucent pass prevented next frame depth clear");
        setDepth(1);r.finishHud();
        // A non-default row length/skip must neither alter PPM bytes nor leak
        // back the temporary settings used to pack its odd-width RGB rows.
        r.start(v,w,h);r.rect(8,8,280,132,{.5f,.8f,.2f});r.finishHud();
        r.screenshot(out/"default-pack.ppm");
        constexpr std::array<unsigned,4> keys{0x0d05,0x0d02,0x0d03,0x0d04};
        constexpr std::array<int,4> values{8,w+13,2,1};
        for(std::size_t i=0;i<keys.size();++i)store(keys[i],values[i]);
        r.screenshot(out/"foreign-pack.ppm");
        for(std::size_t i=0;i<keys.size();++i){int now=0;get(keys[i],&now);require(now==values[i],"screenshot leaked pixel-pack state");}
        std::ifstream a(out/"default-pack.ppm",std::ios::binary),b(out/"foreign-pack.ppm",std::ios::binary);
        require(std::string(std::istreambuf_iterator<char>(a),{})==std::string(std::istreambuf_iterator<char>(b),{}),"wrong screenshot pixels with foreign pack state");
        bool failed=false;try{r.screenshot(out);}catch(const std::runtime_error&){failed=true;}
        require(failed,"unwritable screenshot destination reported success");
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
    std::cout<<"PASS: UTF-8 atlas text and width, independent HUD culling, depth clear after translucency, pixel-pack isolation, screenshot output errors\n";
}

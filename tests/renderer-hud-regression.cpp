// c++ -std=c++20 -O1 -Isrc tests/renderer-hud-regression.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/hud-check
// xvfb-run -a /tmp/hud-check /tmp/hud-evidence
#include "render.hpp"
#include "height-hud.hpp"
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
        // Exercise the gameplay badge through the real HUD shader. The
        // scene is downscaled, but the ink and backing are still native.
        g.resolution=70;
        for(bool bright:{false,true}){
            v.sky=bright?Color{1,1,1}:Color{.03f,.05f,.09f};
            r.start(v,w,h);
            heighthud::draw(r,24,64,1,"1.50 m tall");
            r.finishHud();r.settle();
            const auto path=out/(bright?"height-cloud.ppm":"height-night.ppm");
            r.screenshot(path);
            std::ifstream f(path,std::ios::binary);std::string magic;int width,height,max;
            f>>magic>>width>>height>>max;f.get();
            require(magic=="P6"&&width==w&&height==h&&max==255,"invalid HUD proof frame");
            std::vector<unsigned char> pixels((std::istreambuf_iterator<char>(f)),{});
            require(pixels.size()==std::size_t(w)*h*3,"incorrect native HUD output dimensions");
            const auto pixel=[&](int x,int y){return (y*w+x)*3;};
            const int backing=pixel(19,75),outside=pixel(19,96);
            require(pixels[backing]<45&&pixels[backing+1]<45&&pixels[backing+2]<45,
                    "height badge lost its dark backing");
            require(bright?pixels[outside]>240:pixels[outside]<15,
                    "height badge bleeds outside its compact footprint");
            int ink=0;
            for(int y=66;y<89;++y)for(int x=24;x<145;++x){
                const int at=pixel(x,y);
                if(pixels[at]>=230&&pixels[at+1]>=210&&pixels[at+2]>=175)++ink;
            }
            require(ink>100,"height badge lost its readable cream glyphs");
            std::cout<<"Height readout "<<(bright?"white cloud":"dark sky")<<": "<<ink
                     <<" bright glyph pixels, backing RGB "<<int(pixels[backing])<<','
                     <<int(pixels[backing+1])<<','<<int(pixels[backing+2])<<'\n';
        }
        // Both map bindings must fill to the left from a shared right edge.
        // Use a compact output and the native HUD path over a downscaled sky.
        v.sky={1,1,1};
        constexpr float ui=.70f;
        constexpr float right=w-24.f;
        const auto mapFrame=[&](std::string_view label,const char* name,int y){
            r.start(v,w,h);
            heighthud::drawRight(r,right,float(y),ui,label);
            r.finishHud();r.settle();r.screenshot(out/name);
            std::ifstream f(out/name,std::ios::binary);std::string magic;int width,height,max;
            f>>magic>>width>>height>>max;f.get();
            require(magic=="P6"&&width==w&&height==h&&max==255,"invalid map HUD proof frame");
            const std::vector<unsigned char> data((std::istreambuf_iterator<char>(f)),{});
            require(data.size()==std::size_t(w)*h*3,"map badge lost native output resolution");
            const auto px=[&](int x,int yy){return (yy*w+x)*3;};
            const int left=int(right-r.textWidth(label,.88f*ui));
            const int inside=px(int(right+3.f),y+6),outside=px(int(right+10.f),y+6);
            require(data[inside]<45&&data[inside+1]<45&&data[inside+2]<45,
                    "map badge lost dark backing at its anchored right edge");
            require(data[outside]>245&&data[px(left-10,y+6)]>245&&data[px(left,y-5)]>245,
                    "map badge extends outside its compact native footprint");
            unsigned ink=0;
            for(int xx=left;xx<int(right);++xx)for(int yy=y+2;yy<y+16;++yy){
                const int at=px(xx,yy);
                if(data[at]>=230&&data[at+1]>=210&&data[at+2]>=175)++ink;
            }
            require(ink>50,"map badge lost readable cream text over white cloud");
            return left;
        };
        const int keyboard=mapFrame("M Map / Journal","map-keyboard-cloud.ppm",64);
        const int controller=mapFrame("D-PAD UP Map / Field Journal","map-controller-cloud.ppm",115);
        require(controller<keyboard,"controller map badge did not grow inward");
        std::cout<<"Map readout keyboard left="<<keyboard<<" controller left="<<controller
                 <<" fixed right="<<right<<'\n';
        g.resolution=100;v.sky={.1f,.2f,.3f};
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

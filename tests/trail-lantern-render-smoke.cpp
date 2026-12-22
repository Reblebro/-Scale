#include "lantern-art.hpp"
#include "platform.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

// Compile from the game root:
// c++ -std=c++20 -O1 -Isrc tests/trail-lantern-render-smoke.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/trail-lantern-smoke
// SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 /tmp/trail-lantern-smoke /tmp/lantern-witness
namespace {
struct Frame {int w{},h{};std::vector<unsigned char> rgb;};
Frame read(const std::filesystem::path& path){
    Frame f;
    std::ifstream file(path,std::ios::binary);std::string magic;int maximum{};
    file>>magic>>f.w>>f.h>>maximum;file.get();
    f.rgb={std::istreambuf_iterator<char>(file),{}};
    if(magic!="P6"||maximum!=255||f.w!=640||f.h!=480||f.rgb.size()!=640u*480u*3u)
        throw std::runtime_error("invalid renderer capture");
    return f;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    const std::filesystem::path out=argv[1];
    std::filesystem::create_directories(out);
    if(SDL_Init(platform::InitVideo))throw std::runtime_error(SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* window=SDL_CreateWindow("Trail lantern witness",0,0,640,480,platform::OpenGL|platform::Hidden);
    if(!window)throw std::runtime_error(SDL_GetError());
    auto context=SDL_GL_CreateContext(window);
    if(!context)throw std::runtime_error(SDL_GetError());
    const auto glError=reinterpret_cast<unsigned(*)()>(SDL_GL_GetProcAddress("glGetError"));
    if(!glError)throw std::runtime_error("glGetError missing");
    {
        Geometry iron,wick,earth,glass;
        const Vec foot{.0,.0,.0};
        lanternart::post(iron,wick,foot,2.20,1,&glass);
        assert(glass.points.size()==48);
        earth.box({-8,-.3,-8},{8,0,8},Dirt,{.6f,.6f,.6f});
        std::cout<<"vertices "<<iron.points.size()<<" + "<<wick.points.size()<<std::endl;
        assert(iron.points.size()<8000 && wick.points.size()==36);
        const Vec source=lanternart::trailLightSource(foot,2.20,1);
        const Vec left=lanternart::trailLightSource(foot,2.20,-1);
        assert(source.x==-left.x&&source.y==left.y);
        for(int t=0;t<100;t++){
            const auto night=lanternart::trailLightStrength(0,t*.07,source);
            const auto day=lanternart::trailLightStrength(1,t*.07,source);
            assert(day>.30f && day<.38f && night>2.4f && night<2.9f);
        }
        Renderer r("assets");
        GraphicsOptions graphics;graphics.preset(0);
        graphics.resolution=100;r.graphics()=graphics;
        Mesh posts,flames,ground,panes;posts.upload(iron);flames.upload(wick);ground.uploadTerrain(earth);panes.upload(glass);
        for(int angle=0;angle<3;angle++){
            View v;
            v.camera=std::array<Vec,3>{Vec{.3,1.84,2.9},Vec{2.8,1.84,.45},Vec{.63,1.84,-2.9}}[angle];
            v.forward=unit(source-v.camera);v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
            v.ambient=.12;v.sky={.021f,.038f,.065f};v.dayCycle=true;v.daylight=0;
            const auto draw=[&](const char* tag,bool glow,bool pool,bool glazing=false){
                std::array<Light,8> lights{};
                if(pool)lights[0]={source,lanternart::trailLightStrength(0,1.1,source),true};
                r.start(v,640,480,lights);r.faceCulling(true);
                r.draw(ground);r.draw(posts);
                if(glow)r.draw(flames,{},1,0,nullptr,1.25f);
                if(glazing){r.translucent(true);r.draw(panes);r.translucent(false);}
                r.finishHud();r.settle();
                const auto path=out/(std::to_string(angle)+"-"+tag+".ppm");
                r.screenshot(path);if(glError()!=0)throw std::runtime_error("GL error in real lantern draw");return read(path);
            };
            const auto lit=draw("lit",true,true),hidden=draw("no-wick",false,true),
                       dark=draw("no-pool",true,false);
            const auto glazed=draw("glazed",true,true,true), glazedHidden=draw("glass-no-wick",false,true,true);
            int warmWick=0,warmGround=0,glassChanged=0,glassWick=0;
            for(int y=0;y<lit.h;y++)for(int x=0;x<lit.w;x++){
                const auto i=3*std::size_t(y*lit.w+x);
                const int red=lit.rgb[i],green=lit.rgb[i+1],blue=lit.rgb[i+2];
                if(std::abs(x-lit.w/2)<36&&std::abs(y-lit.h/2)<36&&
                   red>int(hidden.rgb[i])+25&&red>blue+45&&green>blue+12)++warmWick;
                if(std::abs(x-lit.w/2)<36&&std::abs(y-lit.h/2)<36){
                    if(std::abs(int(glazed.rgb[i])-red)>2)++glassChanged;
                    if(glazed.rgb[i]>int(glazedHidden.rgb[i])+15)++glassWick;
                }
                if(y>lit.h*.83&&red>int(dark.rgb[i])+8&&
                   red-int(dark.rgb[i])>blue-int(dark.rgb[i+2])+7)++warmGround;
            }
            std::cout<<"azimuth "<<angle<<": "<<warmWick<<" exposed wick pixels, "<<warmGround<<" warmer ground pixels\n";
            std::cout<<"glass: "<<glassChanged<<" blended pixels, "<<glassWick<<" transmitted wick pixels\n";
            assert(warmWick>=8&&warmGround>=250&&glassChanged>=8&&glassWick>=5);
        }
    }
    SDL_GL_DeleteContext(context);SDL_DestroyWindow(window);SDL_Quit();
}

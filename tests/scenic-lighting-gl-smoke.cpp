// Software GL check: c++ -std=c++20 -O1 -Isrc tests/scenic-lighting-gl-smoke.cpp
// src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/scale-scenic-gl
// xvfb-run -a /tmp/scale-scenic-gl /tmp/scale-scenic-previews
#include "scenic-lighting.hpp"
#include "daylight.hpp"
#include "world.hpp"
#include "platform.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <cmath>
namespace fs=std::filesystem;
static std::vector<unsigned char> pixels(const fs::path& p){
    std::ifstream f(p,std::ios::binary);std::string magic;int w=0,h=0,max=0;
    f>>magic>>w>>h>>max;f.get();
    if(magic!="P6"||w!=640||h!=360||max!=255)throw std::runtime_error("render missing");
    std::vector<unsigned char> b(w*h*3);
    if(!f.read(reinterpret_cast<char*>(b.data()),b.size()))
        throw std::runtime_error("short capture");
    return b;
}
int main(int argc,char** argv){
    if(argc!=2)throw std::runtime_error("output directory required");
    fs::create_directories(argv[1]);
    if(SDL_Init(platform::InitVideo))throw std::runtime_error(SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);
    SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* window=SDL_CreateWindow("!Scale scenic lighting smoke",0,0,640,360,
                                   platform::OpenGL|platform::Hidden);
    if(!window)throw std::runtime_error(SDL_GetError());
    auto ctx=SDL_GL_CreateContext(window);
    if(!ctx)throw std::runtime_error(SDL_GetError());
    {
        Renderer renderer("assets");
        Geometry geometry;
        geometry.box({-3,-.1,0},{3,0,8},Stone);
        geometry.box({-1,0,1},{1,3,2},Timber);
        Mesh ground;ground.uploadTerrain(geometry);
        View view;view.camera={0,2.1,-7};view.forward=unit({0,-.18,1});
        view.right=unit(cross(view.forward,{0,1,0}));
        view.up=unit(cross(view.right,view.forward));
        view.near=.025;view.far=90;view.fog=72;
        view.skyMode=1;view.dayCycle=true;view.detailBody=1;
        const auto capture=[&](double time,const char* name){
            const auto solar=solarcycle::at(time);
            const auto palette=sceniclighting::at(solar.day,solar.twilight);
            view.sun=solar.sun;view.shadowSun=solar.sun;
            view.daylight=solar.day;view.twilight=solar.twilight;
            view.ambient=palette.ambient;view.sky=palette.sky;
            view.sunTint=palette.sunlight;
            renderer.start(view,640,360);renderer.draw(ground,{0,0,0});
            renderer.finishHud();renderer.settle();
            const auto p=fs::path(argv[1])/(std::string(name)+".ppm");
            renderer.screenshot(p);
            return pixels(p);
        };
        const auto day=capture(360,"day"),dusk=capture(520,"dusk"),
                   night=capture(0,"night");
        const auto difference=[](const auto& a,const auto& b){
            double sum=0;for(std::size_t i=0;i<a.size();++i)
                sum+=std::abs(int(a[i])-int(b[i]));
            return sum/a.size();
        };
        const double duskDelta=difference(day,dusk),
                     nightDelta=difference(day,night);
        if(duskDelta<.5 || nightDelta<3)
            throw std::runtime_error("time of day did not change visible scene");
        std::cout<<"PASS scenic renderer: midday/dusk "<<duskDelta
                 <<", midday/night "<<nightDelta<<"\n";
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(window);SDL_Quit();
}

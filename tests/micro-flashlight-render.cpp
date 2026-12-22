// Native OpenGL regression, run from game root with assets available.
#include "render.hpp"
#include "platform.hpp"
#include "world.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

void check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
int main(int argc,char** argv){
    check(argc==2,"provide fixture output directory");
    const std::filesystem::path out=argv[1];std::filesystem::create_directories(out);
    check(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=480,h=270;
    auto* win=SDL_CreateWindow("Micro flashlight",0,0,w,h,platform::OpenGL|platform::Hidden);
    check(win,SDL_GetError());
    auto ctx=SDL_GL_CreateContext(win);check(ctx,SDL_GetError());
    {
        Renderer renderer("assets");
        auto& g=renderer.graphics();g.preset(0);g.resolution=100;
        g.detail=g.rays=g.aa=g.hdr=g.bloom=g.occlusion=0;
        View v{{0,0,0},{0,0,-1},{1,0,0},{0,1,0}};
        v.skyMode=0;v.ambient=.34f;v.fog=1.;v.far=2.;v.near=.00002;v.detailBody=.0004;
        constexpr float reach=.010f;
        const auto wall=[&](double z){
            Geometry p;p.quad({-.04,-.04,z},{.04,-.04,z},{.04,.04,z},{-.04,.04,z},Stone,{.51f,.51f,.51f});
            Mesh m;m.upload(p);return m;
        };
        auto close=wall(-.004),tail=wall(-.009),beyond=wall(-.0107);
        auto shot=[&](const Mesh& m,const char* name,float range,bool micro){
            v.torchRange=range;v.microTorch=micro;
            renderer.start(v,w,h);renderer.draw(m,{},1.);
            renderer.finishHud();renderer.settle();renderer.screenshot(out/name);
            std::ifstream in(out/name,std::ios::binary);std::string magic;int x,y,max;
            in>>magic>>x>>y>>max;in.get();
            check(magic=="P6"&&x==w&&y==h&&max==255,"bad flashlight capture");
            std::vector<unsigned char> rgb(w*h*3);
            check(bool(in.read(reinterpret_cast<char*>(rgb.data()),rgb.size())),"short flashlight capture");
            return rgb;
        };
        auto light=[&](const auto& a,const auto& b,int x){
            double delta=0;
            for(int y=h/2-3;y<h/2+3;++y)for(int i=x-2;i<x+2;++i)for(int c=0;c<3;++c){
                const int at=(y*w+i)*3+c;delta+=int(a[at])-int(b[at]);
            }
            return delta/72.;
        };
        const auto dark=shot(close,"dark.ppm",0,true);
        const auto core=shot(close,"micro-close.ppm",reach,true);
        const auto legacy=shot(close,"macro-close.ppm",reach,false);
        const auto tailDark=shot(tail,"tail-dark.ppm",0,true);
        const auto tailMicro=shot(tail,"micro-tail.ppm",reach,true);
        const auto tailMacro=shot(tail,"macro-tail.ppm",reach,false);
        const auto outside=shot(beyond,"beyond-micro.ppm",reach,true);
        check(outside==shot(beyond,"beyond-off.ppm",0,true),"micro terminal range leaks light");
        const double center=light(core,dark,w/2),mid=light(core,dark,w/2+53),edge=light(core,dark,w/2+83);
        const double endpoint=light(tailMicro,tailDark,w/2),legacyEndpoint=light(tailMacro,tailDark,w/2);
        std::cout<<"Micro beam RGB center/mid/edge "<<center<<"/"<<mid<<"/"<<edge
                 <<", at 90% range "<<endpoint<<" vs legacy "<<legacyEndpoint<<std::endl;
        check(center>16.&&mid<center*.94&&edge<mid*.68&&edge>=0.,"micro angular falloff is missing");
        check(light(legacy,dark,w/2)>16.&& light(core,dark,w/2+83)>light(legacy,dark,w/2+83),
              "micro penumbra did not soften outer edge");
        check(endpoint>=1.5&&endpoint<legacyEndpoint*.67,"micro range must fade gently before cutoff");
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
}

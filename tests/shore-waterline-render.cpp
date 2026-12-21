// c++ -std=c++20 -O2 -Isrc tests/shore-waterline-render.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/shore-waterline-render
#include "render.hpp"
#include "platform.hpp"
#include "shore-waterline.hpp"
#include "world.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs=std::filesystem;
void require(bool b,const char* message){if(!b)throw std::runtime_error(message);}
int main(int argc,char** argv){
    const fs::path out=argc>1?argv[1]:fs::temp_directory_path()/"scale-shore-waterline";
    fs::create_directories(out);
    const auto bank=[](Cell p){return p.x==-1&&p.z==3;};
    for(int x=-1;x<2;++x)for(int z=2;z<6;++z)
        require(shore_waterline::touchesBank(x,z,bank)==((x==-1||x==0)&&(z==3||z==4)),
                "bank contact must be local and shared across a tile seam");
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=640,h=360;
    auto* win=SDL_CreateWindow("shore waterline",0,0,w,h,platform::OpenGL|platform::Hidden);
    require(win,SDL_GetError());
    auto ctx=SDL_GL_CreateContext(win);require(ctx,SDL_GetError());
    {
        Renderer r("assets");
        auto& opt=r.graphics();
        opt.preset(0);opt.resolution=100;opt.rays=opt.aa=opt.hdr=opt.bloom=opt.occlusion=0;
        Geometry base,tag,clear;
        base.quad({-4,24,-3},{-4,24,5},{4,24,5},{4,24,-3},Water,{1,1,1});
        tag=base;clear=base;
        for(auto& v:tag.points){v.u=v.z>0?1.f:0.f;v.v=shore_waterline::WaterTag;}
        for(auto& v:clear.points){v.u=0.f;v.v=shore_waterline::WaterTag;}
        Mesh ocean,foamy,outer; ocean.upload(base);foamy.upload(tag);outer.upload(clear);
        View view;view.camera={0,27,-2.5};view.forward=unit(Vec{0,-.52,1});
        view.right=unit(cross(view.forward,{0,1,0}));view.up=cross(view.right,view.forward);
        view.ambient=.92;view.sun=unit({.2,.8,1});view.fog=75;view.far=100;
        const auto draw=[&](const char* name,const Mesh& mesh,const Cut* cut=nullptr){
            r.start(view,w,h);r.draw(mesh,{},1,0,cut);r.finishHud();r.settle();r.screenshot(out/name);
            std::ifstream f(out/name,std::ios::binary);std::string magic;int a,b,max;
            f>>magic>>a>>b>>max;f.get();
            require(magic=="P6"&&a==w&&b==h&&max==255,"bad proof image");
            std::vector<unsigned char> bytes(w*h*3);
            require(bool(f.read(reinterpret_cast<char*>(bytes.data()),bytes.size())),"short proof image");
            return bytes;
        };
        const auto original=draw("open-water.ppm",ocean);
        const auto shore=draw("shore-waterline.ppm",foamy);
        require(original==draw("seam.ppm",outer),"zero-contact water seam must not change a pixel");
        unsigned changed=0;
        for(std::size_t i=0;i<shore.size();i+=3)
            changed+=shore[i]!=original[i]||shore[i+1]!=original[i+1]||shore[i+2]!=original[i+2];
        require(changed>500&&changed<w*h/2,"foam must be visible and limited to a coastal strip");
        view.effectTime=1.4;
        const auto later=draw("shore-later.ppm",foamy);
        const auto laterOpen=draw("open-later.ppm",ocean);
        unsigned moved=0;
        for(std::size_t i=0;i<shore.size();i+=3)
            moved+=std::abs((int(shore[i])-int(original[i]))-
                            (int(later[i])-int(laterOpen[i])))>5;
        require(moved>200,"foam strength should move independent of open-water ripples");
        Cut cut{{-6,22,-4},{-5,26,-3},.001};
        view.near=.000002;view.effectTime=0.;
        require(draw("log-cut-open.ppm",ocean,&cut)!=draw("log-cut-foam.ppm",foamy,&cut),
                "clipped logarithmic water must retain coastal foam");
        view.near=.025;view.submerged=true;view.camera={0,22,-2.5};
        view.forward=unit(Vec{0,.52,1});view.right=unit(cross(view.forward,{0,1,0}));view.up=cross(view.right,view.forward);
        r.faceCulling(false);
        require(draw("submerged-open.ppm",ocean)==draw("submerged-tagged.ppm",foamy),
                "tag must not create an underwater foam layer");
        std::cout<<"PASS shoreline render: "<<changed<<" bright shore pixels, exact seam and underwater parity\n";
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
}

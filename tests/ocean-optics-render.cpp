// c++ -std=c++20 -O2 -Isrc tests/ocean-optics-render.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/ocean-optics-render
#include "render.hpp"
#include "platform.hpp"
#include "ocean-optics.hpp"
#include "world.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace fs=std::filesystem;
void check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
int main(int argc,char** argv){
    const fs::path out=argc>1?argv[1]:fs::temp_directory_path()/"ocean-optics-render";
    fs::create_directories(out);
    check(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=640,h=360;
    auto* win=SDL_CreateWindow("Ocean optics",0,0,w,h,platform::OpenGL|platform::Hidden);
    check(win,SDL_GetError());
    auto ctx=SDL_GL_CreateContext(win);check(ctx,SDL_GetError());
    {
        Renderer r("assets");
        auto& opt=r.graphics();opt.preset(0);opt.resolution=100;
        opt.rays=opt.aa=opt.hdr=opt.bloom=opt.occlusion=0;
        Geometry slab;
        slab.quad({-.9,-.65,0},{.9,-.65,0},{.9,.65,0},{-.9,.65,0},Quartz,{1.f,1.f,1.f});
        Mesh plate;plate.upload(slab);
        const auto view=[&](double depth){
            View v;
            v.camera={0,24.-depth,0};v.ambient=.88;v.sun=unit({.2,.8,1.});
            v.forward={0,0,1};v.right={1,0,0};v.up={0,1,0};
            v.submerged=true;v.coastalOptics=true;v.far=v.fog=32.;
            const auto medium=ocean_optics::medium(depth,1.);
            v.sky={float(medium.scatter.x),float(medium.scatter.y),float(medium.scatter.z)};
            v.waterExtinction=medium.extinction;
            return v;
        };
        const auto draw=[&](const char* name,double depth,double distance,bool sea=false){
            auto v=view(depth);v.verifiedSeaColumn=sea;
            r.start(v,w,h);r.faceCulling(false);
            r.draw(plate,v.camera+Vec{0,0,distance},distance*.72,0,nullptr,1.05f);
            r.finishHud();r.settle();r.screenshot(out/name);
            std::ifstream f(out/name,std::ios::binary);
            std::string magic;int a,b,m;f>>magic>>a>>b>>m;f.get();
            check(magic=="P6"&&a==w&&b==h&&m==255,"bad PPM proof");
            std::vector<unsigned char> bytes(w*h*3);
            check(bool(f.read(reinterpret_cast<char*>(bytes.data()),bytes.size())),"short PPM proof");
            return bytes;
        };
        const auto shallow=draw("shoal-close.ppm",.35,2.1);
        const auto far=draw("shoal-distant.ppm",.35,12.);
        const auto deep=draw("deep-column.ppm",7.5,2.1);
        const auto horizon=draw("deep-horizon.ppm",7.5,31.9);
        constexpr std::size_t i=(h/2*w+w/2)*3;
        check(shallow[i]>28&&far[i]+30<shallow[i],"far substrate loses red by Beer-Lambert distance");
        check(far[i+2]>far[i]+20,"long underwater path retains blue relative to red");
        check(shallow[1]>deep[1]+20&&deep[2]>deep[1]*2,"shallow teal gives way to deeper blue scatter");
        check(std::abs(int(horizon[i])-int(horizon[0]))<=2&&std::abs(int(horizon[i+2])-int(horizon[2]))<=2,
              "horizon merges into the same clear-color radiance");
        const auto lowA=draw("stratified-low-off.ppm",2.0,12.);
        const auto lowB=draw("stratified-low-on.ppm",2.0,12.,true);
        check(lowA==lowB,"Low retains exact legacy medium");
        opt.detail=3;
        const auto flat=draw("stratified-off.ppm",2.0,12.);
        const auto strata=draw("stratified-on.ppm",2.0,12.,true);
        unsigned delta=0;
        for(std::size_t j=0;j<flat.size();j+=3)
            delta+=std::max({std::abs(int(flat[j])-strata[j]),
                std::abs(int(flat[j+1])-strata[j+1]),std::abs(int(flat[j+2])-strata[j+2])})>2;
        check(delta>2000,"true sea column changes native depth gradient");
        check(strata==draw("stratified-repeat.ppm",2.0,12.,true),"gradient deterministic");
        std::cout<<"PASS verified sea column gradient: "<<delta<<" changed pixels, Low exact\n";
        std::cout<<"PASS native OpenGL distance attenuation "<<int(shallow[i])<<" -> "<<int(far[i])
                 <<" red; depth-conditioned clear-scatter and seamless horizon\n";
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
}

#include "../src/fractal-dimensions.hpp"
#include "../src/platform.hpp"
#include "../src/render.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using Image=std::vector<char>;
namespace fs=std::filesystem;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
unsigned changes(const Image& a,const Image& b){
    check(a.size()==b.size(),"differing RGB capture size");
    unsigned n=0;
    for(std::size_t i=0;i<a.size();i+=3)if(a[i]!=b[i]||a[i+1]!=b[i+1]||a[i+2]!=b[i+2])++n;
    return n;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    namespace fs=std::filesystem;
    const fs::path out=argv[1];fs::create_directories(out);
    check(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=480,h=300;
    auto* win=SDL_CreateWindow("fractal host",0,0,w,h,platform::OpenGL|platform::Hidden);
    check(win,SDL_GetError());
    auto context=SDL_GL_CreateContext(win);check(context,SDL_GetError());
    {
        Renderer r("assets");Geometry a,b,c,d,stone,mini;
        a.box({-.33,0,-.25},{.33,.37,.25},Stone,{.82f,.61f,.42f});
        b.box({.92,0,-.24},{1.48,.4,.24},Stone,{.65f,.77f,.39f});
        c.box({-1.55,0,-.26},{-1.14,.43,.24},Timber,{.72f,.57f,.42f});
        d.box({-.19,.02,-.63},{.19,.13,-.48},Steel,{.65f,.62f,.71f}); // untagged solid
        stone.box({-.32,0,-.29},{.32,.48,.29},Stone,{.75f,.79f,.75f});
        mini=stone;
        for(auto* host:{&a,&b})for(auto& v:host->points)v.id+=fractal::StoryHostTag;
        for(auto& v:c.points)v.id+=fractal::StorySurfaceTag;
        for(auto& v:mini.points)v.id+=fractal::CourtStoneTag;
        Mesh mine,next,litter,solid,old,stonework;
        mine.upload(a);next.upload(b);litter.upload(c);solid.upload(d);old.upload(stone);stonework.upload(mini);
        const auto photo=[&](int quality,int mode,float fade,unsigned mask,const char* name,bool rustle=false){
            r.graphics().preset(1);r.graphics().detail=quality;
            View v;v.camera={0,1.38,3.8};v.forward=unit(Vec{0,.13,0}-v.camera);
            v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
            v.ambient=.90;v.fov=1.72f;v.fractalHostAnchor={0,0,0};
            v.fractalHostMode=mode;v.fractalHostFade=fade;
            if(rustle){v.rustleCenter=Vec{0,0,0}-v.camera;v.rustleRadius=3.f;v.rustleStrength=.15f;}
            r.start(v,w,h);r.faceCulling(false);
            for(const auto& [bit,mesh]:std::array<std::pair<unsigned,const Mesh*>,6>{{
                {1,&mine},{2,&next},{4,&litter},{8,&solid},{16,&old},{32,&stonework}}})
                if(mask&bit)r.draw(*mesh);
            r.finishHud();r.settle();const auto path=out/name;r.screenshot(path);
            std::ifstream f(path,std::ios::binary);std::string magic;int width{},height{},top{};
            f>>magic>>width>>height>>top;f.get();
            Image pixels(std::istreambuf_iterator<char>(f),{});
            check(magic=="P6"&&width==w&&height==h&&top==255&&pixels.size()==w*h*3u,"invalid native proof");
            return pixels;
        };
        const auto whole=photo(3,0,0.,15,"landmark-original.ppm");
        const auto partial=photo(3,1,.51,15,"landmark-dissolving.ppm");
        const auto gone=photo(3,1,1.,15,"landmark-owner-gone.ppm");
        const auto expected=photo(3,0,0.,14,"landmark-real-neighbor.ppm");
        check(gone==expected&&changes(whole,partial)>180&&changes(partial,gone)>180,
              "marked owner must dissolve gradually without erasing a neighbor/untagged solid");
        check(photo(3,2,1.,15,"subtier-prefers-real-solid.ppm")==photo(3,0,0.,8,"real-solid.ppm"),
              "subtier passes only its own selected landmark; untagged authority stays visible");
        check(photo(1,1,1.,15,"low-control-mode.ppm")==photo(1,0,0.,15,"low-control-reference.ppm"),
              "Low must preserve its exact original geometry and RGB");
        check(whole==photo(3,1,0.,15,"landmark-grown-back.ppm"),"grown host must restore exactly");
        const auto oldStone=photo(3,0,0.,16,"mini-inherited-stone.ppm");
        const auto newStone=photo(3,0,0.,32,"mini-local-masonry.ppm");
        check(changes(oldStone,newStone)>1500,"local miniature stone should materially change inherited atlas veins");
        check(photo(3,0,0.,15,"rigid-host-rustle.ppm",true)==whole,
              "tagged macro props must never bend like grass");
        check(photo(3,0,0.,32,"rigid-masonry-rustle.ppm",true)==newStone,
              "tagged masonry must not displace physical terrace faces");
        std::cout<<"PASS native host owner dissolve: "<<changes(whole,partial)<<" midpoint pixels, "
                 <<changes(whole,gone)<<" selected owner pixels, "<<changes(oldStone,newStone)
                 <<" miniature masonry pixels; Low, untagged solid and neighboring owner controls exact\n";
    }
    SDL_GL_DeleteContext(context);SDL_DestroyWindow(win);SDL_Quit();
}

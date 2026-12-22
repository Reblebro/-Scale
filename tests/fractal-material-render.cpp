#include "../src/fractal-dimensions.hpp"
#include "../src/fractal-vault-art.hpp"
#include "../src/platform.hpp"
#include "../src/render.hpp"
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using Image=std::vector<unsigned char>;
namespace fs=std::filesystem;
constexpr int Width=384,Height=252;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
unsigned changes(const Image& a,const Image& b){
    unsigned n=0;
    for(std::size_t i=0;i<a.size();i+=3)
        n+=a[i]!=b[i]||a[i+1]!=b[i+1]||a[i+2]!=b[i+2];
    return n;
}
std::array<double,3> mean(const Image& photo){
    std::array<double,3> color{};
    for(int y=100;y<150;++y)for(int x=150;x<234;++x){
        const int i=(y*Width+x)*3;
        for(int channel=0;channel<3;++channel)color[channel]+=photo[i+channel]/4200.;
    }
    return color;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    const fs::path out=argv[1];fs::create_directories(out);
    check(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* win=SDL_CreateWindow("miniature material",0,0,Width,Height,platform::OpenGL|platform::Hidden);
    check(win,SDL_GetError());
    auto context=SDL_GL_CreateContext(win);check(context,SDL_GetError());
    {
        Renderer r("assets");
        std::array<Mesh,5> tagged,legacy;
        const std::array material{Stone,Quartz,Copper,Enamel,Timber};
        for(unsigned i=0;i<material.size();++i){
            Geometry plate;
            // Render identical real solid surfaces so only material changes.
            plate.box({-.026,-.025,-.007},{.026,.025,0},material[i],{.76f,.74f,.72f});
            legacy[i].upload(plate);
            for(auto& v:plate.points)v.id+=fractal::CourtStoneTag;
            tagged[i].upload(plate);
        }
        const auto photo=[&](const Mesh& mesh,int quality,Vec anchor,double distance,
                             double body,const char* name,bool rustle=false,bool cracks=false){
            r.graphics().preset(1);r.graphics().detail=quality;
            View v;v.camera=anchor+Vec{0,0,distance};v.forward={0,0,-1};
            v.right={1,0,0};v.up={0,1,0};v.near=.0003;
            v.ambient=.9;v.sun=unit({.6,.3,.7});v.detailBody=body;
            v.fractalHostMode=1;v.fractalHostFade=1.f;v.fractalHostAnchor=anchor;
            if(cracks){v.fractalCracks[0]=anchor+Vec{-.014,.011,.012};v.fractalCracks[1]=anchor+Vec{-.021,.013,.012};v.fractalCrackRadius=.017f;v.fractalCrackStrength=.82f;}
            if(rustle){v.rustleCenter=anchor-v.camera;v.rustleRadius=3.f;v.rustleStrength=.3f;}
            r.start(v,Width,Height);r.faceCulling(false);r.draw(mesh,anchor);
            r.finishHud();r.settle();const auto path=out/name;r.screenshot(path);
            std::ifstream f(path,std::ios::binary);std::string magic;int w{},h{},top{};
            f>>magic>>w>>h>>top;f.get();
            Image pixels(std::istreambuf_iterator<char>(f),{});
            check(magic=="P6"&&w==Width&&h==Height&&top==255&&pixels.size()==Width*Height*3u,
                  "invalid native capture");
            return pixels;
        };
        const Vec near{.125,.3125,.875};
        const std::array<const char*,5> names{"granite.ppm","brine-glass.ppm","amber.ppm","waymark.ppm","wood.ppm"};
        std::array<Image,5> close;
        for(unsigned i=0;i<material.size();++i){
            close[i]=photo(tagged[i],3,near,.051,.00146,names[i]);
            auto old=photo(legacy[i],3,near,.051,.00146,("legacy-"+std::string(names[i])).c_str());
            check(changes(close[i],old)>3000,"authored surface must not inherit its full-size atlas");
            for(unsigned k=0;k<i;++k)check(changes(close[i],close[k])>3000,"pigments must read as distinct");
            auto low=photo(tagged[i],1,near,.051,.00146,"low-tagged.ppm");
            check(low==photo(legacy[i],1,near,.051,.00146,"low-legacy.ppm"),"Low shade is unchanged");
        }
        check(close[0]==photo(tagged[0],3,near,.051,.00146,"rigid.ppm",true),
              "non-wind/non-host tag must remain rigid and visible");
        const auto lit=photo(tagged[0],3,near,.051,.00146,"crack-light.ppm",false,true);
        const auto changed=changes(close[0],lit);
        check(changed>200&&changed<Width*Height/2,"crack shaft should illuminate a bounded pool");
        const auto noTag=photo(legacy[0],3,near,.051,.00146,"untagged-no-cracks.ppm");
        check(noTag==photo(legacy[0],3,near,.051,.00146,"untagged-cracks.ppm",false,true),
              "crack light must not leak to macro/untagged materials");
        std::cout<<"PASS bounded crack pool: "<<changed<<" changed pixels; untagged macro control exact\n";
        Geometry edged;edged.box({-.026,-.025,-.007},{.026,.025,0},Stone,{.76f,.74f,.72f});
        fractal::vaultart::markBoxFaces(edged,0);
        for(const auto& pt:edged.points)check(pt.u>=0&&pt.u<=1&&pt.v>=0&&pt.v<=1&&
            pt.id==float(Stone)+fractal::vaultart::CourtBoxTag,"box facet UV and tag must be normalized");
        Mesh bevel;bevel.upload(edged);
        const auto bevelPhoto=photo(bevel,3,near,.051,.00146,"granite-beveled.ppm");
        check(changes(bevelPhoto,close[0])>120,"exact real face edges must receive localized relief");
        const int mid=(Height/2*Width+Width/2)*3;
        for(int c=0;c<3;++c)check(bevelPhoto[mid+c]==close[0][mid+c],"edge treatment must not change flat face center");
        std::cout<<"PASS authored face bevel: "<<changes(bevelPhoto,close[0])<<" changed RGB pixels, center exact\n";
        const auto farAnchor=near+Vec{1048576,-262144,524288};
        const auto shifted=photo(tagged[0],3,farAnchor,.051,.00146,"integer-period-distant-world.ppm");
        check(changes(close[0],shifted)<10,"millimetre grain cannot fall apart at far world coordinates");
        const auto far=photo(tagged[0],3,near,1.7,.375,"granite-minified.ppm");
        check(changes(close[0],far)>3000,"minified camera capture is distinct");
        auto brine=mean(close[1]),amber=mean(close[2]),waymark=mean(close[3]);
        check(brine[1]>brine[0]+5&&amber[0]>amber[2]+10&&waymark[2]>waymark[0]+6,
              "actual center pixels should retain cool brine, gold amber and blue waymark");
        std::cout<<"PASS native fractal surfaces: five distinct materials; five exact Low controls; "
            <<changes(close[0],shifted)<<" changed RGB pixels after integer-period far-world translation\n";
    }
    SDL_GL_DeleteContext(context);SDL_DestroyWindow(win);SDL_Quit();
}

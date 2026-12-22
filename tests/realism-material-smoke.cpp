#include "render.hpp"
#include "platform.hpp"
#include "world.hpp"
#include <cassert>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
double centerLuma(const std::filesystem::path& file){
    std::ifstream in(file,std::ios::binary);
    std::string magic;int w=0,h=0,max=0;
    in>>magic>>w>>h>>max;in.get();
    const std::vector<unsigned char> rgb((std::istreambuf_iterator<char>(in)),{});
    require(magic=="P6"&&w==640&&h==480&&max==255&&rgb.size()==640u*480u*3u,"bad material proof image");
    double sum=0;
    for(int y=h/2-3;y<=h/2+3;++y)for(int x=w/2-3;x<=w/2+3;++x){
        const auto i=3*std::size_t(y*w+x);
        sum+=rgb[i]*.2126+rgb[i+1]*.7152+rgb[i+2]*.0722;
    }
    return sum/49.;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    const std::filesystem::path out=argv[1];
    std::filesystem::create_directories(out);
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* win=SDL_CreateWindow("Material sheen witness",0,0,640,480,platform::OpenGL|platform::Hidden);
    require(win!=nullptr,SDL_GetError());
    auto ctx=SDL_GL_CreateContext(win);
    require(ctx!=nullptr,SDL_GetError());
    const auto error=reinterpret_cast<unsigned(*)()>(SDL_GL_GetProcAddress("glGetError"));
    require(error!=nullptr,"missing GL error query");
    {
        Renderer r("assets");
        Geometry metal;
        metal.quad({-4,0,-4},{-4,0,4},{4,0,4},{4,0,-4},Steel,{.55f,.58f,.62f});
        Mesh plane;plane.upload(metal);
        // Both views see precisely the same steel and light at the same
        // distance. The mirrored view aligns with the lamp's reflection;
        // the off-axis view does not. Diffuse illumination is unchanged.
        std::array<Light,8> lamps{};
        lamps[0]={{-2,2,0},2.4f,true};
        const auto shot=[&](int detail,bool mirror,const char* name,bool lamp){
            r.graphics().preset(1);r.graphics().detail=detail;
            View v;v.camera=mirror?Vec{2,2,0}:Vec{0,2,2};
            v.forward=unit(Vec{}-v.camera);v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
            v.ambient=.16f;v.dayCycle=true;v.daylight=0;v.sun=unit({0.,-1.,.1});
            v.sky={.03f,.04f,.07f};
            r.start(v,640,480,lamp?lamps:std::array<Light,8>{});
            r.faceCulling(false);r.draw(plane);r.finishHud();r.settle();
            const auto file=out/name;r.screenshot(file);
            require(error()==0,"GL error in material sheen proof");
            return centerLuma(file);
        };
        const double lowMirror=shot(1,true,"iron-low-mirror.ppm",true);
        const double lowOff=shot(1,false,"iron-low-off.ppm",true);
        const double highMirror=shot(3,true,"iron-high-mirror.ppm",true);
        const double highOff=shot(3,false,"iron-high-off.ppm",true);
        const double nightMirror=shot(3,true,"iron-dark-mirror.ppm",false);
        const double nightOff=shot(3,false,"iron-dark-off.ppm",false);
        std::cout<<"Steel same-point luminance: Low aligned "<<lowMirror<<" off "<<lowOff
                 <<"; High aligned "<<highMirror<<" off "<<highOff
                 <<"; lamp off "<<nightMirror<<"/"<<nightOff<<std::endl;
        require(highMirror-highOff>(lowMirror-lowOff)+1.0,
                "high material lacks angle-dependent real-lamp sheen");
        require(highMirror>nightMirror+5. && highOff>nightOff+5.,
                "actual lamp did not illuminate both views");
        Geometry dry;
        dry.quad({-4,0,-4},{-4,0,4},{4,0,4},{4,0,-4},Sand,{.78f,.66f,.49f});
        Mesh sand;sand.upload(dry);sand.terrainSurface=true;
        const auto dryShot=[&](bool foliage,const char* name){
            sand.twoSidedLeaf=foliage;
            View v;v.camera={0,2,2};v.forward=unit(Vec{}-v.camera);
            v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
            v.ambient=.85f;v.dayCycle=true;v.daylight=1;v.sun=unit({0.,1.,.3});
            r.start(v,640,480);r.faceCulling(false);r.draw(sand);
            r.finishHud();r.settle();const auto file=out/name;r.screenshot(file);
            require(error()==0,"GL error in dry-blade proof");
            return centerLuma(file);
        };
        const auto ordinary=dryShot(false,"sand-terrain.ppm");
        const auto straw=dryShot(true,"dry-blade.ppm");
        std::cout<<"Ordinary sand "<<ordinary<<" versus dry blade "<<straw<<std::endl;
        require(straw<ordinary*.85 && straw>ordinary*.15,"dry blade pigment not subdued or lost");

        Geometry geology;
        geology.quad({-3,0,-3},{-3,0,3},{-1,0,3},{-1,0,-3},Grass,{1,1,1});
        const auto first=geology.points.size();
        geology.quad({-1,0,-3},{-1,0,3},{1,0,3},{1,0,-3},TrailSurfaceTexture,{1,1,1});
        for(auto i=first;i<geology.points.size();++i)geology.points[i].u=.60f+geology.points[i].x*.7f;
        geology.quad({1,0,-3},{1,0,3},{3,.8,3},{3,.8,-3},Stone,{1,1,1});
        Mesh ground;ground.uploadTerrain(geology);
        const auto gritShot=[&](int quality,const char* name){
            r.graphics().preset(1);r.graphics().detail=quality;
            View v;v.camera={0,2.75,2.};v.forward=unit(Vec{0,.0,-.7}-v.camera);
            v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
            v.ambient=.84;v.sun=unit(Vec{-.4,.79,.51});v.dayCycle=true;v.daylight=1.;
            r.start(v,640,480);r.faceCulling(false);r.draw(ground);
            r.finishHud();r.settle();const auto file=out/name;r.screenshot(file);
            require(error()==0,"GL error in near ground microgrit proof");
            std::ifstream image(file,std::ios::binary);std::string magic;int w=0,h=0,max=0;
            image>>magic>>w>>h>>max;image.get();
            const std::vector<unsigned char> rgb((std::istreambuf_iterator<char>(image)),{});
            require(magic=="P6"&&w==640&&h==480&&max==255&&rgb.size()==640u*480u*3u,"bad ground material proof");
            return rgb;
        };
        const auto low=gritShot(1,"terrain-grit-low.ppm"),high=gritShot(3,"terrain-grit-high.ppm");
        require(low==gritShot(1,"terrain-grit-low-repeat.ppm"),"isolated Low ground view is not deterministic");
        std::array<unsigned,3> different{};
        for(int y=210;y<330;++y)for(int x=130;x<510;++x){
            const auto i=3*std::size_t(y*640+x);
            const int change=std::abs(int(low[i])-high[i])+std::abs(int(low[i+1])-high[i+1])+
                             std::abs(int(low[i+2])-high[i+2]);
            different[x<240?0:x<400?1:2]+=(change>10);
        }
        require(different[0]>500&&different[1]>500&&different[2]>500,
                "turf, tread, and mineral relief must be materially visible at native resolution");
        std::cout<<"PASS ground microgrit: "<<different[0]<<","<<different[1]<<","<<different[2]
                 <<" visibly changed samples (turf, worn path, rock)\n";
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
    std::cout<<"PASS true view-dependent cast-iron sheen driven by the actual lamp, not a constant color lift\n";
}

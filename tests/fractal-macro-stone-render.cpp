#include "../src/platform.hpp"
#include "../src/shore-story.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
namespace fs=std::filesystem;
using Image=std::vector<char>;
constexpr int W=512,H=320;
void check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
unsigned changes(const Image& a,const Image& b){
    unsigned count=0;
    for(std::size_t i=0;i<a.size();i+=3)count+=a[i]!=b[i]||a[i+1]!=b[i+1]||a[i+2]!=b[i+2];
    return count;
}
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    const fs::path out=argv[2];fs::create_directories(out);
    World world{argv[1]};constexpr std::uint64_t seed=62108432;
    world.setSeed(seed);world.sculptedTerrain=true;
    check(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* win=SDL_CreateWindow("weathered coastal hosts",0,0,W,H,platform::OpenGL|platform::Hidden);
    check(win,SDL_GetError());
    auto context=SDL_GL_CreateContext(win);check(context,SDL_GetError());
    {
        Renderer r("assets");
        using K=shorestory::Kind;
        for(const auto kind:{K::Boulder,K::Waystone}){
            const bool cairn=kind==K::Waystone;
            const int tz=cairn?1:2;const Vec origin{0,0,tz*32.};
            world.require(0,tz);
            auto props=shorestory::places(world,0,tz,seed);
            Geometry tile;shorestory::emit(tile,world,0,tz,seed);
            std::size_t begin=0;Geometry newHost,oldHost;Vec anchor{};
            for(const auto& p:props){
                oldHost.points.clear();shorestory::emitOne(oldHost,world,p);
                const auto end=begin+oldHost.points.size();
                check(end<=tile.points.size(),"story mesh slice");
                if(p.kind==kind){
                    newHost.points.assign(tile.points.begin()+begin,tile.points.begin()+end);
                    anchor=p.base;
                    unsigned collar=0,high=0;
                    for(std::size_t i=0;i<oldHost.points.size();++i){
                        auto& legacy=oldHost.points[i];
                        legacy.z-=float(origin.z);legacy.id+=fractal::StoryHostTag;
                        const auto& current=newHost.points[i];
                        check(legacy.x==current.x&&legacy.y==current.y&&legacy.z==current.z&&
                              legacy.nx==current.nx&&legacy.ny==current.ny&&legacy.nz==current.nz&&
                              legacy.id==current.id&&legacy.u==current.u&&legacy.r==current.r&&
                              legacy.g==current.g&&legacy.b==current.b,"art metadata cannot move the owner shell");
                        collar+=current.v>=-96.15f;high+=current.v<=-96.60f;
                        check(current.v>=-97.f&&current.v<=-96.f,"invalid support ordinate");
                    }
                    check(collar&&high,"exact roof-relative collar and cap required");
                    break;
                }
                begin=end;
            }
            check(!newHost.points.empty(),"real seed must stream a host of requested family");
            Mesh host,legacy;host.upload(newHost);legacy.upload(oldHost);
            host.terrainSurface=legacy.terrainSurface=true;
            const auto photo=[&](const Mesh* mesh,int detail,float disappear,const std::string& label){
                r.graphics().preset(1);r.graphics().detail=detail;
                View v;const Vec aim=anchor+Vec{0,cairn?.34:.21,0};
                v.camera=aim+Vec{.48,.23,1.40};v.forward=unit(aim-v.camera);
                v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
                v.fov=1.42f;v.ambient=.95f;v.sun=unit({.48,.67,.50});
                v.fractalHostAnchor=anchor;v.fractalHostMode=1;v.fractalHostFade=disappear;
                r.start(v,W,H);r.faceCulling(false);if(mesh)r.draw(*mesh,origin);
                r.finishHud();r.settle();const auto path=out/((cairn?"waystone-":"boulder-")+label+".ppm");
                r.screenshot(path);
                std::ifstream f(path,std::ios::binary);std::string magic;int w{},h{},top{};
                f>>magic>>w>>h>>top;f.get();Image rgb(std::istreambuf_iterator<char>(f),{});
                check(magic=="P6"&&w==W&&h==H&&top==255&&rgb.size()==W*H*3u,"invalid native render");
                return rgb;
            };
            const auto original=photo(&legacy,3,0,"original");
            const auto weathered=photo(&host,3,0,"weathered");
            const auto low=photo(&legacy,1,0,"low-original");
            const auto middle=photo(&host,3,.5,"weathered-mid-dissolve");
            check(changes(original,weathered)>1000,"weathered shading must visibly affect a real host");
            check(low==photo(&host,1,0,"low-weathered"),"Low must be pixel-identical");
            check(changes(middle,weathered)>400,"selected owner still dissolves gradually");
            check(photo(&host,3,1,"weathered-gone")==photo(nullptr,3,1,"empty"),"selected owner must fully restore its empty silhouette");
            std::cout<<(cairn?"Waystone":"Boulder")<<": "<<changes(original,weathered)
                <<" weathered pixels; original vertices and owner IDs exact, Low RGB exact\n";
        }
    }
    SDL_GL_DeleteContext(context);SDL_DestroyWindow(win);SDL_Quit();
}

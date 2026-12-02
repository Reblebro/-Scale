#include "render.hpp"
#include "world.hpp"
#include <SDL2/SDL.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace fs=std::filesystem;
static void require(bool v,const char* msg){if(!v)throw std::runtime_error(msg);}
int main(int argc,char** argv){
    require(argc==2,"expected output directory");
    const fs::path out=argv[1];fs::create_directories(out);
    // The scene contains no text; supply exact-size inert font fixtures
    // instead of downloading the 1GiB game world for a renderer-only test.
    for(auto [name,size]:std::array<std::pair<const char*,int>,2>{{{"font.gray",256*180},{"menu.gray",384*204}}}){
        const std::vector<char> bytes(size);
        std::ofstream file(out/name,std::ios::binary);file.write(bytes.data(),bytes.size());require(bool(file),"font fixture");
    }
    require(SDL_Init(SDL_INIT_VIDEO)==0,"SDL initialization");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
    auto* window=SDL_CreateWindow("Horizon shader witness",0,0,192,128,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
    require(window!=nullptr,"GL window");
    auto context=SDL_GL_CreateContext(window);require(context!=nullptr,"GL context");
    const auto error=reinterpret_cast<unsigned(*)()>(SDL_GL_GetProcAddress("glGetError"));
    require(error!=nullptr,"glGetError");
    {
        Renderer renderer(out);
        Geometry g;g.box({-.65,-.45,-2.6},{.65,.45,-1.6},Stone);
        Geometry caster;caster.box({-.5,.7,-2.4},{.5,.9,-1.5},Timber);
        Mesh mesh,shadow;mesh.uploadTerrain(g);shadow.upload(caster);
        const Cut cut{{-.12,-1,-3},{.12,1,-1},.005};
        for(int log:{0,1})for(int active:{0,1,0})for(int clipped:{0,1}){
            while(error()!=0){}
            View v{{},{0,0,-1},{1,0,0},{0,1,0}};
            v.near=log?.000002:.03;v.far=90;v.fog=80;v.forestLighting=active;
            v.shadowSun=unit({.15,1,.10});v.sun=v.shadowSun;
            renderer.start(v,192,128);
            if(active && renderer.beginCanopy(1)){
                renderer.shadowTree(shadow,{});renderer.endCanopy();
            }
            renderer.faceCulling(false);
            renderer.draw(mesh,{},1,0,clipped?&cut:nullptr);
            renderer.finishHud();renderer.settle();
            require(error()==0,"GL shader draw failed");
            const auto stem=std::to_string(log)+"-"+std::to_string(active)+"-"+std::to_string(clipped);
            const auto path=out/(stem+".ppm");
            const bool repeated=fs::exists(path);
            if(repeated){
                auto read=[](const fs::path& p){std::ifstream f(p,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});};
                const auto replay=out/(stem+"-repeat.ppm");renderer.screenshot(replay);
                require(read(path)==read(replay),"canopy transition changed inactive output");
            }else renderer.screenshot(path);
        }
    }
    SDL_GL_DeleteContext(context);SDL_DestroyWindow(window);SDL_Quit();
    std::cout<<"PASS actual ordinary/log depth and active/inactive clipped GL variants\n";
}

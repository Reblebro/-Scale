// Linux GL queue benchmark; compare the exact same scene and driver across builds.
// c++ -std=c++20 -O2 -Isrc tests/water-frame-profile.cpp src/render.cpp -Wl,--wrap=SDL_GL_GetProcAddress -Wl,-l:libSDL2-2.0.so.0 -o water-profile
#include "render.hpp"
#include "platform.hpp"
#include "shore-waterline.hpp"
#include "world.hpp"
#include <chrono>
#include <cstring>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <vector>

extern "C" void* __real_SDL_GL_GetProcAddress(const char*);
namespace {
using Clock=std::chrono::steady_clock;
using Wait=unsigned(*)(void*,unsigned,std::uint64_t);
using Finish=void(*)();
Wait waitReal{};Finish finishReal{};
double waitMs=0,finishMs=0;int waits=0,drains=0,timeouts=0,failures=0;
unsigned waitSync(void* sync,unsigned flags,std::uint64_t timeout){
    const auto start=Clock::now();
    const unsigned code=waitReal(sync,flags,timeout);
    waitMs+=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    ++waits;timeouts+=code==0x911b;failures+=code==0x911d;return code;
}
void finish(){
    const auto start=Clock::now();finishReal();
    finishMs+=std::chrono::duration<double,std::milli>(Clock::now()-start).count();++drains;
}
void require(bool pass,const char* why){if(!pass)throw std::runtime_error(why);}
void reset(){waitMs=finishMs=0;waits=drains=timeouts=failures=0;}
}
extern "C" void* __wrap_SDL_GL_GetProcAddress(const char* name){
    auto* p=__real_SDL_GL_GetProcAddress(name);
    if(p&&std::strcmp(name,"glClientWaitSync")==0){waitReal=reinterpret_cast<Wait>(p);return reinterpret_cast<void*>(&waitSync);}
    if(p&&std::strcmp(name,"glFinish")==0){finishReal=reinterpret_cast<Finish>(p);return reinterpret_cast<void*>(&finish);}
    return p;
}
int main(int argc,char** argv){
    const int scale=argc>1?std::stoi(argv[1]):100;
    require(scale==100||scale==75,"pass 100 (native) or 75 (pace120 preset scale)");
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=1920,h=1080;
    auto* win=SDL_CreateWindow("water queue measurement",0,0,w,h,platform::OpenGL|platform::Hidden);
    require(win,SDL_GetError());auto ctx=SDL_GL_CreateContext(win);require(ctx,SDL_GetError());
    SDL_GL_SetSwapInterval(0);
    using GetString=const unsigned char*(*)(unsigned);
    auto get=reinterpret_cast<GetString>(__real_SDL_GL_GetProcAddress("glGetString"));
    require(get!=nullptr,"no renderer identity");std::cout<<"GL_RENDERER="<<get(0x1f01)<<'\n';
    {
        Renderer r("assets");auto& g=r.graphics();
        g.preset(4);g.resolution=scale;
        std::cout<<"output=1920x1080 render_scale="<<scale<<"%\n";
        Geometry geo;geo.quad({-12,24,-10},{-12,24,12},{12,24,12},{12,24,-10},Water,{1,1,1});
        for(auto& v:geo.points){v.v=shore_waterline::WaterTag+(v.z>0?.5f:0.f);v.u=v.z>0?1.f:0.f;}
        Mesh water;water.upload(geo);
        View v;v.ambient=.78;v.far=100;v.fog=75;v.sun=unit({.1,.8,.3});
        std::array<Light,8> lights{};lights[0]={{1,25,2},1.4f,true};
        auto draw=[&](int index,double size){
            v.detailBody=size;v.near=std::max(2e-7,size*.034);
            v.effectTime=index/120.;v.camera={std::sin(index*.035)*size*.5,24+size*.72,-.5};
            v.forward=unit({0,-.65,1});v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
            r.start(v,w,h,lights);r.draw(water,{},1);r.finishHud();SDL_GL_SwapWindow(win);
        };
        for(double size:{1.,.0625}){
            for(int i=0;i<20;++i)draw(i,size);
            r.settle();reset();std::vector<double> frame;
            const auto overall=Clock::now();
            for(int i=0;i<300;++i){
                const auto start=Clock::now();draw(i,size);
                frame.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
            }
            const int fallbackDrains=drains;
            const double fallbackMs=finishMs;
            r.settle();const double total=std::chrono::duration<double,std::milli>(Clock::now()-overall).count();
            const double mean=std::accumulate(frame.begin(),frame.end(),0.)/frame.size();
            std::sort(frame.begin(),frame.end());
            std::cout<<"body="<<size<<" frames=300 completed_fps="<<300000./total
                     <<" cpu_mean_ms="<<mean<<" p95_ms="<<frame[284]<<" p99_ms="<<frame[296]
                     <<" fence_waits="<<waits<<" fence_wait_ms="<<waitMs<<" timeouts="<<timeouts
                     <<" failed="<<failures<<" fallback_drains="<<fallbackDrains
                     <<" fallback_ms="<<fallbackMs<<" final_drain_ms="<<finishMs-fallbackMs<<'\n';
            require(failures==0,"GL fence wait failed");
        }
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
}

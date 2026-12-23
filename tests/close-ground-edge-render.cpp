#include "render.hpp"
#include "platform.hpp"
#include "world.hpp"
#include "goblin-rig.hpp"
#include "arboreal-mesh.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>
// The actual authored NPC garment mesh and outer canopy geometry on the
// production geology material. Completed GPU submission timing.
int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::filesystem::path directory=argv[1];
    std::filesystem::create_directories(directory);
    if(SDL_Init(platform::InitVideo))throw std::runtime_error(SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);
    SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* win=SDL_CreateWindow("Close ground and garment",0,0,640,480,platform::OpenGL|platform::Hidden);
    if(!win)throw std::runtime_error(SDL_GetError());
    auto ctx=SDL_GL_CreateContext(win);if(!ctx)throw std::runtime_error(SDL_GetError());
    auto error=reinterpret_cast<unsigned(*)()>(SDL_GL_GetProcAddress("glGetError"));
    if(!error)throw std::runtime_error("missing glGetError");
    {
        Renderer r("assets");Geometry terrain,character,wood,leaves;
        terrain.quad({-4,0,-4},{-4,0,4},{-.8,0,4},{-.8,0,-4},Grass,{1,1,1});
        auto first=terrain.points.size();
        terrain.quad({-.8,0,-4},{-.8,0,4},{.8,0,4},{.8,0,-4},TrailSurfaceTexture,{1,1,1});
        for(auto i=first;i<terrain.points.size();++i)terrain.points[i].u=float(terrain.points[i].x);
        terrain.quad({.8,0,-4},{.8,0,4},{4,0,4},{4,0,-4},Stone,{1,1,1});
        settlement::GoblinRig rig;rig.build(false);rig.pose(character,0,0,0);
        arbor::mesh(wood,leaves,{{0,0,0},{9,10,9}},[](Cell p){
            return p.y>=4&&length(p.v()-Vec{4,6,4})<3.4?int(Leaves):int(Air);
        },true);
        for(auto& p:leaves.points){p.x=p.x*.11f-1.9f;p.y=p.y*.11f+.4f;p.z=p.z*.11f-.75f;}
        Mesh ground,npc,outer;ground.uploadTerrain(terrain);npc.upload(character);
        outer.upload(leaves);outer.terrainSurface=true;outer.twoSidedLeaf=true;
        View v;v.camera={.45,1.84,2.65};v.forward=unit(Vec{0,.55,0}-v.camera);
        v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
        v.ambient=.78f;v.sun=unit({-.4,.79,.51});v.dayCycle=true;v.daylight=1.;
        v.sky={.12f,.16f,.21f};v.fog=45;v.far=60;v.skyMode=0;v.fov=1.75;
        for(int preset:{0,1,2}){
            r.graphics().preset(preset);
            const auto draw=[&]{
                r.start(v,640,480);r.faceCulling(false);
                r.draw(ground);r.draw(npc);r.draw(outer);r.finishHud();r.settle();
            };
            for(int i=0;i<3;++i)draw();
            std::vector<double> timings;
            for(int i=0;i<9;++i){
                const auto t=std::chrono::steady_clock::now();draw();
                timings.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());
            }
            std::sort(timings.begin(),timings.end());
            const char* name=preset==0?"low":preset==1?"standard":"high";
            r.screenshot(directory/(std::string(name)+".ppm"));
            if(error()!=0)throw std::runtime_error("GL error at close ground/edge fixture");
            std::cout<<name<<" "<<timings[4]<<" ms median, ["<<timings.front()<<","<<timings.back()<<"] "
                     <<r.activeSamples()<<" samples, AA="<<r.graphics().aa<<"\n";
        }
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
}

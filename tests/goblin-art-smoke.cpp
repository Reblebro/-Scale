#include "../src/goblin-rig.hpp"
#include "../src/platform.hpp"
#include "../src/world.hpp"
#include "../src/settlement.hpp"
#include "../src/goblin-city-surface.hpp"
#include "../src/render-command-packet.hpp"
#include "../src/dx-replay.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv){
    settlement::GoblinRig rig,low;rig.build(false);low.build(true);
    Geometry full,proxy,posed;rig.pose(full,0,0,0);low.pose(proxy,0,0,0);
    assert(rig.jointCount()==53 && low.jointCount()==53);
    assert(full.points.size()>proxy.points.size());
    std::cout<<rig.jointCount()<<" joints; "<<full.points.size()/3<<" full triangles; "<<proxy.points.size()/3<<" distant triangles\n";
    for(int frame=0;frame<48;frame++){
        rig.pose(posed,frame*Pi/24,1,frame/24.);
        assert(posed.points.size()==full.points.size());double bottom=1e9;
        for(auto& v:posed.points){assert(std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z));assert(std::abs(length({v.nx,v.ny,v.nz})-1)<.002);if(int(v.id)!=GoblinAmberTexture)bottom=std::min(bottom,double(v.y));}
        assert(bottom>-.17);
    }
    if(SDL_Init(platform::InitVideo))throw std::runtime_error(SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* w=SDL_CreateWindow("Goblin character test",0,0,800,1000,platform::OpenGL|platform::Hidden);
    if(!w)throw std::runtime_error(SDL_GetError());
    auto ctx=SDL_GL_CreateContext(w);if(!ctx)throw std::runtime_error(SDL_GetError());
    {
        renderpacket::Recorder recorder;renderpacket::RetainGeometry retain;Renderer r("assets");r.recordPackets(&recorder);Mesh m,g;Geometry floor;floor.box({-8,-.15,-8},{8,0,8},Stone,{.25f,.21f,.18f});g.upload(floor);
        auto capture=[&](Vec camera,Vec target,const char* name,double phase=0,double motion=0){
            rig.pose(posed,phase,motion,0);m.upload(posed);View v;v.camera=camera;v.forward=unit(target-camera);v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);v.ambient=.64f;v.sky={.045f,.035f,.030f};v.fog=50;v.far=60;v.skyMode=0;v.fov=2.5f;
            std::array<Light,8> lamps{};lamps[0]={{-.9,1.5,1.1},.40f,false};lamps[1]={{.8,1.6,-.4},.28f,false};
            r.graphics().preset(2);r.graphics().resolution=100;r.graphics().aa=0;
            r.start(v,800,1000,lamps);r.draw(g);r.draw(m);r.finishHud();r.settle();if(argc>1){
                const auto path=std::filesystem::path(argv[1])/name;r.screenshot(path);
                const auto* frame=r.lastRecordedFrame();assert(frame&&frame->complete&&!frame->missingGeometry);
                dxreplay::write(dxreplay::fromFrame(*frame),path.string()+".dxreplay");
            }
        };
        capture({.55,.91,2.7},{0,.81,0},"goblin-front.ppm");
        capture({.18,1.29,.74},{0,1.27,0},"goblin-face.ppm");
        capture({2.2,.91,.7},{0,.81,0},"goblin-side.ppm");
        capture({-.42,.83,2.5},{0,.80,0},"goblin-stride.ppm",Pi*.5,1);
        // Same chest builder and owner-cell facade path used by actual
        // settlements. Keep a gate-width opening in the specimen.
        Geometry city,core,chest;settlement::chest(chest,false);
        const auto material=[](int x,int y,int z){
            if((z==0||z==1)&&x==3&&y<3)return int(Air);
            return (x<=1||x>=4||z<=1||z>=2)?int(Stone):int(Air);
        };
        for(int y=0;y<4;++y)for(int z=0;z<4;++z)for(int x=0;x<6;++x)
            if(material(x,y,z)==Stone)core.box(Vec{double(x),double(y),double(z)},Vec{double(x+1),double(y+1),double(z+1)},Stone,{.62f,.62f,.59f});
        goblincityart::wallSkin(city,6,4,4,material);
        Mesh facing,solid,treasure;facing.upload(city);solid.upload(core);treasure.upload(chest);
        View v;v.camera={2.1,1.2,-3.2};v.forward=unit(Vec{2.2,.85,-.2}-v.camera);v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
        v.ambient=.77f;v.fov=1.35f;v.sky={.07f,.09f,.11f};v.fog=18;v.far=25;
        r.start(v,800,1000);r.draw(g);r.draw(solid);r.draw(facing);r.draw(treasure,{2.2,0.,-1.25});r.finishHud();r.settle();
        if(argc>1){
            const auto path=std::filesystem::path(argv[1])/"settlement-masonry-chest.ppm";
            r.screenshot(path);const auto* frame=r.lastRecordedFrame();assert(frame&&frame->complete&&!frame->missingGeometry);
            dxreplay::write(dxreplay::fromFrame(*frame),path.string()+".dxreplay");
        }
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(w);SDL_Quit();
    std::cout<<"Geometry, animated pose and OpenGL rendering passed\n";
}

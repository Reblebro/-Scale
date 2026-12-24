// Native close-range material and silhouette receipts; simulation and authored
// collision remain independent. All coordinates are actual world metres.
#include "../src/fractal-fauna-art.hpp"
#include "../src/render-command-packet.hpp"
#include "../src/dx-replay.hpp"
#include "../src/platform.hpp"
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv){
    if(argc!=2)return 2;
    const std::filesystem::path out=argv[1];std::filesystem::create_directories(out);
    if(SDL_Init(platform::InitVideo))throw std::runtime_error(SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* w=SDL_CreateWindow("Fauna native closeups",0,800,720,540,platform::OpenGL|platform::Hidden);
    if(!w)throw std::runtime_error(SDL_GetError());
    auto context=SDL_GL_CreateContext(w);if(!context)throw std::runtime_error(SDL_GetError());
    {
        renderpacket::Recorder recorder;renderpacket::RetainGeometry retain;
        Renderer r("assets");r.recordPackets(&recorder);r.graphics().preset(2);
        r.graphics().resolution=100;r.graphics().aa=0;
        Geometry stone;stone.box({-.018,-.002,-.022},{.018,0,.022},Stone,{.6f,.64f,.62f});
        Mesh floor;floor.uploadTerrain(stone);
        const auto capture=[&](Geometry& art,const char* name,double lift,fractal_fauna::Species kind,bool withShadow){
            View v;v.camera={.006,.0048,.008};v.forward=unit(Vec{0,.002+lift,0}-v.camera);
            v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
            v.detailBody=1./1024.;v.near=.00003;v.far=.14;v.fog=.09;v.fov=1.9f;
            v.sky={.055f,.075f,.088f};v.ambient=.74f;v.sun=v.shadowSun=unit({.42,.80,.30});
            Mesh creature;creature.upload(art);
            r.start(v,720,540);
            r.draw(floor);
            Geometry shadow;fractal_fauna_art::contactShadow(shadow,kind,0.);
            Mesh shadowMesh;shadowMesh.upload(shadow);
            if(withShadow){
                r.translucent(true);r.draw(shadowMesh,{0,.000035,0},1.,0,nullptr,kind==fractal_fauna::Species::Mote?.56f:1.f);r.translucent(false);
            }
            r.draw(creature,{0,lift-(kind==fractal_fauna::Species::Mote?0.:.00020),0});
            r.finishHud();r.settle();
            const auto path=out/(std::string(name)+".ppm");r.screenshot(path);
            const auto* frame=r.lastRecordedFrame();
            if(!frame||!frame->complete||frame->missingGeometry)throw std::runtime_error("incomplete fauna packet");
            dxreplay::write(dxreplay::fromFrame(*frame),path.string()+".dxreplay");
        };
        Geometry tail,mite,mote;
        fractal_fauna_art::springtail(tail);fractal_fauna_art::tideMite(mite);fractal_fauna_art::mote(mote);
        capture(tail,"springtail",.00025,fractal_fauna::Species::Springtail,true);capture(mite,"tide-mite",.00025,fractal_fauna::Species::TideMite,true);capture(mote,"waymark-mote",.0018,fractal_fauna::Species::Mote,true);
        capture(tail,"springtail-no-shadow",.00025,fractal_fauna::Species::Springtail,false);
        capture(mite,"tide-mite-no-shadow",.00025,fractal_fauna::Species::TideMite,false);
        capture(mote,"waymark-mote-no-shadow",.0018,fractal_fauna::Species::Mote,false);
    }
    SDL_GL_DeleteContext(context);SDL_DestroyWindow(w);SDL_Quit();
    std::cout<<"PASS three native fauna close-ups and actual replay packets\n";
}

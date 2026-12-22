#include "fractal-rootheart-art.hpp"
#include "platform.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

int main(int argc,char** argv){
    using namespace fractal;
    const auto check=[](bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);};
    const auto p=conform({Kind::Root,{},923u},[](double x,double z){return .098*x+.084*z;});
    check(bool(p),"admitted sloped root fixture");
    std::array<Part,2> caps{};
    unsigned count=0;
    for(std::size_t i=0;i<p->count;++i)if(rootheart::altarCap(*p,p->parts[i])){
        check(count<caps.size(),"planter wrongly identified as an altar cap");
        caps[count++]=p->parts[i];
    }
    check(count==2,"exactly two preserved collision envelopes");
    unsigned emitted=0;
    for(bool rich:{false,true})for(const auto& part:caps){
        Geometry asset;
        rootheart::build(asset,part,rich);
        check(asset.points.size()<(rich?1200:820)&&asset.points.size()>250,"fixed LOD geometry budget");
        unsigned glow=0,angled=0;
        for(const auto& v:asset.points){
            const Vec pos{v.x,v.y,v.z};
            for(int i=0;i<3;++i)check(pos[i]>=part.box.lo[i]-1e-7&&pos[i]<=part.box.hi[i]+1e-7,
                                      "visual geometry protrudes past gameplay box");
            if(std::abs(v.id-float(Quartz)-rootheart::SapTag)<1e-6)++glow;
            if(std::abs(v.ny)>.15&&std::abs(v.ny)<.95)++angled;
        }
        check(glow>=150&&angled>220,"sculpted silhouette and distinct glowing faces");
        emitted+=asset.points.size();
    }
    std::cout<<"PASS Rootheart: two caps only, both LODs, "<<emitted
             <<" constrained vertices, directional sap facets and no collision changes\n";
    if(argc<2)return 0;

    check(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* window=SDL_CreateWindow("rootheart-art",0,0,960,540,platform::OpenGL|platform::Hidden);
    check(window,SDL_GetError());
    const auto context=SDL_GL_CreateContext(window);
    check(context,SDL_GetError());
    {
        Renderer renderer("assets");
        const auto& a=caps[0];
        const Vec center=(a.box.lo+a.box.hi)*.5;
        const Vec stage=center+Vec{0,-.004,0};
        Geometry cap,altar;
        rootheart::build(cap,a,true);
        altar.box(stage+Vec{-.029,-.060,-.028},stage+Vec{.029,-.006,.028},Timber,{.72f,.51f,.29f});
        altar.box(stage+Vec{-.09,-.063,-.09},stage+Vec{.09,-.061,.09},Stone,{.64f,.62f,.47f});
        for(auto& v:altar.points)v.id+=.23828125f;
        Mesh mass,wood;mass.upload(cap);wood.upload(altar);
        renderer.graphics().preset(3);
        const Vec camera=stage+Vec{-.055,.052,.103};
        View view;view.camera=camera;view.forward=unit(stage-camera);
        view.right=unit(cross(view.forward,{0,1,0}));view.up=cross(view.right,view.forward);
        view.near=.0008;view.far=2.;view.fog=2.;view.ambient=.30f;
        view.detailBody=fractal::RevealSize;
        view.sapLights[0]=rootheart::light(a);
        for(int on:{0,1}){
            view.sapLightCount=on;
            renderer.start(view,960,540);
            renderer.draw(wood,{});renderer.draw(mass,{});
            renderer.drawSky();renderer.finishHud();renderer.settle();
            const auto glError=reinterpret_cast<unsigned(*)()>(SDL_GL_GetProcAddress("glGetError"));
            check(glError&&glError()==0,"Rootheart renderer GLSL/draw error");
            auto path=std::filesystem::path(argv[1]);path+=on?"-sap-on.ppm":"-sap-off.ppm";
            renderer.screenshot(path);
        }
    }
    SDL_GL_DeleteContext(context);SDL_DestroyWindow(window);SDL_Quit();
}

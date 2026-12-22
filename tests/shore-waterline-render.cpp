// c++ -std=c++20 -O2 -Isrc tests/shore-waterline-render.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/shore-waterline-render
#include "render.hpp"
#include "platform.hpp"
#include "shore-waterline.hpp"
#include "world.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs=std::filesystem;
void require(bool b,const char* message){if(!b)throw std::runtime_error(message);}
int main(int argc,char** argv){
    const fs::path out=argc>1?argv[1]:fs::temp_directory_path()/"scale-shore-waterline";
    fs::create_directories(out);
    const auto bank=[](Cell p){return p.x==-1&&p.z==3;};
    for(int x=-1;x<2;++x)for(int z=2;z<6;++z)
        require(shore_waterline::touchesBank(x,z,bank)==((x==-1||x==0)&&(z==3||z==4)),
                "bank contact must be local and shared across a tile seam");
    require(shore_waterline::bedCorner(0,4,[](Cell c){return c.x==-1&&c.z==3?1.f:0.f;})==.25f,
            "bed signal uses the same four absolute columns at chunk boundaries");
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=640,h=360;
    auto* win=SDL_CreateWindow("shore waterline",0,0,w,h,platform::OpenGL|platform::Hidden);
    require(win,SDL_GetError());
    auto ctx=SDL_GL_CreateContext(win);require(ctx,SDL_GetError());
    {
        Renderer r("assets");
        auto& opt=r.graphics();
        opt.preset(0);opt.resolution=100;opt.rays=opt.aa=opt.hdr=opt.bloom=opt.occlusion=0;
        Geometry base,tag,clear,shallow;
        base.quad({-4,24,-3},{-4,24,5},{4,24,5},{4,24,-3},Water,{1,1,1});
        tag=base;clear=base;shallow=base;
        for(auto& v:tag.points){v.u=v.z>0?1.f:0.f;v.v=shore_waterline::WaterTag;}
        for(auto& v:clear.points){v.u=0.f;v.v=shore_waterline::WaterTag;}
        for(auto& v:shallow.points){v.u=0.f;v.v=shore_waterline::WaterTag+(v.z>0?1.f:0.f);}
        Mesh ocean,foamy,outer,bed; ocean.upload(base);foamy.upload(tag);outer.upload(clear);bed.upload(shallow);
        View view;view.camera={0,27,-2.5};view.forward=unit(Vec{0,-.52,1});
        view.right=unit(cross(view.forward,{0,1,0}));view.up=cross(view.right,view.forward);
        view.ambient=.92;view.sun=unit({.2,.8,1});view.fog=75;view.far=100;
        std::array<Light,8> lights{};
        const auto draw=[&](const char* name,const Mesh& mesh,const Cut* cut=nullptr){
            r.start(view,w,h,lights);r.draw(mesh,{},1,0,cut);r.finishHud();r.settle();r.screenshot(out/name);
            std::ifstream f(out/name,std::ios::binary);std::string magic;int a,b,max;
            f>>magic>>a>>b>>max;f.get();
            require(magic=="P6"&&a==w&&b==h&&max==255,"bad proof image");
            std::vector<unsigned char> bytes(w*h*3);
            require(bool(f.read(reinterpret_cast<char*>(bytes.data()),bytes.size())),"short proof image");
            return bytes;
        };
        const auto original=draw("open-water.ppm",ocean);
        const auto shore=draw("shore-waterline.ppm",foamy);
        require(original==draw("seam.ppm",outer),"zero-contact water seam must not change a pixel");
        unsigned changed=0;
        for(std::size_t i=0;i<shore.size();i+=3)
            changed+=shore[i]!=original[i]||shore[i+1]!=original[i+1]||shore[i+2]!=original[i+2];
        require(changed>500&&changed<w*h/2,"foam must be visible and limited to a coastal strip");
        require(original!=draw("shallow-tint.ppm",bed),"confirmed shallow bed must change color");
        view.ambient=.23;view.dayCycle=true;view.sun=unit({.1,-.8,.2});
        const auto dark=draw("night-open.ppm",ocean);
        lights[0]={{0,25,1},1.4f,true};
        const auto lit=draw("night-lantern.ppm",ocean);
        unsigned reflected=0;
        for(std::size_t i=0;i<lit.size();i+=3)reflected+=lit[i]>dark[i]+3;
        require(reflected>100,"a real light must produce warm water specular response");
        lights={};view.ambient=.92;view.dayCycle=false;view.sun=unit({.2,.8,1});
        view.effectTime=1.4;
        const auto later=draw("shore-later.ppm",foamy);
        const auto laterOpen=draw("open-later.ppm",ocean);
        unsigned moved=0;
        for(std::size_t i=0;i<shore.size();i+=3)
            moved+=std::abs((int(shore[i])-int(original[i]))-
                            (int(later[i])-int(laterOpen[i])))>5;
        require(moved>200,"foam strength should move independent of open-water ripples");
        Cut cut{{-6,22,-4},{-5,26,-3},.001};
        view.near=.000002;view.effectTime=0.;
        require(draw("log-cut-open.ppm",ocean,&cut)!=draw("log-cut-foam.ppm",foamy,&cut),
                "clipped logarithmic water must retain coastal foam");
        view.near=.025;view.submerged=true;view.camera={0,22,-2.5};
        view.forward=unit(Vec{0,.52,1});view.right=unit(cross(view.forward,{0,1,0}));view.up=cross(view.right,view.forward);
        r.faceCulling(false);
        require(draw("submerged-open.ppm",ocean)==draw("submerged-tagged.ppm",foamy),
                "tag must not create an underwater foam layer");
        view.submerged=false;r.faceCulling(true);view.effectTime=.83;
        for(double size:{.25,.0625,1./1024}){
            view.detailBody=size;view.near=std::max(2e-7,size*.034);
            view.camera={0,24+size*.72,-.5};view.forward=unit(Vec{0,-.66,1});
            view.right=unit(cross(view.forward,{0,1,0}));view.up=cross(view.right,view.forward);
            opt.detail=0;
            const auto flat=draw("micro-base.ppm",ocean);
            opt.detail=2;
            const auto ripple=draw("micro-ripples.ppm",ocean);
            unsigned ripplePixels=0;
            for(std::size_t i=0;i<ripple.size();i+=3)
                ripplePixels+=std::abs(int(ripple[i])-int(flat[i]))>2||
                    std::abs(int(ripple[i+1])-int(flat[i+1]))>2||std::abs(int(ripple[i+2])-int(flat[i+2]))>2;
            require(ripplePixels>200,"capillary waves must remain visible at each tiny tier");
            // Same camera and time isolate the octave transition from motion.
            view.detailBody=size*(1.+1e-6);
            const auto before=draw("octave-before.ppm",ocean);
            view.detailBody=size*(1.-1e-6);
            const auto after=draw("octave-after.ppm",ocean);
            unsigned discontinuity=0;
            for(std::size_t i=0;i<before.size();++i)
                discontinuity+=std::abs(int(before[i])-int(after[i]))>2;
            require(discontinuity<before.size()/100,"capillary octave phase must not pop");
            // At 120 Hz the high-frequency tiny-scale bands remain slowly
            // animated instead of changing to an unrelated phase each frame.
            view.detailBody=size;view.effectTime+=1./120;
            const auto next=draw("micro-next-frame.ppm",ocean);
            double mean=0.;
            for(std::size_t i=0;i<ripple.size();++i)mean+=std::abs(int(ripple[i])-int(next[i]));
            mean/=ripple.size();
            require(mean>.05&&mean<12.,"micro ripple must animate smoothly without a temporal strobe");
            std::cout<<"PASS scale-aware capillary ripples, body="<<size<<", pixels="<<ripplePixels
                     <<", octave discontinuities="<<discontinuity<<'\n';
        }
        std::cout<<"PASS shallow-water tint and lamp glint: "<<reflected<<" affected pixels\n";
        std::cout<<"PASS shoreline render: "<<changed<<" bright shore pixels, exact seam and underwater parity\n";
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
}

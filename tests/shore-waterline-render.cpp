// c++ -std=c++20 -O2 -Isrc tests/shore-waterline-render.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/shore-waterline-render
#include "render.hpp"
#include "platform.hpp"
#include "shore-waterline.hpp"
#include "mesh-faces.hpp"
#include "world.hpp"
#include <fstream>
#include <numeric>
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
    const auto sample=[](Cell p){return p.z==1?Sample{Water,FullVolume}:p.z==2?
        Sample{Water,FullVolume/2}:Sample{Stone,FullVolume};};
    const auto edited=[](Cell p){return p.x==4;};
    require(shore_waterline::wetNeighbor(Cell{0,23,1},sample,edited,Water,FullVolume)
            &&!shore_waterline::wetNeighbor(Cell{0,23,2},sample,edited,Water,FullVolume)
            &&!shore_waterline::wetNeighbor(Cell{4,23,1},sample,edited,Water,FullVolume)
            &&!shore_waterline::wetNeighbor(Cell{0,24,1},sample,edited,Water,FullVolume),
            "only verified full water contact enables coastal optics");
    TerrainFaces merged({{0,0,0},{3,3,3}});
    merged.add({0,0,0},3,Sand,true);merged.add({1,0,0},3,Sand,false);
    Geometry taggedFaces;merged.draw(taggedFaces,{});
    require(taggedFaces.points.size()>=12,"adjacent dry and wet faces must not merge their masks");
    for(const auto& v:taggedFaces.points)require(int(v.id)==Sand,"metadata retains original texture layer");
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
        const auto difference=[](const auto& a,const auto& b){
            unsigned n=0;
            for(std::size_t i=0;i<a.size();i+=3)
                n+=std::abs(int(a[i])-int(b[i]))>2||std::abs(int(a[i+1])-int(b[i+1]))>2||
                   std::abs(int(a[i+2])-int(b[i+2]))>2;
            return n;
        };
        Geometry floor,ground,bankWall,bankContact,deep;
        floor.quad({-5,22,-3},{-5,22,6},{5,22,6},{5,22,-3},Sand,{1,1,1});
        ground=floor;
        for(auto& v:ground.points)v.id+=shore_waterline::OpticsTag;
        deep=ground;for(auto& v:deep.points)v.y-=8;
        bankWall.quad({-5,23.6,3},{5,23.6,3},{5,25.2,3},{-5,25.2,3},Sand,{1,1,1});
        bankContact=bankWall;for(auto& v:bankContact.points)v.id+=shore_waterline::OpticsTag;
        Mesh bare,coastal,floorDeep,dryBank,wetBank;
        bare.uploadTerrain(floor);coastal.uploadTerrain(ground);floorDeep.uploadTerrain(deep);
        dryBank.uploadTerrain(bankWall);wetBank.uploadTerrain(bankContact);
        r.faceCulling(false);view.detailBody=1.;view.near=.02;view.camera={0,23,-2.5};
        view.forward=unit({0,-.37,1});view.right=unit(cross(view.forward,{0,1,0}));
        view.up=cross(view.right,view.forward);view.submerged=true;
        view.forestLighting=true;view.sun=unit({.26,.91,.1});view.effectTime=.5;
        view.sky={.018f,.11f,.18f};
        view.coastalOptics=false;
        const auto beforeCaustics=draw("subsurface-before.ppm",coastal);
        view.coastalOptics=true;
        require(beforeCaustics==draw("dry-underwater-control.ppm",bare),
                "untagged dry geometry remains exact");
        const auto afterCaustics=draw("subsurface-caustics.ppm",coastal);
        const auto causticPixels=difference(beforeCaustics,afterCaustics);
        require(causticPixels>300,"caustics must light the actual seabed, not the water surface");
        view.effectTime+=.71;
        require(difference(afterCaustics,draw("subsurface-caustics-later.ppm",coastal))>250,
                "underwater terrain pattern must animate");
        view.near=.000002;view.effectTime=.5;
        Cut through{{-5,21,-3},{0,23,6},.001};
        view.coastalOptics=false;
        const auto cutBefore=draw("log-cut-sub-before.ppm",coastal,&through);
        view.coastalOptics=true;
        require(difference(cutBefore,draw("log-cut-sub-after.ppm",coastal,&through))>150,
                "true clipped and logarithmic GL world program retains caustics");
        view.near=.025;view.camera.y=15;view.coastalOptics=false;
        const auto deepBefore=draw("deep-before.ppm",floorDeep);
        view.coastalOptics=true;
        require(deepBefore==draw("deep-after.ppm",floorDeep),"caustics stop at verified depth bound");
        view.submerged=false;view.camera={0,24.57,-1};
        view.forward={0,0,1};view.right={1,0,0};view.up={0,1,0};
        const auto dry=draw("bank-before.ppm",dryBank);
        const auto wet=draw("bank-wetness.ppm",wetBank);
        const auto wetPixels=difference(dry,wet);
        require(wetPixels>300 && wetPixels<w*h/3,"wetness must stay in a narrow bank band");
        view.camera.y=24.15+1./128.;view.detailBody=1./256.;view.near=.000001;
        view.camera.z=2.951;view.forward={0,0,1};
        require(difference(draw("micro-bank-before.ppm",dryBank),draw("micro-bank-after.ppm",wetBank))>50,
                "damp bank remains spatially stable on a shrunk camera");
        if(argc>2&&std::string_view(argv[2])=="--profile"){
            // The same static seabed, camera, and time sequence with only its
            // receiver effects switched. GL timer queries do not measure CPU
            // terrain streaming or constitute a full campaign FPS claim.
            using QueryInit=void(*)(int,unsigned*);
            using QueryBegin=void(*)(unsigned,unsigned);
            using QueryEnd=void(*)(unsigned);
            using QueryRead=void(*)(unsigned,unsigned,std::uint64_t*);
            const auto gen=reinterpret_cast<QueryInit>(SDL_GL_GetProcAddress("glGenQueries"));
            const auto del=reinterpret_cast<void(*)(int,const unsigned*)>(SDL_GL_GetProcAddress("glDeleteQueries"));
            const auto begin=reinterpret_cast<QueryBegin>(SDL_GL_GetProcAddress("glBeginQuery"));
            const auto end=reinterpret_cast<QueryEnd>(SDL_GL_GetProcAddress("glEndQuery"));
            const auto read=reinterpret_cast<QueryRead>(SDL_GL_GetProcAddress("glGetQueryObjectui64v"));
            require(gen&&del&&begin&&end&&read,"3.3 timer queries are required for --profile");
            view.camera={0,23,-2.5};view.forward=unit({0,-.37,1});
            view.right=unit(cross(view.forward,{0,1,0}));view.up=cross(view.right,view.forward);
            view.near=.02;view.detailBody=1.;view.submerged=true;
            constexpr unsigned GL_TIME_ELAPSED=0x88bf,GL_QUERY_RESULT=0x8866;
            std::array<unsigned,64> queries{};
            gen(int(queries.size()),queries.data());
            const auto batch=[&](bool optics,bool measure){
                view.coastalOptics=optics;
                for(std::size_t n=0;n<queries.size();++n){
                    view.effectTime=n/120.;
                    if(measure)begin(GL_TIME_ELAPSED,queries[n]);
                    r.start(view,w,h);r.draw(coastal,{},1);r.finishHud();
                    if(measure)end(GL_TIME_ELAPSED);
                }
                r.settle();
                std::vector<double> timing;
                if(measure)for(const auto q:queries){
                    std::uint64_t elapsed=0;
                    read(q,GL_QUERY_RESULT,&elapsed);timing.push_back(elapsed/1e6);
                }
                return timing;
            };
            batch(false,false);batch(true,false);
            std::array<std::vector<double>,2> samples;
            for(int repeat=0;repeat<2;++repeat)for(int j=0;j<2;++j){
                const auto mode=(repeat+j)%2;
                auto t=batch(mode!=0,true);samples[mode].insert(samples[mode].end(),t.begin(),t.end());
            }
            del(int(queries.size()),queries.data());
            for(int mode=0;mode<2;++mode){
                auto& t=samples[mode];
                std::sort(t.begin(),t.end());
                std::cout<<"PHASE2_GPU "<<(mode?"caustics":"reference")<<" resolution="<<w<<"x"<<h
                        <<" n="<<t.size()<<" mean_ms="<<std::accumulate(t.begin(),t.end(),0.)/t.size()
                        <<" p95_ms="<<t[std::size_t(.95*t.size())]<<'\n';
            }
        }
        std::cout<<"PASS terrain caustics ("<<causticPixels<<" pixels) and damp bank ("<<wetPixels
                 <<" pixels), dry/deep controls exact\n";
        std::cout<<"PASS shallow-water tint and lamp glint: "<<reflected<<" affected pixels\n";
        std::cout<<"PASS shoreline render: "<<changed<<" bright shore pixels, exact seam and underwater parity\n";
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
}

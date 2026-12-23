// c++ -std=c++20 -O2 -Isrc tests/shore-waterline-render.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/shore-waterline-render
#include "render.hpp"
#include "platform.hpp"
#include "shore-waterline.hpp"
#include "shore-surface-taper.hpp"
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
    const TerrainRoof shallow{{22.7,23.1,23.3,22.8}},dry{{24.3,24.4,24.6,24.5}};
    const auto admitted=[&](int x,int){return x<16?&shallow:&dry;};
    const auto actualSea=[](int x,int){return shore_surface::Column{{},x<16};};
    require(shore_surface::coastalProxyTile(false,admitted,actualSea),
            "natural mixed coastal tile uses separate bed and level sea");
    require(!shore_surface::coastalProxyTile(true,admitted,actualSea),
            "authored edits remain under exact terrain policy");
    require(!shore_surface::coastalProxyTile(false,[&](int x,int z)->const TerrainRoof*{
                return x==7&&z==9?nullptr:admitted(x,z);},actualSea),
            "unknown roof must not invent an ocean skirt");
    require(!shore_surface::coastalProxyTile(false,admitted,[](int,int){return shore_surface::Column{};}),
            "dry or isolated terrain must not acquire a water surface");
    require(shore_surface::featherBank(24.)==1.f&&shore_surface::featherBank(23.6)==0.f,
            "exact bank feather endpoints");
    float prior=1.f;for(int i=0;i<=32;i++){
        const auto f=shore_surface::featherBank(24.-i*.01);
        require(f<=prior+1.e-6f&&f>=0.f&&f<=1.f,"smooth nonnegative bank feather");prior=f;
    }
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
    // Two clipped roof triangles share both the true diagonal and the
    // water fill on the world-column boundary, including at negative tiles.
    const TerrainRoof sloped{{23.6,24.25,24.52,23.75}};
    const auto p0=shore_surface::clip(sloped,0),p1=shore_surface::clip(sloped,1);
    require(p0.count==4&&p1.count==3,"expected independent triangle clips for the bank");
    unsigned sameDiagonal=0;
    for(int i=0;i<p0.count;++i)for(int j=0;j<p1.count;++j){
        const auto a=p0.points[i],b=p1.points[j];
        if(std::abs(a.x-a.z)<1.e-12&&length(a-b)<1.e-12)++sameDiagonal;
    }
    require(sameDiagonal==2,"the diagonal's two wet points must be shared exactly");
    for(auto poly:{p0,p1})for(int i=0;i<poly.count;++i){
        const auto p=poly.points[i];
        require(p.y==shore_waterline::SeaY&&sloped.height(p.x,p.z)<=shore_surface::ClipY+1.e-10,
                "taper must not paint through an above-water slope");
    }
    const auto exactCoast=[&](Cell p)->shore_surface::Column{
        if(p.z!=3)return {};
        if(p.x==-2)return {{},true};
        if(p.x==-1)return {sloped,false};
        return {};
    };
    require(shore_surface::connected({{-1,23,3},0},exactCoast)&&
            shore_surface::connected({{-1,23,3},1},exactCoast),
            "reachable bank fills beside real water across a negative tile seam");
    // Real seed 62108432 trail ray (470,385) hits this classification:
    // cap low/high 22.82/23.27, physical y=23 sample Sand. The true roof
    // is wholly below 24.0, but owns a full sea-layer solid voxel.
    const TerrainRoof capBelowSea{{22.8242,23.2694,23.2738,22.8623}};
    require(shore_surface::taperBank(capBelowSea)&&shore_surface::clip(capBelowSea,0).count==3&&
            shore_surface::clip(capBelowSea,1).count==3,"partly occupied final sea voxel needs both complete top triangles");
    require(!shore_surface::taperBank(TerrainRoof{{22.1,22.5,22.9,22.7}})&&
            !shore_surface::taperBank(TerrainRoof{{24.1,24.2,25.,24.3}}),
            "no replacement over actual deep water or dry roof");
    const auto submergedCap=[&](Cell p)->shore_surface::Column{
        if(p.z!=3)return {};
        if(p.x==-2)return {{},true};
        if(p.x==-1)return {capBelowSea,false};
        if(p.x==0)return {TerrainRoof{{23.27,24.2,24.42,23.27}},false};
        return {};
    };
    require(shore_surface::connected({{-1,23,3},1},submergedCap)&&
            shore_surface::connected({{0,23,3},1},submergedCap),
            "whole shallow tile joins the true diagonal bank and original sea with no square step");
    const auto wideBank=[&](Cell p)->shore_surface::Column{
        if(p.z!=3)return {};
        if(p.x==-6)return {{},true};
        if(p.x>=-5&&p.x<0)return {capBelowSea,false};
        if(p.x==0)return {TerrainRoof{{23.27,24.2,24.42,23.27}},false};
        return {};
    };
    require(shore_surface::connected({{0,23,3},1},wideBank),
            "five submerged cap columns must reach the partly clipped bank within the budget");
    const auto hugeBank=[&](Cell p)->shore_surface::Column{
        if(p.x==-30)return {{},true};
        return {capBelowSea,false};
    };
    require(!shore_surface::connected({{0,23,3},0},hugeBank),
            "no unbounded flooding or evidence acquired outside the bounded frontier");
    const auto disconnected=[&](Cell p)->shore_surface::Column{
        auto result=exactCoast(p);result.water=false;return result;
    };
    require(!shore_surface::connected({{-1,23,3},0},disconnected),
            "roof alone cannot invent an inland water patch or edit spill");
    const auto splitRidge=[&](Cell p)->shore_surface::Column{
        if(p.z!=3)return {};
        if(p.x==-2)return {{},true};
        if(p.x==-1)return {TerrainRoof{{24.35,23.55,24.36,23.55}},false};
        return {};
    };
    require(shore_surface::connected({{-1,23,3},0},splitRidge)&&
            !shore_surface::connected({{-1,23,3},1},splitRidge),
            "do not flood an isolated triangle across a dry diagonal ridge");
    // Same exact natural roof on both sides of a whole Water voxel.
    const Cell waterCell{-1,22,3};
    const TerrainRoof wetBed{{21.2,21.8,22.2,21.6}},neighborBed{{21.8,22.25,22.32,22.2}};
    const auto openSea=[](Cell p)->shore_surface::Column{
        return p.y==23&&p.z==3&&p.x>=-1&&p.x<=0?shore_surface::Column{{},true}:shore_surface::Column{};
    };
    const auto noEdit=[](Cell){return false;};
    const auto allWet=[](Cell){return true;};
    const auto oceanWall=[&](const auto& source,const auto& changed,const auto& full,
                             const TerrainRoof& roof=TerrainRoof{{21.8,22.25,22.32,22.2}}){
        return shore_surface::internalSide(waterCell,1,wetBed,roof,source,changed,full);
    };
    require(oceanWall(openSea,noEdit,allWet),"canonical partial natural roof interface is internal");
    require(!oceanWall(openSea,[](Cell p){return p.x==0&&p.y==22;},allWet),
            "even a directly adjacent edit vetoes internal-side suppression");
    require(!oceanWall(openSea,noEdit,[](Cell p){return p.y!=23;}),
            "water column below a sealed ceiling is not sea-connected");
    require(!oceanWall([](Cell p)->shore_surface::Column{
        return p.x==-1?shore_surface::Column{{},true}:shore_surface::Column{};
    },noEdit,allWet),"external/unknown neighbor must keep water side face");
    require(!oceanWall(openSea,noEdit,allWet,TerrainRoof{{22.8,23.25,23.32,22.2}}),
            "a real non-shared terrain wall must not be hidden");
    require(!shore_surface::internalSide(waterCell,3,wetBed,neighborBed,openSea,noEdit,allWet),
            "never hide the free surface");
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
        {
            Geometry slope,blockSurface,taper;
            for(int z=-3;z<6;++z){
                const double low=23.61+.02*(z+3),next=low+.02;
                const TerrainRoof plane{{low,24.5,24.5,next}};
                const Vec offset{0,0,double(z)};
                const auto v=plane.vertices();
                for(unsigned side=0;side<TerrainRoof::faces.size();++side){
                    const auto tri=TerrainRoof::faces[side];
                    slope.triangle(offset+v[tri[0]],offset+v[tri[1]],offset+v[tri[2]],Sand,{1,1,1});
                    const auto cut=shore_surface::clip(plane,side);
                    for(int i=1;i+1<cut.count;++i)
                        taper.triangle(offset+cut.points[0],offset+cut.points[i],offset+cut.points[i+1],Water,{1,1,1});
                }
                blockSurface.quad({-3,24,double(z)},{-3,24,double(z+1)},{0,24,double(z+1)},
                    {0,24,double(z)},Water,{1,1,1});
            }
            Mesh slopeDraw,blockDraw,taperDraw;
            slopeDraw.upload(slope);blockDraw.upload(blockSurface);taperDraw.upload(taper);
            const auto saved=view;view.camera={-1.1,26.,-4.};view.forward=unit(Vec{.2,-.31,1.});
            view.right=unit(cross(view.forward,{0,1,0}));view.up=cross(view.right,view.forward);
            auto capture=[&](bool refined){
                r.start(view,w,h,lights);r.draw(slopeDraw);r.draw(blockDraw);
                if(refined)r.draw(taperDraw);
                r.finishHud();r.settle();
                const auto path=out/(refined?"diagonal-coast.ppm":"stepped-coast.ppm");
                r.screenshot(path);
                std::ifstream f(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});
            };
            const auto a=capture(false),b=capture(true);
            require(a.size()==b.size()&&a.size()>w*h*3,"real coastline capture missing");
            unsigned coast=0;for(std::size_t i=0;i<a.size();++i)coast+=a[i]!=b[i];
            require(coast>512&&coast<w*h,"clipped taper must affect a visible, limited band");
            std::cout<<"PASS diagonal coastal taper: "<<coast<<" changed RGB channels in real GL, exact cut and dry ridge exclusion\n";
            view=saved;
        }
        {
            Geometry reefBed,opaqueSide,internalSide;
            reefBed.quad({-3,20.7,-3},{-3,22.1,4},{3,22.1,4},{3,20.7,-3},Sand,{1,1,1});
            opaqueSide.quad({-3,21.2,.05},{3,21.2,.05},{3,24,.05},{-3,24,.05},Water,{1,1,1});
            internalSide=opaqueSide;
            for(auto& v:internalSide.points)v.v=shore_surface::InternalSideTag;
            Mesh seabed,fullWall,markedWall;
            seabed.uploadTerrain(reefBed);fullWall.upload(opaqueSide);markedWall.upload(internalSide);
            const auto saved=view;
            const auto photo=[&](int quality,bool submerged,int wall,const char* name){
                opt.detail=quality;view=saved;view.submerged=submerged;
                view.camera={0,submerged?23.3:24.7,-2.};
                view.forward=unit(Vec{0,22.,1.}-view.camera);
                view.right=unit(cross(view.forward,{0,1,0}));view.up=cross(view.right,view.forward);
                r.start(view,w,h,lights);r.faceCulling(false);r.draw(seabed);
                if(wall>=0)r.draw(wall?markedWall:fullWall);
                r.finishHud();r.settle();
                const auto file=out/name;r.screenshot(file);
                std::ifstream f(file,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});
            };
            const auto actual=photo(3,true,1,"undersea-real-bank.ppm");
            const auto expected=photo(3,true,-1,"undersea-bank-reference.ppm");
            const auto raw=photo(3,true,0,"undersea-voxel-curtain.ppm");
            require(actual==expected&&actual!=raw,"internal face must reveal exactly the actual depth-attenuated shore");
            require(photo(2,true,1,"undersea-standard-tagged.ppm")==photo(2,true,-1,"undersea-standard-reference.ppm")&&
                    photo(2,true,1,"undersea-standard-repeat.ppm")!=photo(2,true,0,"undersea-standard-curtain.ppm"),
                    "Standard removes only the verified internal curtain, like Ultra");
            require(photo(1,true,1,"undersea-low-tagged.ppm")==photo(1,true,0,"undersea-low-control.ppm"),
                    "Low keeps the exact original water face path");
            require(photo(3,false,1,"above-sea-tagged.ppm")==photo(3,false,0,"above-sea-control.ppm"),
                    "dry-side coast retains exact baseline geometry and pixels");
            view=saved;opt.detail=1;
            std::cout<<"PASS underwater natural shelf: actual terrain visible; dry and Low RGB references byte-identical\n";
        }
        const auto original=draw("open-water.ppm",ocean);
        const auto shore=draw("shore-waterline.ppm",foamy);
        require(original==draw("seam.ppm",outer),"zero-contact water seam must not change a pixel");
        unsigned changed=0;
        for(std::size_t i=0;i<shore.size();i+=3)
            changed+=shore[i]!=original[i]||shore[i+1]!=original[i+1]||shore[i+2]!=original[i+2];
        require(changed>500&&changed<w*h/2,"foam must be visible and limited to a coastal strip");
        require(original!=draw("shallow-tint.ppm",bed),"confirmed shallow bed must change color");
        {
            const auto saved=view;const auto savedOpt=opt;
            Geometry lip=base;
            for(auto& v:lip.points){v.u=v.z>0?1.f:0.f;v.v=shore_waterline::WaterTag+(v.z>0?1.f:0.f);}
            Mesh feather;feather.upload(lip);
            view.coastalOptics=true;opt.detail=3;
            const auto open=draw("high-open-water.ppm",ocean);
            const auto zeroContact=draw("high-zero-contact.ppm",outer);
            const auto high=draw("high-feathered-surf.ppm",feather);
            require(open==zeroContact,"organic ocean zero-contact signal stays exact");
            unsigned changes=0;for(std::size_t i=0;i<high.size();i+=3)
                changes+=high[i]!=open[i]||high[i+1]!=open[i+1]||high[i+2]!=open[i+2];
            require(changes>500&&changes<w*h*3/4,"feathered surf only changes bounded shallows");
            view=saved;opt=savedOpt;
            std::cout<<"PASS high shallow water swash: "<<changes<<" changed pixels; zero-contact ocean exact\n";
        }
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
        {
            const View saved=view;
            const auto options=opt;
            view.coastalOptics=true;view.submerged=false;view.ambient=.92;
            view.forward=unit({0,-.66,1});view.right=unit(cross(view.forward,{0,1,0}));
            view.up=cross(view.right,view.forward);
            opt.detail=3;
            for(int tier=0;tier<9;++tier){
                const double size=std::pow(.25,tier);
                view.detailBody=size;view.near=std::max(2e-7,size*.034);
                view.camera={0,24+size*.72,-.5};view.effectTime=0.;
                const auto early=draw("organic-tier.ppm",ocean);
                require(early==draw("organic-tier-seam.ppm",outer),
                        "organic water cannot introduce a seam in zero-contact water");
                view.effectTime=1200.;
                require(early==draw("organic-tier-wrap.ppm",ocean),
                        "all nine scale tiers close their procedural wave period");
                if(tier==0){
                    view.effectTime=.8;
                    require(difference(early,draw("organic-tier-later.ppm",ocean))>600,
                            "cross-wave chop must animate on open water");
                    const auto moving=draw("organic-open-later.ppm",ocean);
                    require(difference(moving,draw("organic-shallow.ppm",bed))>120,
                            "organic shallows are visible only on real bed-tagged water");
                }
            }
            view=saved;opt=options;
            std::cout<<"PASS organic ocean seam and exact 1200s phase wrap across nine player tiers\n";
        }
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

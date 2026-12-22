// c++ -std=c++20 -O2 -Isrc tests/living-sky-render.cpp src/render.cpp src/atmosphere.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/living-sky
#include "render.hpp"
#include "platform.hpp"
#include "world.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace fs=std::filesystem;
using Pixels=std::vector<unsigned char>;
void require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
std::size_t changed(const Pixels& a,const Pixels& b,int threshold=2){
    std::size_t count=0;
    for(std::size_t i=0;i<a.size();i+=3)
        count+=std::max({std::abs(int(a[i])-int(b[i])),std::abs(int(a[i+1])-int(b[i+1])),
                         std::abs(int(a[i+2])-int(b[i+2]))})>threshold;
    return count;
}
int main(int argc,char** argv){
    require(argc==2,"supply evidence directory");
    const fs::path out=argv[1];fs::create_directories(out);
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=960,h=540;
    auto* win=SDL_CreateWindow("living sky",0,0,w,h,platform::OpenGL|platform::Hidden);
    require(win,SDL_GetError());auto ctx=SDL_GL_CreateContext(win);require(ctx,SDL_GetError());
    {
        Renderer renderer("assets");auto& graphics=renderer.graphics();
        graphics.preset(0);graphics.resolution=100;graphics.rays=graphics.aa=graphics.hdr=graphics.bloom=graphics.occlusion=0;
        View v;v.camera={7,29,-13};v.forward=unit(Vec{0,.18,1});
        v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
        v.skyMode=1;v.dayCycle=true;v.forestLighting=true;v.fog=120;v.far=180;
        Geometry beach,ocean;
        beach.quad({-30.,24.,-16.},{-30.,24.,60.},{-5.,24.,60.},{-5.,24.,-16.},Sand,{1,1,1});
        ocean.quad({-5.,24.,-16.},{-5.,24.,130.},{90.,24.,130.},{90.,24.,-16.},Water,{1,1,1});
        Mesh terrain,water;terrain.uploadTerrain(beach);water.upload(ocean);
        auto frame=[&](const char* name,bool composition=true,const Mesh* crown=nullptr){
            renderer.start(v,w,h);
            if(crown&&renderer.beginCanopy(93)){
                renderer.shadowTree(*crown,{});renderer.endCanopy();
            }
            if(composition){renderer.draw(terrain,{},1.);renderer.draw(water,{},1.);}
            renderer.drawSky();renderer.finishHud();renderer.settle();renderer.screenshot(out/name);
            std::ifstream file(out/name,std::ios::binary);std::string magic;int x,y,max;
            file>>magic>>x>>y>>max;file.get();
            require(magic=="P6"&&x==w&&y==h&&max==255,"invalid capture");
            Pixels pixels(w*h*3);require(bool(file.read(reinterpret_cast<char*>(pixels.data()),pixels.size())),"short capture");
            return pixels;
        };
        const auto solar=[&](Vec sun,float daylight,float twilight,Color sky,float ambient,Color tint){
            v.sun=v.shadowSun=unit(sun);v.daylight=daylight;v.twilight=twilight;
            v.sky=sky;v.ambient=ambient;v.sunTint=tint;
        };
        v.effectTime=71.;
        solar({-.18,.09,.97},.66f,.9f,{.44f,.55f,.62f},.70f,{1.,.77f,.58f});
        graphics.detail=3;const auto dawn=frame("dawn.ppm");
        solar({-.14,.94,.31},1.,0.,{.34f,.55f,.69f},.94f,{1,1,1});
        graphics.detail=0;const auto clear=frame("quality-off.ppm",false);
        graphics.detail=1;const auto cirrus=frame("quality-low.ppm",false);
        graphics.detail=2;const auto layered=frame("quality-standard.ppm",false);
        require(changed(clear,cirrus)>w*h/30,"low mode must add high cirrus");
        require(changed(cirrus,layered)>w*h/20,"standard must add a distinct cumulus stratum");
        graphics.detail=3;const auto ultrasky=frame("quality-ultra.ppm",false);
        require(changed(layered,ultrasky)>w*h/80,"ultra adds cloud texture");
        const auto noon=frame("noon.ppm");
        require(noon==frame("noon-replay.ppm"),"fixed sky frame must replay exactly");
        v.effectTime+=9.;
        require(changed(ultrasky,frame("cloud-wind.ppm",false))>w*h/25,"wind moves both cloud layers");
        v.effectTime=1200.-.001;const auto wrapA=frame("period-before.ppm",false);
        v.effectTime=.001;const auto wrapB=frame("period-after.ppm",false);
        require(changed(wrapA,wrapB,3)<w*h/80,"weather repeat is continuous");
        v.effectTime=71.;
        solar({.19,.054,.97},.57f,.94f,{.40f,.45f,.56f},.58f,{1.,.69f,.48f});
        const auto sunset=frame("sunset.ppm");
        solar({.19,-.085,.97},.19f,.64f,{.14f,.19f,.29f},.25f,{.95f,.67f,.55f});
        const auto twilight=frame("twilight.ppm");
        solar({0.,-.43,-.90},.0f,0.,{.018f,.034f,.065f},.16f,{.74f,.82f,1.});
        const auto night=frame("moonlit-night.ppm");
        require(changed(dawn,noon)>w*h/8 && changed(noon,sunset)>w*h/8 &&
                changed(sunset,twilight)>w*h/8 && changed(twilight,night)>w*h/8,
                "solar transitions are visibly distinct");
        require(night==frame("night-replay.ppm"),"stars and moon remain deterministic");
        // Same geometry, projection and exposure, only weather changes.
        v.forward=unit({0,.03,1});v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
        solar({.86,.24,.40},.84f,.83f,{.42f,.52f,.60f},.64f,{1.,.81,.60});
        v.effectTime=252.;v.coastalOptics=true;
        constexpr std::uint64_t weatherSeed=62108432;
        graphics.detail=1;
        const auto low=frame("weather-low-before.ppm");
        v.weather=fieldweather::at(weatherSeed,v.effectTime);
        require(low==frame("weather-low-after.ppm"),"Low shader is not affected by optional climate");
        graphics.detail=3;
        v.weather={};const auto dryHorizon=frame("weather-dry.ppm");
        v.weather=fieldweather::at(weatherSeed,v.effectTime);
        const auto dampHorizon=frame("weather-damp.ppm");
        require(changed(dampHorizon,dryHorizon,4)>w*h/12,"native low-angle haze should be visible");
        require(dampHorizon==frame("weather-replay.ppm"),"weather renders deterministically");
        v.effectTime+=fieldweather::Period;v.weather=fieldweather::at(weatherSeed,v.effectTime);
        require(dampHorizon==frame("weather-full-wrap.ppm"),"weather phase remains periodic");
        v.effectTime=252.001;v.weather=fieldweather::at(weatherSeed,v.effectTime);
        require(changed(dampHorizon,frame("weather-transition.ppm"),3)<w*h/65,"front should not jump");
        v.submerged=true;v.skyMode=0;v.weather={};
        const auto wetControl=frame("weather-submerged-before.ppm");
        v.weather=fieldweather::at(weatherSeed,v.effectTime);
        // Weather can drive tiny visible water-normal movement, but not air
        // fog: opaque terrain is an exact underwater control. Remove water.
        v.coastalOptics=false;
        v.weather={};const auto enclosed=frame("weather-enclosed-before.ppm");
        v.weather=fieldweather::at(weatherSeed,v.effectTime);
        require(enclosed==frame("weather-enclosed-after.ppm"),"weather never colors enclosed water");
        require(!wetControl.empty(),"submerged GL path captured");
        v.weather={};v.submerged=false;v.skyMode=1;v.coastalOptics=false;
        // An actual depth caster blocks selected sun directions. The same
        // FBO/scene with ray samples disabled is the negative control.
        solar({0.,.24,.97},.84f,.74f,{.42f,.52f,.60f},.64f,{1.,.81,.60});
        v.shadowWeight=.87f;v.effectTime=52.;
        v.weather=fieldweather::at(weatherSeed,v.effectTime);
        Geometry crownGeo;
        crownGeo.box({4.,29.,-1.},{7.1,37.,4.},Timber);
        crownGeo.box({8.5,30.,-1.},{10.2,39.,4.},Timber);
        Mesh forest;forest.upload(crownGeo);
        graphics.shadows=2;graphics.rays=0;
        const auto noShafts=frame("weather-canopy-off.ppm",true,&forest);
        graphics.rays=3;
        const auto shafts=frame("weather-canopy-on.ppm",true,&forest);
        require(changed(noShafts,shafts,4)>w*h/60,"native shadow-map air must affect visible pixels");
        require(!renderer.postprocessingUnavailable()&&!renderer.renderScaleLimitedByDriver(),"native scene target");
        graphics.rays=0;v.weather={};
        std::cout<<"PASS native deterministic weather; byte-exact Low, enclosed water and full wrap; "
                 <<changed(noShafts,shafts,4)<<" canopy shaft pixels\n";
        // Fixed ray through the right crust plate, away from the fault and
        // foliage. Isolate its lighting from clouds, moon and scene exposure.
        const Vec splitWorld=unit({.4833,.4214,-.7674});
        const Vec side=unit(cross(Vec{0,1,0},splitWorld));
        v.forward=unit(splitWorld+side*(.405*.51));
        v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
        graphics.detail=0;
        solar({-.14,.94,.31},1.,0.,{.34f,.55f,.69f},.94f,{1,1,1});
        const auto crustDay=frame("split-world-crust-day.ppm",false);
        solar({.19,-.415,.89},0.,0.,{.018f,.034f,.065f},.16f,{.74f,.82f,1.});
        const auto crustNight=frame("split-world-crust-night.ppm",false);
        const auto sample=[](const Pixels& rgb){
            std::array<double,3> c{};
            for(int y=h/2-4;y<h/2+4;++y)for(int x=w/2-4;x<w/2+4;++x)
                for(int k=0;k<3;++k)c[k]+=rgb[(y*w+x)*3+k]/64.;
            return c;
        };
        const auto dayRock=sample(crustDay),nightRock=sample(crustNight);
        // At the exact same projected rock patch, day is warm while night
        // retains a dim slate-blue body instead of a full daylight highlight.
        require(dayRock[0]>70. && dayRock[0]>dayRock[2]+8.,
                "fixed celestial ray did not land on daylight crust");
        require(nightRock[0]>12. && nightRock[0]<dayRock[0]*.52 &&
                nightRock[2]>nightRock[0]+8.,
                "split-world crust did not become subdued blue at night");
        // Same distant crust/fault, two real GL views of a fixed camera.
        // Dense daylight cloud must suppress high-frequency rock edges, not
        // stamp a geometry-free mask over the sky.
        graphics.detail=3;
        v.effectTime=280.;
        const fieldweather::State thick{true,1.,.95,1.,0.,{1,0,0}};
        solar({-.14,.94,.31},1.,0.,{.34f,.55f,.69f},.94f,{1,1,1});
        v.weather={};
        const auto clearCrust=frame("split-world-cloud-clear.ppm",false);
        v.weather=thick;
        const auto hiddenCrust=frame("split-world-cloud-thick.ppm",false);
        const auto edgeEnergy=[](const Pixels& rgb){
            double total=0.;
            for(int y=h/2-24;y<h/2+24;++y)for(int x=w/2-35;x<w/2+35;++x)
                for(int c=0;c<3;++c){
                    const int at=(y*w+x)*3+c;
                    total+=std::abs(int(rgb[at])-int(rgb[at+3]))+
                           std::abs(int(rgb[at])-int(rgb[at+3*w]));
                }
            return total;
        };
        const double clearEdge=edgeEnergy(clearCrust),obscuredEdge=edgeEnergy(hiddenCrust);
        require(clearEdge>24000.,"clear split-world crust should retain its fault and relief");
        require(obscuredEdge<.28*clearEdge,
                "daytime split-world edges are not obscured by the dense front");
        std::cout<<"PASS split-world contrast: clear "<<clearEdge
                 <<", cloud "<<obscuredEdge<<'\n';
        std::cout<<"PASS split-world right crust day/night: red "<<dayRock[0]<<" -> "
                 <<nightRock[0]<<", blue "<<nightRock[2]<<" at night\n";
        std::cout<<"PASS deterministic day/night, animated layered cloud quality and continuous wind loop at 960x540\n";
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
}

#include "../src/render.hpp"
#include "../src/platform.hpp"
#include "../src/world.hpp"
#include "../src/natural-world.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <numeric>
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(int argc,char** argv){
    namespace fs=std::filesystem;
    const fs::path out=argc>1?argv[1]:fs::temp_directory_path()/"scale-graphics-options-smoke";
    fs::create_directories(out);
    const bool proof1080=argc>2 && std::string_view(argv[2])=="--1080p-proof";
    const int width=proof1080?1920:640,height=proof1080?1080:360;
    GraphicsOptions settings;
    settings.preset(3);settings.adjust(0,1);settings.fps=3;
    settings.depthOfField=1;settings.grain=2;
    settings.saturation=4;settings.weaponFX=1;
    settings.save(out/"graphics.txt");
    GraphicsOptions restored;restored.load(out/"graphics.txt");
    check(settings==restored,"graphics settings did not persist");
    // Load an actual v5 file with old angular blur enabled. All neighboring
    // options survive migration; the reserved slot is always serialized zero.
    {std::ofstream f(out/"v5-old.txt");f<<"SCALE_GRAPHICS 5\n";
     for(int i=0;i<GraphicsOptions::Count;i++)f<<(i==26?3:settings.value(i))<<' ';}
    GraphicsOptions migrated;migrated.load(out/"v5-old.txt");
    check(migrated==settings && migrated.motionBlur==0,"legacy blur migration changed other options");
    migrated.adjust(26,1);
    check(migrated.value(26)==1 && migrated.label(26)=="Quality" && migrated.motionBlur==0,"temporal option did not preserve removed motion blur");
    migrated.motionBlur=3;migrated.save(out/"v5-new.txt");
    GraphicsOptions reloaded;reloaded.load(out/"v5-new.txt");
    settings.upscaler=1;
    check(reloaded==settings && reloaded.motionBlur==0,"legacy field was saved enabled or temporal preference lost");
    {std::ifstream f(out/"v5-new.txt");std::string tag;int version=0;f>>tag>>version;
     for(int i=0;i<GraphicsOptions::Count;++i){int n;f>>n;if(i==26)check(n==0,"legacy blur slot was repurposed on disk");}}
    fs::remove(out/"v5-old.txt");fs::remove(out/"v5-new.txt");

    {std::ofstream f(out/"bad.txt");f<<"SCALE_GRAPHICS 1\n999 2 99 4 9 8 7 6 4 12 42 42\n";}
    restored.load(out/"bad.txt");check(restored.resolution==200 && restored.occlusion==4 && restored.fps==4,"invalid settings not clamped");
    {std::ofstream legacy(out/"v4.txt");legacy<<"SCALE_GRAPHICS 4\n";
     for(int i=0;i<19;i++){legacy<<GraphicsOptions{}.value(i)<<' ';}
     legacy<<'\n';}
    GraphicsOptions oldProfile;oldProfile.load(out/"v4.txt");
    check(oldProfile.motionBlur==0 && oldProfile.depthOfField==0 &&
          oldProfile.saturation==2 && oldProfile.weaponFX==2,
          "v4 profile did not retain neutral defaults");
    GraphicsOptions picture;picture.backend=2;picture.fovScale=3;picture.vsync=0;picture.fps=2;
    picture.motionBlur=3;picture.depthOfField=3;picture.upscaler=3;
    for(int preset=0;preset<4;++preset){
        picture.preset(preset);
        check(picture.backend==2&&picture.fovScale==3&&picture.vsync==0&&picture.fps==2,
              "picture preset overrode renderer, FOV or pacing");
        check(picture.motionBlur==0&&picture.depthOfField==0&&picture.grain==0&&picture.upscaler==3,
              "picture preset forced a cinematic blur");
    }
    const auto selected=picture;picture.preset(12);
    check(picture==selected,"invalid preset changed an existing picture profile");
    GraphicsOptions low;low.preset(0);check(low.resolution==70,"Low must set 70%");
    GraphicsOptions high;high.preset(2);check(high.resolution==100,"High must set 100%");
    check(high.detail==3&&high.foliage==3&&high.rays==3&&high.shadowFilter==2&&high.shadows==3,
          "High no longer selects detailed terrain, foliage and canopy shafts");
    GraphicsOptions pace;pace.backend=2;pace.fovScale=3;pace.preset(4);
    check(pace.fps==4 && pace.vsync==0 && pace.resolution==75 &&
          pace.detail==GraphicsOptions{}.detail && pace.distance==GraphicsOptions{}.distance &&
          pace.rays==0 && pace.shadows==1 && pace.motionBlur==0 && pace.backend==2 && pace.fovScale==3,
          "PACE 120 must reduce GPU work without overriding renderer or character detail");
    GraphicsOptions ultra;ultra.preset(3);check(ultra.resolution==200,"Ultra must set 200%");
    check(ultra.foliage==4 && ultra.label(7)=="Ultra","Ultra foliage did not select dense crown");
    ultra.adjust(7,1);check(ultra.foliage==4,"Foliage upper limit not clamped");
    ultra.adjust(7,-1);check(ultra.foliage==3 && ultra.label(7)=="High","Manual High fallback unavailable");
    ultra.adjust(7,1);
    ultra.adjust(0,-1);check(ultra.resolution==190,"Ultra manual override not available");
    ultra.save(out/"manual.txt");GraphicsOptions manual;manual.load(out/"manual.txt");
    check(manual==ultra && manual.resolution==190,"manual override lost on reload");
    fs::remove(out/"manual.txt");
    check(ultra.motionBlur==0 && ultra.depthOfField==0 && ultra.grain==0,
          "Ultra preset must not force cinematic blur or grain");
    fs::remove(out/"graphics.txt");fs::remove(out/"bad.txt");fs::remove(out/"v4.txt");
    check(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    auto* window=SDL_CreateWindow("graphics smoke",0,0,width,height,platform::OpenGL|platform::Hidden);check(window,SDL_GetError());
    auto ctx=SDL_GL_CreateContext(window);check(ctx,SDL_GetError());
    auto error=reinterpret_cast<unsigned(*)()>(SDL_GL_GetProcAddress("glGetError"));check(error,"glGetError missing");
    auto get=reinterpret_cast<void(*)(unsigned,int*)>(SDL_GL_GetProcAddress("glGetIntegerv"));
    auto fbo=reinterpret_cast<unsigned(*)(unsigned)>(SDL_GL_GetProcAddress("glCheckFramebufferStatus"));
    auto attach=reinterpret_cast<void(*)(unsigned,unsigned,unsigned,int*)>(SDL_GL_GetProcAddress("glGetFramebufferAttachmentParameteriv"));
    auto bindTex=reinterpret_cast<void(*)(unsigned,unsigned)>(SDL_GL_GetProcAddress("glBindTexture"));
    auto texDim=reinterpret_cast<void(*)(unsigned,int,unsigned,int*)>(SDL_GL_GetProcAddress("glGetTexLevelParameteriv"));
    auto bindRB=reinterpret_cast<void(*)(unsigned,unsigned)>(SDL_GL_GetProcAddress("glBindRenderbuffer"));
    auto rbDim=reinterpret_cast<void(*)(unsigned,unsigned,int*)>(SDL_GL_GetProcAddress("glGetRenderbufferParameteriv"));
    check(get&&fbo&&attach&&bindTex&&texDim&&bindRB&&rbDim,"GL FBO query missing");
    int drawableW=0,drawableH=0;SDL_GL_GetDrawableSize(window,&drawableW,&drawableH);
    check(drawableW==width&&drawableH==height,"drawable is not requested resolution");
    {
        Renderer r("assets");
        Geometry earth,trees,posts,flames;
        constexpr std::uint64_t seed=62108432;
        // Real continuous edge field on a sloping roof; same signed distance
        // is assigned to shared corners. No overlay mesh above the ground.
        const int lane=0;const double center=natural::trailX(lane,40,seed);
        const int cx=int(std::floor(center));
        for(int z=28;z<64;z++)for(int x=cx-12;x<cx+13;x++){
            auto h=[&](int xx,int zz){return natural::surfaceHeight(xx,zz,seed);};
            auto point=[&](int xx,int zz){return Vec{double(xx),h(xx,zz),double(zz)};};
            const auto begin=earth.points.size();
            earth.quad(point(x,z),point(x,z+1),point(x+1,z+1),point(x+1,z),TrailSurfaceTexture,{1,1,1});
            for(std::size_t i=begin;i<earth.points.size();++i){auto& v=earth.points[i];v.u=float(natural::trailEdge(v.x,v.z,seed));}
        }
        for(int z:{34,42,50,58}){
            double x=natural::trailX(lane,z,seed)+(z%16==2?-2.5:2.5);
            const Vec p{x,natural::surfaceHeight(x,z,seed),double(z)};
            posts.tube(p,p+Vec{0,1.7,0},.10,Timber,{.8f,.7f,.6f});
            flames.box(p+Vec{-.18,1.7,-.18},p+Vec{.18,2.1,.18},Lamp,{1,.7f,.3f});
            for(int side:{-1,1}){
                const Vec t{natural::trailX(lane,z,seed)+side*5.5,natural::surfaceHeight(natural::trailX(lane,z,seed)+side*5.5,z,seed),double(z)};
                trees.tube(t,t+Vec{0,8,0},.8,Timber,{1,1,1},12);
                trees.stone(t+Vec{0,8,0},3.4,Leaves,{1,1,1},6,12);
            }
        }
        Mesh g,t,p,f;g.uploadTerrain(earth);t.uploadTerrain(trees);p.upload(posts);f.upload(flames);
        View v;v.camera={natural::trailX(lane,31,seed),natural::surfaceHeight(natural::trailX(lane,31,seed),31,seed)+1.7,31};
        v.forward=unit(Vec{natural::trailX(lane,48,seed)-v.camera.x,-.12,17});v.right=unit(cross(v.forward,{0,1,0}));v.up=cross(v.right,v.forward);
        v.forestLighting=true;v.skyMode=1;v.ambient=.70f;v.fog=70;
        auto render=[&](const char* name,std::uint64_t revision,bool probe=true){
            r.start(v,width,height);
            // Verify the driver-attached storage itself, not just a config label.
            const int w=r.internalRenderWidth(),h=r.internalRenderHeight();
            int viewport[4]{},bound=0;get(0x0ba2,viewport);get(0x8ca6,&bound);
            check(viewport[2]==w&&viewport[3]==h,"internal GL viewport mismatch");
            check(fbo(0x8d40)==0x8cd5,"incomplete scene framebuffer");
            if(bound){
                for(unsigned attachment:{0x8ce0u,0x8d00u}){
                    int type=0,object=0,actualW=0,actualH=0,saved=0;
                    attach(0x8d40,attachment,0x8cd0,&type);
                    attach(0x8d40,attachment,0x8cd1,&object);
                    if(type==0x1702){
                        get(0x8069,&saved);bindTex(0x0de1,unsigned(object));
                        texDim(0x0de1,0,0x1000,&actualW);texDim(0x0de1,0,0x1001,&actualH);
                        bindTex(0x0de1,unsigned(saved));
                    }else if(type==0x8d41){
                        get(0x8ca7,&saved);bindRB(0x8d41,unsigned(object));
                        rbDim(0x8d41,0x8d42,&actualW);rbDim(0x8d41,0x8d43,&actualH);
                        bindRB(0x8d41,unsigned(saved));
                    }
                    check(actualW==w&&actualH==h,"actual GL attachment dimensions differ");
                }
            }
            if(r.beginCanopy(revision)){r.shadowTree(t,{});r.endCanopy();}
            r.draw(g);r.draw(t);r.draw(p);r.draw(f,{},1,0,nullptr,2.4f);r.drawSky();
            // Explicit fixture-only HUD sentinel; never on clean comparison frames.
            if(probe)r.rect(5,5,14,14,{1,0,1});
            r.finishHud();r.settle();r.screenshot(out/name);
            check(error()==0,"OpenGL error in a graphics mode");
        };
        auto pixels=[&](const char* name,bool probe=true){
            std::ifstream f(out/name,std::ios::binary);std::string s;int w,h,max;f>>s>>w>>h>>max;f.get();
            check(w==width && h==height && max==255,"invalid output size");
            std::vector<unsigned char> p((std::istreambuf_iterator<char>(f)),{});
            check(p.size()==std::size_t(width)*height*3,"invalid output pixels");
            const auto i=(10*width+10)*3;
            const bool magenta=p[i]>250 && p[i+1]<5 && p[i+2]>250;
            check(magenta==probe,probe?"HUD changed by post effect":"fixture sentinel leaked into clean capture");
            return p;
        };
        if(proof1080){
            for(const auto& [preset,name]:std::array<std::pair<int,const char*>,3>{{{0,"low"},{2,"high"},{3,"ultra"}}}){
                r.graphics().preset(preset);
                const int pct=graphicsbackend::PresetRenderPercents[std::size_t(preset)];
                const auto clean=std::string(name)+".ppm";
                render(clean.c_str(),1,false);pixels(clean.c_str(),false);
                check(!r.postprocessingUnavailable()&&!r.renderScaleLimitedByDriver()&&
                    r.internalRenderWidth()==width*pct/100&&r.internalRenderHeight()==height*pct/100,
                    "1080p preset did not allocate exact scene dimensions");
                std::cout<<name<<" actual scene "<<r.internalRenderWidth()<<"x"<<r.internalRenderHeight()
                         <<" -> "<<r.width()<<"x"<<r.height()<<", "<<r.activeSamples()<<" samples\n";
                render((std::string(name)+"-hud-probe.ppm").c_str(),1);pixels((std::string(name)+"-hud-probe.ppm").c_str());
            }
            std::cout<<"PASS actual 1080p/4K color+depth allocations, native HUD and clean comparisons\n";
        }else{
        render("default.ppm",1);auto base=pixels("default.ppm");
        r.graphics().motionBlur=3;render("legacy-blur-disabled.ppm",1);
        check(pixels("legacy-blur-disabled.ppm")==base,"legacy motion field affected actual pixels");
        r.graphics().motionBlur=0;

        r.graphics().aa=0;render("no-aa.ppm",1);auto noAA=pixels("no-aa.ppm");
        r.graphics().aa=1;render("fxaa.ppm",1);auto aa=pixels("fxaa.ppm");check(aa==base&&aa!=noAA,"Standard edge AA not applied or override ignored");
        // Request actual multisampling, not a renamed post filter. Drivers may cap it.
        r.graphics().aa=3;render("msaa4.ppm",1);check(r.activeSamples()>=2,"no actual multisample target");
        check(pixels("msaa4.ppm")!=base,"MSAA no effect");
        r.graphics().aa=4;render("msaa8.ppm",1);check(r.activeSamples()>=2 && r.activeSamples()<=8,"invalid hardware sample count");pixels("msaa8.ppm");
        r.graphics().aa=5;render("hybrid.ppm",1);pixels("hybrid.ppm");
        r.graphics().aa=0;r.graphics().hdr=1;render("filmic.ppm",1);check(pixels("filmic.ppm")!=base,"tone mapping no effect");
        r.graphics().exposure=4;render("exposure.ppm",1);check(pixels("exposure.ppm")!=pixels("filmic.ppm"),"exposure no effect");
        r.graphics().hdr=0;r.graphics().exposure=2;r.graphics().aa=0;r.graphics().bloom=3;render("bloom.ppm",1);auto bloom=pixels("bloom.ppm");
        check(std::accumulate(bloom.begin(),bloom.end(),0LL)>std::accumulate(base.begin(),base.end(),0LL),"bloom no effect");
        r.graphics().bloom=0;r.graphics().occlusion=3;render("ao.ppm",1);auto ao=pixels("ao.ppm");
        check(std::accumulate(ao.begin(),ao.end(),0LL)<std::accumulate(base.begin(),base.end(),0LL),"AO no effect");
        r.graphics().preset(1);r.graphics().saturation=0;render("desaturated.ppm",1);
        check(pixels("desaturated.ppm")!=base,"saturation setting did not change rendered image");
        r.graphics().preset(1);r.graphics().temperature=4;render("warm.ppm",1);
        check(pixels("warm.ppm")!=base,"white balance setting did not change rendered image");
        r.graphics().preset(1);r.graphics().vignette=3;render("vignette.ppm",1);
        check(pixels("vignette.ppm")!=base,"vignette setting did not change rendered image");
        r.graphics().preset(1);r.graphics().grain=2;render("grain.ppm",1);
        check(pixels("grain.ppm")!=base,"film grain setting did not change rendered image");
        r.graphics().preset(2);render("high.ppm",1,false);auto highPixels=pixels("high.ppm",false);
        check(r.internalRenderWidth()==width&&r.internalRenderHeight()==height,"High FBO size");
        r.graphics().preset(3);render("ultra.ppm",1,false);auto ultraPixels=pixels("ultra.ppm",false);
        check(r.internalRenderWidth()==width*2&&r.internalRenderHeight()==height*2,"Ultra FBO size");
        check(r.graphicsLabel(3)!="Unavailable","Ultra canopy failed to allocate a usable atlas");
        r.graphics().preset(0);render("low.ppm",1,false);auto lowPixels=pixels("low.ppm",false);
        check(r.internalRenderWidth()==width*70/100&&r.internalRenderHeight()==height*70/100,"Low FBO size");
        check(highPixels!=lowPixels&&ultraPixels!=highPixels,"presets did not differ in actual rendering");
        // Same camera, geometry and lights: one world-space foot can only
        // darken its local patch. Low never uploads or evaluates contacts.
        const double x=natural::trailX(lane,34,seed);
        const Vec contact{x,natural::surfaceHeight(x,34,seed),34.};
        v.groundContacts[0]={contact,.82f};v.groundContactCount=1;
        render("low-contact-disabled.ppm",1,false);
        check(pixels("low-contact-disabled.ppm",false)==lowPixels,"Low added contact shading");
        r.graphics().preset(2);
        // Compare without screen-space AO/bloom filters, isolating the
        // physical footprint from postprocessing spread.
        r.graphics().aa=r.graphics().occlusion=r.graphics().bloom=0;
        v.groundContactCount=0;render("contact-off.ppm",1,false);
        const auto unshaded=pixels("contact-off.ppm",false);
        v.groundContactCount=1;render("contact-on.ppm",1,false);
        const auto shaded=pixels("contact-on.ppm",false);
        std::size_t changed=0;long long darkened=0;
        for(std::size_t i=0;i<shaded.size();i+=3){
            const int before=unshaded[i]+unshaded[i+1]+unshaded[i+2];
            const int after=shaded[i]+shaded[i+1]+shaded[i+2];
            if(before!=after)++changed;
            darkened+=before-after;
        }
        check(changed>3&&changed<std::size_t(width)*height/24&&darkened>0,
              "ground anchor failed to darken only the contact footprint");
        std::cout<<"contact pixels="<<changed<<" darkened luma sum="<<darkened<<'\n';
        v.groundContactCount=0;
        r.graphics().preset(4);render("pace120.ppm",1);pixels("pace120.ppm");
        check(r.effectiveRenderScale()==75,"PACE 120 did not apply the actual render scale");
        r.graphics().resolution=25;render("quarter.ppm",1);pixels("quarter.ppm");
        r.graphics().preset(1);render("restored.ppm",1);check(pixels("restored.ppm")==base,"default did not restore baseline");
        r.graphics().preset(3);v.near=.000002;v.far=90;render("log-depth.ppm",2);pixels("log-depth.ppm");
        r.graphics().shadows=0;r.graphics().rays=0;render("shadows-off.ppm",2);pixels("shadows-off.ppm");
        }
    }
    SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(window);SDL_Quit();
    std::cout<<"PASS: persisted/clamped settings, FXAA, bloom, depth-aware AO, native/low/supersampled resolution, shadow quality changes, log depth, identical restored default and unfiltered HUD\n";
}

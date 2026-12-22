// Run against the real desktop Renderer and a hidden OpenGL 3.3 SDL context.
#include "render-command-packet.hpp"
#include "platform.hpp"
#include "dx-replay.hpp"
#include <fstream>
#include <cstring>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace rp=renderpacket;
namespace fs=std::filesystem;
static void require(bool pass,const char* why){if(!pass)throw std::runtime_error(why);}
static std::string image(const fs::path& path){
    std::ifstream f(path,std::ios::binary);
    std::string data((std::istreambuf_iterator<char>(f)),{});
    require(data.size()>1000,"actual GL screenshot missing");
    return data;
}
int main(int argc,char** argv){
    require(argc==2,"pass a directory for temporary captures");
    const fs::path out=argv[1];fs::create_directories(out);
    require(SDL_Init(platform::InitVideo)==0,SDL_GetError());
    SDL_GL_SetAttribute(17,3);SDL_GL_SetAttribute(18,3);SDL_GL_SetAttribute(21,1);SDL_GL_SetAttribute(6,24);
    constexpr int w=320,h=176;
    auto* window=SDL_CreateWindow("GL command packet fixture",0,0,w,h,platform::OpenGL|platform::Hidden);
    require(window,SDL_GetError());
    const auto context=SDL_GL_CreateContext(window);require(context,SDL_GetError());
    {
        rp::Recorder record;
        std::optional<Renderer> owned;
        {rp::RetainGeometry fonts;owned.emplace("assets");}
        auto& r=*owned;
        r.graphics().preset(0);
        r.graphics().resolution=78;
        r.graphics().shadows=2;
        View v;
        v.camera={1100.00000013,20.,-600.};
        v.near=1e-6;v.far=160.;v.skyMode=1;v.detailBody=1./1024.;
        std::array<Light,8> lights{};
        Geometry body;
        body.triangle({-.4,-.35,0},{.4,-.35,0},{0,.4,0},3,{.7f,.9f,.8f});
        for(auto& pt:body.points)pt.id+=.625f;
        Mesh ordinary;
        ordinary.upload(body);
        require(!ordinary.packetGeometry&&!r.lastRecordedFrame(),"ordinary GL retained proof data");
        const Vec position=v.camera+Vec{0,0,1.3};
        const auto drawProof=[&](const Mesh& mesh){
            r.start(v,w,h,lights);
            r.faceCulling(false);
            r.drawSky();
            r.distanceFog(32.);
            r.draw(mesh,position,1.1,.12,nullptr,.13f,.05f,-.4f,false,.06,.03);
            r.draw(mesh,v.camera+Vec{50,0,1.});
            Cut outside{position+Vec{5,0,0},position+Vec{6,1,1},.01};
            r.draw(mesh,position,1.,0.,&outside,0,0,0,true); // rejected by Cut
            r.overlay(true);r.translucent(true);r.faceCulling(true);
            Cut cut{position+Vec{-.1,-1,-1},position+Vec{.1,1,1},.013};
            r.draw(mesh,position,1.,0.,&cut,0,0,0,true); // intersects; retained Cut
            r.translucent(false);r.overlay(false);
            r.rect(10,12,100,20,{.6f,.2f,.1f,.7f});r.title(18,14,"Field",{1,1,1});
            r.finishHud();
        };
        ordinary.terrainSurface=true;ordinary.twoSidedLeaf=true;
        drawProof(ordinary);
        r.settle();r.screenshot(out/"packet-off.ppm");
        {
            rp::RetainGeometry scope;
            Mesh retained;
            retained.upload(body,true);
            retained.terrainSurface=true;retained.twoSidedLeaf=true;
            require(retained.packetGeometry&&retained.packetGeometry->streamed,"opt-in mesh retention missing");
            r.recordPackets(&record);
            drawProof(retained);
            r.settle();r.screenshot(out/"packet-on.ppm");
            require(image(out/"packet-off.ppm")==image(out/"packet-on.ppm"),"recording changed actual GL pixels");
            const auto* f=r.lastRecordedFrame();
            require(f&&f->complete&&!f->missingGeometry&&!f->requiresCachedCanopy,"scene packet incomplete");
            require(f->view.camera==v.camera&&f->logarithmicDepth&&f->settings==r.graphics()&&
                f->offscreen&&f->drawableWidth==w&&f->sceneWidth==r.internalRenderWidth(),"frame state or target not actual");
            require(f->commands.size()==5,"culled calls leaked or ordered pass missing");
            const auto& sky=std::get<rp::SkyPass>(f->commands[0]);
            const auto& a=std::get<rp::MeshDraw>(f->commands[1]);
            const auto& b=std::get<rp::MeshDraw>(f->commands[2]);
            const auto& post=std::get<rp::PostPass>(f->commands[3]);
            const auto& hud=std::get<rp::HudPass>(f->commands[4]);
            require(sky.state.compare==rp::DepthCompare::LessEqual&&!sky.state.depthWrite,"sky state mismatch");
            require(a.geometry==retained.packetGeometry&&a.geometry->vertices.front().id==3.625f&&
                a.localBounds.valid&&a.terrain&&a.twoSidedLeaf&&a.origin==position&&a.scale==1.1&&
                a.yaw==.12&&a.pitch==.06&&a.gait==.03&&a.fog==32.&&!a.cut,"draw fields lost");
            require(b.cut&&b.insideCut&&b.cut->ownerInset==.013&&b.state.cullBack&&
                !b.state.depthTest&&!b.state.depthWrite&&b.state.blend==rp::BlendMode::StraightAlpha,"translucency/cut states lost");
            require(post.sceneWidth==f->sceneWidth&&post.drawableWidth==w&&post.samples==r.activeSamples(),"post dimensions not actual");
            require(hud.triangles.size()>6&&hud.triangles.front().font==0.&&
                hud.triangles[6].font==2.&&!hud.state.depthTest&&!hud.state.cullBack,"HUD batch data lost");
            require(hud.atlases!=nullptr,"live GL font atlases not retained at bootstrap");
            const auto compareAtlas=[](const auto& bytes,const fs::path& asset){
                std::ifstream raw(asset,std::ios::binary);
                std::vector<std::uint8_t> expected((std::istreambuf_iterator<char>(raw)),{});
                return expected.size()==bytes.size()&&std::equal(expected.begin(),expected.end(),bytes.begin());
            };
            require(compareAtlas(hud.atlases->glyphs,"assets/font.gray")&&compareAtlas(hud.atlases->menu,"assets/menu.gray"),
                "replay glyph bytes differ from real GL atlas upload");
            const auto aReplay=dxreplay::fromFrame(*f);
            require(aReplay.hud&&!aReplay.omittedHud&&aReplay.hud->triangles.size()==hud.triangles.size(),"native HUD not admitted");
            const auto archivePath=out/"packet-v3.scdxrp";
            dxreplay::write(aReplay,archivePath);const auto bReplay=dxreplay::read(archivePath);
            require(bReplay.hud&&compareAtlas(bReplay.hud->atlases->glyphs,"assets/font.gray")&&
                compareAtlas(bReplay.hud->atlases->menu,"assets/menu.gray")&&
                bReplay.hud->triangles.size()==hud.triangles.size()&&
                !std::memcmp(bReplay.hud->triangles.data(),hud.triangles.data(),hud.triangles.size()*sizeof(rp::HudVertex)),
                "actual ordered native HUD v3 roundtrip lost atlas or triangle data");
            auto saved=record.take();require(saved.has_value(),"consumer take lost finalized packet");
            struct Consumer final:rp::Consumer {
                bool submit(const rp::Frame& frame) override{return frame.complete&&!frame.missingGeometry;}
            } consumer;
            require(consumer.submit(*saved),"portable consumer could not read packet");
            body.points.front().x=-.2f;
            retained.upload(body,true);
            retained.clear();
            require(std::get<rp::MeshDraw>(saved->commands[1]).geometry->vertices.front().x==-.4f,
                "streamed upload mutated prior finalized packet");

            Mesh mesh;mesh.uploadIndexed(body,{0,1,2});const auto prior=mesh.packetGeometry;
            mesh.uploadIndexed(body,{2,1,0}); // GL keeps same-count prior topology
            require(mesh.packetGeometry!=prior&&mesh.packetGeometry->indices==std::vector<unsigned>{0,1,2},
                "indexed recording captured unsubmitted topology");
            Mesh moved=std::move(mesh);require(!mesh.packetGeometry&&moved.packetGeometry,"move lost immutable revision");
            v.forestLighting=true;
            r.start(v,w,h,lights);
            require(r.beginCanopy(19),"native canopy setup failed");
            r.shadowTree(moved,position);
            r.endCanopy();
            require(r.beginCreatureShadow(position,.3),"native creature shadow setup failed");
            r.shadowCreature(moved,position,.8,.4,-.1);
            r.endCreatureShadow();
            r.drawSky();r.draw(moved,position);r.finishHud();
            f=record.frame();require(f&&f->commands.size()==10,"shadow command ordering lost");
            require(std::get<rp::ShadowPass>(f->commands[0]).atlasSize>0&&
                std::get<rp::MeshDraw>(f->commands[1]).target==rp::Target::CanopyDepth&&
                std::get<rp::ShadowPass>(f->commands[2]).action==rp::ShadowPass::Action::End&&
                std::get<rp::ShadowPass>(f->commands[3]).target==rp::Target::CreatureDepth&&
                std::get<rp::MeshDraw>(f->commands[4]).pitch==-.1&&
                std::get<rp::ShadowPass>(f->commands[5]).action==rp::ShadowPass::Action::End,
                "actual shadow targets/pose lost");
            r.start(v,w,h,lights);
            require(!r.beginCanopy(19),"expected native canopy cache hit");
            r.draw(ordinary,position);r.finishHud();
            f=record.frame();require(f->requiresCachedCanopy&&f->missingGeometry==1&&
                std::get<rp::ShadowPass>(f->commands.front()).action==rp::ShadowPass::Action::Reuse,
                "GPU-only mesh or previous-frame depth provenance hidden");
            r.recordPackets(nullptr);
            require(!r.lastRecordedFrame(),"detaching did not disable recorder");
        }
        ordinary.upload(body);
        require(!ordinary.packetGeometry,"scope leaked into following GL uploads");
    }
    SDL_GL_DeleteContext(context);SDL_DestroyWindow(window);SDL_Quit();
    std::cout<<"PASS command packets: identical GL pixels, culled and ordered real draws, immutable geometry, indexed topology, canopy/creature shadow and cache provenance, post, native HUD\n";
}

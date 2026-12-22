// Exit even if a proposed CPU path merely queries a GL entry point.
#include "game.hpp"
#include "platform.hpp"
#include "render-packet-report.hpp"
#include "dx-replay.hpp"
#include "dx-shadow-packet.hpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#if !defined(_WIN32)
extern "C" void* __wrap_SDL_GL_GetProcAddress(const char* name){
    std::cerr<<"unexpected GL procedure in CPU packet: "<<name<<'\n';std::abort();
}
extern "C" SDL_GLContext __wrap_SDL_GL_CreateContext(SDL_Window*){
    std::cerr<<"unexpected GL context in CPU packet\n";std::abort();
}
#endif
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(int argc,char** argv){
    require(argc==3,"usage: cpu-campaign-packet WORLD_ARCHIVE EVIDENCE_DIR");
    const std::filesystem::path output=argv[2];
    std::filesystem::create_directories(output);
    {
        Renderer renderer(renderpacket::PacketOnly,"assets",{4096,4096,4});
        require(!renderer.lastRecordedFrame(),"unexpected frame before actual game");
        {
            Geometry probe;probe.triangle({0,0,0},{.1,0,0},{0,.1,0},Stone,{1,1,1});
            Mesh logical;logical.uploadIndexed(probe,{0,1,2});
            const auto frozen=logical.packetGeometry;
            probe.points[0].x=.04f;logical.uploadIndexed(probe,{2,1,0});
            require(!logical.vao&&!logical.buffer&&!logical.indexBuffer&&logical.vertices==3&&logical.localSphere.valid,
                "CPU mesh used fictitious GPU handles");
            require(logical.packetGeometry->indices==std::vector<unsigned>{0,1,2}&&
                logical.packetGeometry->vertices[0].x==.04f&&frozen->vertices[0].x==0.f,
                "logical indexed snapshot did not follow live mesh semantics");
        }
        // The real campaign bootstrap and Game::draw path, no SDL_Init or
        // window. No path exists where this fixture can write user saves.
        renderer.graphics().preset(3);
        Game campaign(renderer,argv[1],{},false,true);
        campaign.readOnly();
        for(int i=0;i<5;++i)campaign.draw(480,270);
        const auto* f=renderer.lastRecordedFrame();
        require(f&&f->plannedTargets&&f->drawableWidth==480&&f->drawableHeight==270&&
            f->sceneWidth==960&&f->sceneHeight==540&&f->offscreen,"wrong CPU target plan");
        const auto r=renderpacket::inspect(*f);
        require(r.terrainDraws>0&&r.sceneTriangles>50&&r.skies==1&&r.posts==1&&
            r.hudTriangles>0&&r.hudBatches==1,"real campaign render receipt is incomplete");
        require(std::get<renderpacket::HudPass>(f->commands.back()).atlases!=nullptr,"missing native-size HUD atlas sources");
        require(r.shadowTransitions>0,"missing campaign shadow plan");
        require(renderpacket::RetainGeometry::enabled()&&renderpacket::RetainGeometry::packetOnly(),
            "packet upload scope not CPU-owned");
        for(const auto& event:f->commands)if(const auto* draw=std::get_if<renderpacket::MeshDraw>(&event))
            require(draw->geometry&&draw->localBounds.valid,"logical mesh or culling bounds missing");
        renderpacket::writeReceipt(*f,output/"campaign.txt");
        const auto shadow=dxshadow::fromFrame(*f);
        require(shadow.passes.size()==2&&shadow.passes[0].triangles.size()==r.canopyTriangles*3&&
            shadow.passes[1].triangles.size()==r.creatureTriangles*3,"real campaign caster counts differ from recorded submission");
        const auto shadowPath=output/"campaign.scdxsh";
        {std::ofstream shadowOut(shadowPath,std::ios::binary);dxshadow::write(shadow,shadowOut);}
        std::ifstream shadowIn(shadowPath,std::ios::binary);
        const auto roundtrip=dxshadow::read(shadowIn,std::filesystem::file_size(shadowPath));
        require(roundtrip.passes[0].key==shadow.passes[0].key&&roundtrip.passes[1].key==shadow.passes[1].key&&
            roundtrip.passes[0].triangles.size()==shadow.passes[0].triangles.size(),"real shadow sidecar roundtrip invalid");
        std::cout<<"PASS real campaign shadow sidecar: "<<r.canopyTriangles<<" canopy and "<<r.creatureTriangles
                 <<" creature caster triangles, no rendered depth claimed\n";
        auto a=dxreplay::fromFrame(*f);
        require(a.hud&&a.omittedHud==0,"real CPU campaign HUD missing in replay");
        dxreplay::write(a,output/"campaign.scdxrp");
        require(dxreplay::read(output/"campaign.scdxrp").scene.mesh.indices==a.scene.mesh.indices,
            "real CPU campaign geometry differs after replay roundtrip");
        renderer.settle();
        bool threw=false;try{renderer.screenshot(output/"not-a-png");}catch(const std::runtime_error&){threw=true;}
        require(threw&&!std::filesystem::exists(output/"not-a-png"),"packet path invented a framebuffer");
        std::cout<<"PASS no-GL real campaign packet: "<<r.sceneTriangles<<" scene triangles, "<<r.hudTriangles
                 <<" HUD triangles, "<<r.shadowTransitions<<" shadow transitions\n";
    }
    require(!renderpacket::RetainGeometry::enabled(),"CPU-only scope leaked after Renderer destruction");
}

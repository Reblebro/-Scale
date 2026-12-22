#pragma once
// Test-only receipts for real submitted GL frame commands. These describe
// the portable data seam, never imply native Direct3D parity or activation.
#include "render-command-packet.hpp"
#include "dx-frame.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <set>
#include <stdexcept>
namespace renderpacket {
struct Receipt {
    std::size_t meshes{},uniqueGeometry{},sceneTriangles{},canopyTriangles{},creatureTriangles{};
    std::size_t skies{},posts{},hudBatches{},hudTriangles{},shadowTransitions{};
    std::size_t indexedDraws{},cutDraws{},transparentDraws{},terrainDraws{},geometryBytes{};
};
inline Receipt inspect(const Frame& frame){
    if(!frame.complete||frame.missingGeometry||frame.drawableWidth<=0||frame.drawableHeight<=0||
       frame.sceneWidth<=0||frame.sceneHeight<=0||frame.samples<=0)
        throw std::runtime_error("incomplete portable frame packet");
    (void)dxframe::capturedBasis(frame.view);
    Receipt r;
    bool terminal=false;
    std::set<const GeometryRevision*> unique;
    for(const auto& event:frame.commands){
        if(const auto* mesh=std::get_if<MeshDraw>(&event)){
            if(terminal||!mesh->geometry||mesh->elementCount<=0||mesh->elementCount%3)
                throw std::runtime_error("invalid ordered world/shadow draw");
            const auto n=std::size_t(mesh->elementCount);
            if(mesh->indexed){
                ++r.indexedDraws;
                if(n!=mesh->geometry->indices.size())throw std::runtime_error("index receipt count mismatch");
            }else if(n!=mesh->geometry->vertices.size())
                throw std::runtime_error("vertex receipt count mismatch");
            if(unique.insert(mesh->geometry.get()).second){
                ++r.uniqueGeometry;
                for(auto id:mesh->geometry->indices)
                    if(id>=mesh->geometry->vertices.size())throw std::runtime_error("invalid retained index");
                r.geometryBytes+=mesh->geometry->vertices.size()*sizeof(Vertex)+mesh->geometry->indices.size()*sizeof(unsigned);
            }
            ++r.meshes;if(mesh->cut)++r.cutDraws;if(mesh->terrain)++r.terrainDraws;
            if(mesh->state.blend!=BlendMode::Disabled)++r.transparentDraws;
            if(mesh->target==Target::Scene)r.sceneTriangles+=n/3;
            else if(mesh->target==Target::CanopyDepth)r.canopyTriangles+=n/3;
            else r.creatureTriangles+=n/3;
        }else if(std::holds_alternative<ShadowPass>(event)){
            if(terminal)throw std::runtime_error("shadow submitted after presentation");
            ++r.shadowTransitions;
        }else if(std::holds_alternative<SkyPass>(event)){
            if(terminal)throw std::runtime_error("sky submitted after presentation");
            ++r.skies;
        }else if(std::holds_alternative<PostPass>(event)){
            if(terminal)throw std::runtime_error("duplicate post or post after HUD");
            ++r.posts;terminal=true;
        }else if(const auto* hud=std::get_if<HudPass>(&event)){
            ++r.hudBatches;terminal=true;
            if(hud->triangles.size()%3)throw std::runtime_error("HUD triangle count invalid");
            r.hudTriangles+=hud->triangles.size()/3;
        }
    }
    if(frame.offscreen&&r.posts!=1)throw std::runtime_error("offscreen frame missing actual post submission");
    if(!r.sceneTriangles)throw std::runtime_error("packet contained no actual scene triangles");
    return r;
}
inline void writeReceipt(const Frame& frame,const std::filesystem::path& output){
    const Receipt r=inspect(frame);
    std::ofstream out(output);if(!out)throw std::runtime_error("cannot write packet receipt");
    out<<std::setprecision(17)<<(frame.plannedTargets?"backend=CPU_PACKET (no GPU framebuffer)\n":"backend=OPENGL_SUBMITTED (not a DirectX frame)\n")
       <<"drawable="<<frame.drawableWidth<<'x'<<frame.drawableHeight
       <<" scene="<<frame.sceneWidth<<'x'<<frame.sceneHeight<<" samples="<<frame.samples<<'\n'
       <<"camera="<<frame.view.camera.x<<','<<frame.view.camera.y<<','<<frame.view.camera.z
       <<" body="<<frame.view.detailBody<<" logDepth="<<frame.logarithmicDepth<<'\n'
       <<"meshDraws="<<r.meshes<<" uniqueGeometry="<<r.uniqueGeometry<<" retainedBytes="<<r.geometryBytes<<'\n'
       <<"sceneTriangles="<<r.sceneTriangles<<" canopyTriangles="<<r.canopyTriangles
       <<" creatureTriangles="<<r.creatureTriangles<<'\n'
       <<"sky="<<r.skies<<" post="<<r.posts<<" HUD="<<r.hudBatches<<" hudTriangles="<<r.hudTriangles
       <<" shadowTransitions="<<r.shadowTransitions<<" requiresCachedCanopy="<<frame.requiresCachedCanopy<<'\n'
       <<"indexedDraws="<<r.indexedDraws<<" cutDraws="<<r.cutDraws
       <<" blendedDraws="<<r.transparentDraws<<" terrainDraws="<<r.terrainDraws<<'\n'
       <<"PASS actual ordered frame packet; texture/shader parity remains unverified\n";
    if(!out)throw std::runtime_error("packet receipt write failed");
}
}

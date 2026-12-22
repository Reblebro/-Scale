#include "dx-shadow-packet.hpp"
#include <cassert>
#include <iostream>
#include <sstream>

int main(){
    namespace rp=renderpacket;
    namespace ds=dxshadow;
    rp::Frame packet;packet.complete=true;packet.view.camera={100000000.0,12.,-100000000.0};
    packet.view.shadowWeight=.85f;packet.settings.shadowFilter=3;
    const Vec center=packet.view.camera+Vec{.012,0.,-.024};
    const Vec sun{0,1,0},right{1,0,0},up{0,0,-1};
    const auto begin=rp::ShadowPass{rp::Target::CanopyDepth,rp::ShadowPass::Action::Begin,center,sun,right,up,58.,100.,768,93};
    auto actor=begin;actor.target=rp::Target::CreatureDepth;actor.radius=.4;actor.depthRange=1.2;actor.atlasSize=1024;actor.revision=0;
    auto geometry=std::make_shared<rp::GeometryRevision>();
    geometry->vertices={{0,0,0,0,1,0,0,0,3,1,1,1},{.000044f,0,0,0,1,0,0,0,3,1,1,1},{0,0,.000081f,0,1,0,0,0,3,1,1,1}};
    geometry->indices={0,2,1};
    rp::MeshDraw caster;caster.geometry=geometry;caster.origin=center+Vec{.0001,.002,.0002};caster.target=rp::Target::CanopyDepth;
    caster.elementCount=3;caster.indexed=true;caster.scale=.85;caster.yaw=.3;caster.pitch=-.1;
    auto actorCaster=caster;actorCaster.target=rp::Target::CreatureDepth;
    const auto end=[](rp::Target t){return rp::ShadowPass{t,rp::ShadowPass::Action::End};};
    packet.commands={begin,caster,end(begin.target),actor,actorCaster,end(actor.target)};
    const auto f=ds::fromFrame(packet);assert(f.passes.size()==2&&f.filter==3&&f.weight==.85f);
    const auto& p=f.passes[0];assert(p.triangles.size()==3&&p.casters[0].originallyIndexed&&p.casters[0].yaw==.3);
    const auto& index1=geometry->vertices[2];
    const auto exact=dxframe::orientCaptured({index1.x,index1.y,index1.z},caster.yaw,caster.pitch)*caster.scale+caster.origin-center;
    assert(length(Vec{p.triangles[1].x,p.triangles[1].y,p.triangles[1].z}-exact)<3.e-8);
    assert(length(Vec{p.triangles[1].x-p.triangles[0].x,p.triangles[1].y-p.triangles[0].y,p.triangles[1].z-p.triangles[0].z})>6.e-5);
    const auto clip=ds::clipFromCenter(p.key,{14.,.2,-3.});
    const auto uv=ds::receiverUv(p.key,f.eye,(p.key.center-f.eye)+Vec{14.,.2,-3.});
    assert(std::abs(uv.x-(.5+clip.x*.5))<1.e-12&&std::abs(uv.y-(.5-clip.y*.5))<1.e-12&&std::abs(uv.z-clip.z)<1.e-12);
    const Vec n=unit({.2,1,.3});
    const Vec tangentX={.003,-.003*n.x/n.y,0.},tangentY={0,-.003*n.z/n.y,.003};
    const auto uvX=ds::receiverUv(p.key,f.eye,(p.key.center-f.eye)+tangentX);
    const auto uvY=ds::receiverUv(p.key,f.eye,(p.key.center-f.eye)+tangentY);
    const auto slope=ds::receiverSlope(p.key,n);
    assert(std::abs((uvX.z-.5)/(uvX.x-.5)-slope[0])<1.e-9);
    assert(std::abs((uvY.z-.5)/(uvY.y-.5)-slope[1])<1.e-9);
    const auto constants=ds::constants(p.key,f.eye);
    assert(constants.rightAndRadius[3]==58.f&&constants.sunAndInvAtlas[3]==float(1./768.)&&constants.eyeMinusCenter[0]<0.f);

    std::ostringstream encoded(std::ios::binary);ds::write(f,encoded);
    const auto data=encoded.str();std::istringstream file(data,std::ios::binary);
    const auto restored=ds::read(file,data.size());
    assert(restored.eye==f.eye&&restored.passes[0].key==p.key&&restored.passes[0].triangles[1].z==p.triangles[1].z);
    const auto reject=[&](rp::Frame broken){
        bool no=false;try{(void)ds::fromFrame(broken);}catch(const std::exception&){no=true;}assert(no);
    };
    auto broken=packet;std::get<rp::MeshDraw>(broken.commands[1]).cut=Cut{};reject(broken);
    broken=packet;broken.commands.erase(broken.commands.begin()+2);reject(broken);
    broken=packet;std::get<rp::MeshDraw>(broken.commands[1]).geometry.reset();reject(broken);
    broken=packet;std::get<rp::MeshDraw>(broken.commands[1]).elementCount=9;reject(broken);
    broken=packet;std::get<rp::ShadowPass>(broken.commands[0]).up=up*-1.;reject(broken);
    broken=packet;std::get<rp::ShadowPass>(broken.commands[3]).atlasSize=8192;reject(broken);
    auto cached=begin;cached.action=rp::ShadowPass::Action::Reuse;
    packet.commands={cached,actor,actorCaster,end(actor.target)};packet.requiresCachedCanopy=true;
    const auto cache=ds::fromFrame(packet);auto stale=p.key;stale.atlasSize++;
    assert(cache.passes[0].triangles.empty()&&!ds::reusable(cache.passes[0],std::nullopt)&&
        !ds::reusable(cache.passes[0],stale)&&ds::reusable(cache.passes[0],p.key));
    packet.requiresCachedCanopy=false;reject(packet);
    for(auto corrupt:{data.substr(0,data.size()-1),data+"!",std::string("BAD")+data}){
        bool denied=false;std::istringstream stream(corrupt,std::ios::binary);
        try{(void)ds::read(stream,corrupt.size());}catch(const std::exception&){denied=true;}assert(denied);
    }
    std::cout<<"PASS shadow command/continuity: exact caster order, micro transform, bounded sidecar, D3D depth/UV and both receiver-slope axes, fail-closed cache/rejection\n";
}

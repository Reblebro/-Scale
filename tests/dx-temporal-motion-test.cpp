#include "dx-temporal-motion.hpp"
#include <cassert>
#include <iostream>
using namespace renderpacket;
static MeshDraw mesh(unsigned id,Vec origin,float shift=0){
    auto g=std::make_shared<GeometryRevision>();
    g->vertices={
        {shift,0,0,0,1,0,0,0,float(Stone),.5f,.5f,.5f},
        {shift+.2f,0,0,0,1,0,1,0,float(Stone),.5f,.5f,.5f},
        {shift,.2f,0,0,1,0,0,1,float(Stone),.5f,.5f,.5f}
    };
    g->indices={0,1,2};g->streamed=true;
    MeshDraw m;m.identity=id;m.geometry=g;m.origin=origin;m.indexed=true;m.elementCount=3;m.localBounds={{},1,true};return m;
}
int main(){
    Frame a;a.complete=true;a.drawableWidth=1280;a.drawableHeight=720;a.view.effectTime=.1;
    auto old=mesh(17,{0,0,4});a.commands.emplace_back(old);
    auto previous=dxtemporal::snapshot(a);assert(previous.valid&&previous.draws.size()==1);
    Frame b=a;b.view.camera={.1,0,0};b.view.effectTime=.12;b.commands.clear();
    auto moved=mesh(17,{.4,0,4},.1f);b.commands.emplace_back(moved);
    auto batch=dxtemporal::build(b,previous);
    assert(!batch.reset&&batch.matchedDraws==1&&batch.vertices.size()==3&&batch.vertices[0].valid==1.f);
    auto cp=dxframe::projectCaptured(b.view,1280,720,{.4,0,4});
    auto uv=dxtemporal::motionUv(cp,batch.vertices[0].previousClip);
    assert(uv[0]<-.02f&&std::abs(uv[1])<1e-6f);
    // Unknown identity or ambiguous repeated mesh: reset the pixel, do not
    // invent matching positions. Camera and object transforms stay separate.
    b.commands.clear();b.commands.emplace_back(mesh(99,{.4,0,4}));
    batch=dxtemporal::build(b,previous);assert(batch.rejectedDraws==1&&batch.vertices[0].valid==0&&batch.vertices[0].reactive==1);
    a.commands.emplace_back(old);previous=dxtemporal::snapshot(a);
    b.commands.clear();b.commands.emplace_back(moved);
    batch=dxtemporal::build(b,previous);assert(batch.matchedDraws==0);
    b.view.detailBody=.015625;assert(dxtemporal::build(b,previous).reset);
    assert(dxtemporal::reactive(float(Water),0,false)>.8f);
    assert(dxtemporal::reactive(float(Leaves),0,false)>.5f);
    assert(dxtemporal::reactive(float(Lamp),1,false)>.8f);
    assert(dxtemporal::reactive(float(Stone),0,false)==0.f);
    for(unsigned i=0;i<64;i++){
        auto j=dlss::jitter(i),k=dlss::jitter(i+32);
        assert(j==k&&std::abs(j[0])<=.5&&std::abs(j[1])<=.5);
    }
    // The optional vendor path uses exactly the captured camera basis, not a
    // reconstructed right vector; test the relative matrix at large coordinates.
    View curr,prior;curr.camera={1000000.,200.,-100000.};prior.camera=curr.camera-Vec{.12,.03,-.05};
    curr.forward=unit({.20,.10,1.});curr.right=unit(cross(curr.up,curr.forward));curr.up=cross(curr.forward,curr.right);
    prior.forward=unit({-.16,.04,1.});prior.right=unit(cross(prior.up,prior.forward));prior.up=cross(prior.forward,prior.right);
    const Vec landmark=curr.camera+Vec{.4,.3,5.};
    const auto cc=dxframe::projectCaptured(curr,1280,720,landmark-curr.camera);
    const auto pc=dxframe::projectCaptured(prior,1280,720,landmark-prior.camera);
    const auto matrices=dxtemporal::clipBridge(curr,prior,1280,720);assert(matrices);
    const auto mapped=dxframe::transform(cc,matrices->toPrevious);
    for(int j=0;j<4;++j)assert(std::abs(mapped[j]-pc[j])<.002f);
    const auto back=dxframe::transform(mapped,matrices->toCurrent);
    for(int j=0;j<4;++j)assert(std::abs(back[j]-cc[j])<.002f);
    curr.near=1e-6;curr.far=10000;assert(!dxtemporal::clipBridge(curr,prior,1280,720));
    std::cout<<"PASS actual dynamic indexed vertex motion, camera separation, topology/ambiguity/scale resets, reactive materials and Halton phases\n";
}

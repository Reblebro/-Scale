#include "../src/dx-scene.hpp"
#include <cassert>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
Geometry triangle(float x,float y,float z){
    Geometry g;
    // Facing is irrelevant to CPU frustum culling; geometry must be finite.
    g.points={{x,y,z,0,0,-1,0,0,1,1,0,0},
              {x+.5f,y,z,0,0,-1,1,0,1,1,0,0},
              {x,y+.5f,z,0,0,-1,0,1,1,1,0,0}};
    return g;
}
View view(){
    View v;
    v.camera={0,0,0};v.forward={0,0,1};v.up={0,1,0};
    v.fov=1;v.near=.1;v.far=20;return v;
}
}
int main(){
    dxscene::Scene scene;
    dxscene::append(scene,triangle(0,0,5)); // in frustum
    dxscene::append(scene,triangle(100,0,5)); // far right
    dxscene::append(scene,triangle(0,0,-5)); // behind camera
    dxscene::append(scene,triangle(0,0,40)); // beyond far plane
    auto nearEdge=triangle(0,0,.05f);
    nearEdge.points[1].z=.25f;
    dxscene::append(scene,nearEdge); // crosses near plane (partly visible)
    assert(scene.packets.size()==5);
    assert(scene.mesh.indices.size()==15 && scene.mesh.vertices.size()==15);
    for(std::size_t i=0;i<5;++i){
        const auto p=scene.packets[i];
        assert(p.firstIndex==i*3 && p.indexCount==3);
        for(std::uint32_t k=0;k<p.indexCount;++k)
            assert(scene.mesh.indices[p.firstIndex+k]>=i*3 && scene.mesh.indices[p.firstIndex+k]<(i+1)*3);
    }
    auto r=dxscene::collect(scene,view(),1280,720);
    assert(r.visiblePackets.size()==2 && r.culledPackets==3);
    assert(r.totalTriangles==5 && r.visibleTriangles==2);
    // A packet that straddles the left frustum edge is not culled.
    dxscene::Scene edge;
    dxscene::append(edge,triangle(-5.1,0,5));
    assert(dxscene::collect(edge,view(),720,720).visiblePackets.size()==1);
    // Invalid geometry is rejected atomically without changing packet ranges.
    const auto unchanged=scene.mesh.indices;
    auto bad=triangle(0,0,5);
    bad.points[0].x=std::numeric_limits<float>::quiet_NaN();
    bool rejected=false;
    try{dxscene::append(scene,bad);}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected && scene.packets.size()==5 && scene.mesh.indices==unchanged);
    // Malformed draw ranges must never be submitted to GPU commands.
    scene.packets[0].indexCount=99999;
    rejected=false;
    try{dxscene::collect(scene,view(),1280,720);}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
    scene.packets[0].indexCount=3;
    scene.packets[0].bounds.minimum[0]=std::numeric_limits<float>::quiet_NaN();
    rejected=false;
    try{dxscene::collect(scene,view(),1280,720);}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
    std::cout<<"PASS DirectX scene packet ranges, conservative frustum culling, invalid-data quarantine\n";
}

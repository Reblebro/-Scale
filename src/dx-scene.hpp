#pragma once
// Portable scene-to-draw-packet bridge for Direct3D 11/12 previews.
// Uses the SAME indexed geometry and camera contract for both backends;
// no Windows SDK or GPU needed to check visibility and index ranges.
#include "dx-geometry-bridge.hpp"
#include "dx-frame.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

namespace dxscene {
struct Bounds {
    std::array<float,3> minimum{},maximum{};
};
struct Packet {
    std::uint32_t firstIndex=0,indexCount=0;
    Bounds bounds{};
};
struct Scene {
    dxbridge::IndexedResult mesh;
    std::vector<Packet> packets;
    std::size_t sourceTriangleVertices=0;
};
// Treat a Geometry as an independent visibility unit. Vertices may be shared
// within that unit, but not across objects which need separate culling ranges.
inline void append(Scene& scene,const Geometry& geometry){
    const auto packed=dxbridge::pack(geometry);
    if(packed.discarded)throw std::invalid_argument("scene geometry has incomplete/non-finite triangles");
    if(packed.triangles.empty())return;
    const auto indexed=dxbridge::index(packed);
    const auto& old=scene.mesh;
    const auto max=std::numeric_limits<std::uint32_t>::max();
    if(indexed.vertices.size()>max || indexed.indices.size()>max ||
       old.vertices.size()>max-indexed.vertices.size() ||
       old.indices.size()>max-indexed.indices.size() ||
       scene.sourceTriangleVertices>std::numeric_limits<std::size_t>::max()-packed.triangles.size())
        throw std::length_error("scene exceeds 32-bit DirectX buffer/index range");
    Packet packet{};
    packet.firstIndex=static_cast<std::uint32_t>(old.indices.size());
    packet.indexCount=static_cast<std::uint32_t>(indexed.indices.size());
    for(int i=0;i<3;++i){
        packet.bounds.minimum[i]=indexed.vertices.front().position[i];
        packet.bounds.maximum[i]=indexed.vertices.front().position[i];
    }
    for(const auto& vertex:indexed.vertices)for(int i=0;i<3;++i){
        packet.bounds.minimum[i]=std::min(packet.bounds.minimum[i],vertex.position[i]);
        packet.bounds.maximum[i]=std::max(packet.bounds.maximum[i],vertex.position[i]);
    }
    const auto base=static_cast<std::uint32_t>(old.vertices.size());
    // All range checks occur before modifying the scene. reserve can still
    // throw on allocation, but never leaves an out-of-range draw packet.
    scene.mesh.vertices.reserve(old.vertices.size()+indexed.vertices.size());
    scene.mesh.indices.reserve(old.indices.size()+indexed.indices.size());
    scene.packets.reserve(scene.packets.size()+1);
    scene.mesh.vertices.insert(scene.mesh.vertices.end(),indexed.vertices.begin(),indexed.vertices.end());
    for(auto i:indexed.indices)scene.mesh.indices.push_back(base+i);
    scene.sourceTriangleVertices+=packed.triangles.size();
    scene.packets.push_back(packet);
}
// Conservative AABB-vs-clip-volume rejection. A packet is excluded only if
// ALL eight corners are outside the SAME clip plane. Intersecting packets are
// never thrown away, even if they straddle the near or far plane.
inline bool visible(const Bounds& bounds,const dxframe::Matrix& vp){
    std::array<std::array<float,4>,8> clips{};
    unsigned corner=0;
    for(unsigned bit=0;bit<8;++bit){
        const std::array<float,4> point={
            bit&1?bounds.maximum[0]:bounds.minimum[0],
            bit&2?bounds.maximum[1]:bounds.minimum[1],
            bit&4?bounds.maximum[2]:bounds.minimum[2],1.f};
        clips[corner++]=dxframe::transform(point,vp);
    }
    for(int plane=0;plane<6;++plane){
        bool allOutside=true;
        for(const auto& p:clips){
            const float x=p[0],y=p[1],z=p[2],w=p[3];
            const bool outside=plane==0? x<-w :plane==1? x>w :
                plane==2? y<-w :plane==3? y>w :plane==4? z<0.f : z>w;
            if(!outside){allOutside=false;break;}
        }
        if(allOutside)return false;
    }
    return true;
}
inline dxframe::Matrix viewProjection(const View& view,unsigned width,unsigned height){
    if(!width||!height)throw std::invalid_argument("cannot cull with zero viewport");
    return dxframe::product(dxframe::cameraMatrix(view.camera,view.forward,view.up),
        dxframe::projection(view.fov,float(width)/float(height),float(view.near),float(view.far)));
}
struct Visibility {
    std::vector<Packet> visiblePackets;
    std::size_t culledPackets=0,visibleTriangles=0,totalTriangles=0;
};
inline Visibility collect(const Scene& scene,const View& view,unsigned width,unsigned height){
    const auto vp=viewProjection(view,width,height);
    Visibility result;
    result.visiblePackets.reserve(scene.packets.size());
    for(const auto& p:scene.packets){
        // Reject malformed ranges rather than issuing an out-of-bounds draw.
        if(p.indexCount%3 || p.firstIndex>scene.mesh.indices.size() ||
           p.indexCount>scene.mesh.indices.size()-p.firstIndex)
            throw std::invalid_argument("invalid DirectX draw packet index range");
        for(int axis=0;axis<3;++axis){
            if(!std::isfinite(p.bounds.minimum[axis]) ||
               !std::isfinite(p.bounds.maximum[axis]) ||
               p.bounds.minimum[axis]>p.bounds.maximum[axis])
                throw std::invalid_argument("invalid DirectX draw packet bounds");
        }
        result.totalTriangles+=p.indexCount/3;
        if(visible(p.bounds,vp)){
            result.visiblePackets.push_back(p);
            result.visibleTriangles+=p.indexCount/3;
        }else ++result.culledPackets;
    }
    return result;
}
}

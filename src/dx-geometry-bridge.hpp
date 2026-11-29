#pragma once
// First shared mesh boundary between !Scale's CPU Geometry and a native GPU
// vertex stream. The full world renderer still requires material, texture,
// light, camera and animation shader ports before it can use these paths.
#include "render.hpp"
#include <cmath>
#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <cstddef>
#include <vector>
namespace dxbridge {
struct Vertex {
    float position[3],normal[3],uv[2],material,color[3];
};
struct Result {std::vector<Vertex> triangles;std::size_t discarded=0;};
inline Result pack(const Geometry& source){
    Result out;
    out.triangles.reserve(source.points.size());
    // Work in complete triangles. Never let malformed or NaN geometry reach a
    // GPU command buffer, and never invent replacement triangles.
    for(std::size_t i=0;i+2<source.points.size();i+=3){
        bool valid=true;
        for(unsigned j=0;j<3;++j){
            const auto& v=source.points[i+j];
            valid=valid && std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)
                &&std::isfinite(v.nx)&&std::isfinite(v.ny)&&std::isfinite(v.nz)
                &&std::isfinite(v.u)&&std::isfinite(v.v)&&std::isfinite(v.id)
                &&std::isfinite(v.r)&&std::isfinite(v.g)&&std::isfinite(v.b);
        }
        if(!valid){out.discarded+=3;continue;}
        for(unsigned j=0;j<3;++j){
            const auto& v=source.points[i+j];
            out.triangles.push_back({{v.x,v.y,v.z},{v.nx,v.ny,v.nz},
                                     {v.u,v.v},v.id,{v.r,v.g,v.b}});
        }
    }
    out.discarded+=source.points.size()%3;
    return out;
}

// Indexing preserves the exact complete vertex attributes, including normals,
// UVs, material IDs and color. Do not weld by position: that would collapse
// intentional hard edges, UV seams, and material boundaries in !Scale meshes.
struct IndexedResult {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::size_t discarded=0;
};
struct VertexBits {
    std::array<std::uint32_t,12> words{};
    bool operator==(const VertexBits&)const=default;
};
inline VertexBits exactBits(const Vertex& v){
    const float components[]={v.position[0],v.position[1],v.position[2],
        v.normal[0],v.normal[1],v.normal[2],v.uv[0],v.uv[1],v.material,
        v.color[0],v.color[1],v.color[2]};
    VertexBits bits{};
    for(std::size_t i=0;i<bits.words.size();++i)
        bits.words[i]=std::bit_cast<std::uint32_t>(components[i]);
    return bits;
}
struct VertexBitsHash {
    std::size_t operator()(const VertexBits& bits)const noexcept {
        // Stable FNV-derived mixing; collisions are resolved by key equality.
        std::size_t hash=sizeof(std::size_t)==8?static_cast<std::size_t>(14695981039346656037ull):std::size_t{2166136261u};
        for(const auto word:bits.words){hash^=word;hash*=sizeof(std::size_t)==8?
            static_cast<std::size_t>(1099511628211ull):std::size_t{16777619u};}
        return hash;
    }
};
inline IndexedResult index(const Result& packed){
    if(packed.triangles.size()%3)
        throw std::invalid_argument("indexed geometry requires complete triangles");
    IndexedResult out;
    out.discarded=packed.discarded;
    out.indices.reserve(packed.triangles.size());
    out.vertices.reserve(packed.triangles.size());
    std::unordered_map<VertexBits,std::uint32_t,VertexBitsHash> lookup;
    lookup.reserve(packed.triangles.size());
    for(const auto& v:packed.triangles){
        const auto key=exactBits(v);
        const auto existing=lookup.find(key);
        if(existing!=lookup.end()){
            out.indices.push_back(existing->second);
            continue;
        }
        if(out.vertices.size()>=std::numeric_limits<std::uint32_t>::max())
            throw std::length_error("DirectX indexed mesh exceeds 32-bit index limit");
        const auto id=static_cast<std::uint32_t>(out.vertices.size());
        lookup.emplace(key,id);
        out.vertices.push_back(v);
        out.indices.push_back(id);
    }
    return out;
}
inline IndexedResult packIndexed(const Geometry& source){return index(pack(source));}

} // namespace dxbridge

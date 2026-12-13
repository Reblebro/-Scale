#pragma once
#include "natural-world.hpp"
#include "terrain-profile.hpp"
#include <stdexcept>

// CPU terrain adapter for the headset lab. Same seed and surface as the game,
// but deliberately bounded and immutable until shared world streaming is ported.
namespace scalevr {
struct TerrainVertex {float x,y,z,r,g,b;};
inline constexpr int TerrainRadius=32;
inline constexpr std::uint64_t LabSeed=8265;
inline constexpr double SpawnX=.5,SpawnZ=-7.;
inline double ground(double x,double z,std::uint64_t seed=LabSeed){
    return natural::surfaceHeight(x+SpawnX,z+SpawnZ,seed)-
           natural::surfaceHeight(SpawnX,SpawnZ,seed)-1.65;
}
inline std::vector<TerrainVertex> terrainPatch(std::uint64_t seed=LabSeed){
    constexpr int stride=TerrainRadius*2+1;
    std::array<double,stride*stride> heights{};
    for(int z=0;z<stride;++z)for(int x=0;x<stride;++x)
        heights[z*stride+x]=ground(x-TerrainRadius,z-TerrainRadius,seed);
    std::vector<TerrainVertex> out;
    out.reserve(TerrainRadius*TerrainRadius*24);
    for(int z=0;z<stride-1;++z)for(int x=0;x<stride-1;++x){
        TerrainRoof roof{{heights[z*stride+x],heights[z*stride+x+1],
                           heights[(z+1)*stride+x+1],heights[(z+1)*stride+x]},
                         double(x-TerrainRadius),double(z-TerrainRadius),1};
        auto v=roof.vertices();
        for(auto face:TerrainRoof::faces){
            Vec normal=unit(cross(v[face[1]]-v[face[0]],v[face[2]]-v[face[0]]));
            float light=float(std::clamp(.55+.45*dot(normal,unit({.4,1,.3})),.35,1.));
            float variation=.88f+.12f*float(natural::hash(x,z,seed,19)&255)/255.f;
            for(int idx:face){auto p=v[idx];out.push_back({float(p.x),float(p.y),float(p.z),
                .18f*light*variation,.40f*light*variation,.16f*light*variation});}
        }
    }
    return out;
}
}

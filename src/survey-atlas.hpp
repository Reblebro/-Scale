#pragma once

#include "natural-world.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>

namespace survey_atlas {
inline constexpr int Edge=8, CellMeters=32/Edge, TileLimit=64, SampleBudget=12;
enum class Terrain : std::uint8_t { Deep, Shallows, Shore, Lowland, Ridge, Summit };
struct Sounding { Terrain terrain; std::uint8_t band; };
using Tile=std::array<Sounding,Edge*Edge>;

inline Cell key(Cell tile){return {tile.x,0,tile.z};}
inline bool chartable(Cell tile){
    return tile.x>=-TileLimit&&tile.x<TileLimit&&tile.z>=-TileLimit&&tile.z<TileLimit;
}
inline Sounding classify(double y){
    if(!std::isfinite(y))return {Terrain::Lowland,0};
    const auto band=static_cast<std::uint8_t>(std::floor(std::clamp(y,0.,120.)/3.));
    if(y<20.)return {Terrain::Deep,band};
    if(y<24.)return {Terrain::Shallows,band};
    if(y<25.65)return {Terrain::Shore,band};
    if(y<38.)return {Terrain::Lowland,band};
    if(y<51.)return {Terrain::Ridge,band};
    return {Terrain::Summit,band};
}
inline Sounding at(double x,double z,std::uint64_t seed){
    return classify(natural::surfaceHeight(x,z,seed));
}
inline Tile sample(Cell tile,std::uint64_t seed){
    Tile out{};
    for(int z=0;z<Edge;++z)for(int x=0;x<Edge;++x)
        out[z*Edge+x]=at(tile.x*32+(x+.5)*CellMeters,tile.z*32+(z+.5)*CellMeters,seed);
    return out;
}
class Atlas {
    std::unordered_map<Cell,Tile,CellHash> known;
    std::optional<std::uint64_t> seed;
public:
    void clear(){known.clear();seed.reset();}
    std::size_t size() const{return known.size();}
    // A closed map does no sampling. On reopen, old surveyed tiles do not
    // request streaming and each frame builds at most SampleBudget tiles.
    const Tile* tile(Cell c,std::uint64_t s,int& budget){
        c=key(c);
        if(!chartable(c))return nullptr;
        if(seed!=s){known.clear();seed=s;}
        if(const auto found=known.find(c);found!=known.end())return &found->second;
        if(budget<=0)return nullptr;
        --budget;
        return &known.emplace(c,sample(c,s)).first->second;
    }
};
}

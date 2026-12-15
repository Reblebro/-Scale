#pragma once
#include "leviathan-terrain-water-mask.hpp"
#include "leviathan-terrain-page-watch.hpp"

namespace leviathan {
// Cache only canonical occupancy, never velocity or pressure state.
// LabWorld::base is immutable after construction; all runtime terrain,
// construction changes flow through edit/build and reloads through decode.
// Only pages intersecting the wet grid are watched; unrelated distant edits
// do not rebuild the local mask. LabWorld page/load generations are exact.
class TerrainWaterMaskCache {
public:
    struct Counters {std::uint64_t hits{},rebuilds{},rejections{};};
private:
    TerrainPageWatch pageWatch_{};
    scalevr::WetFootprint footprint_{};
    Vec fieldOrigin_{},waterToWorld_{};
    double cellSize_{},density_{},cellMass_{};
    std::optional<TerrainWaterMask> value_;
    Counters counters_{};
    static bool same(const scalevr::WetFootprint& a,const scalevr::WetFootprint& b){
        return a.minX==b.minX&&a.maxX==b.maxX&&a.minZ==b.minZ&&
               a.maxZ==b.maxZ&&a.surface==b.surface;
    }
    bool matches(const scalevr::LabWorld& world,const scalevr::WetFootprint& footprint,
                 const LocalWater& water,Vec waterToWorld)const{
        return value_&&pageWatch_.matches(world)&&same(footprint_,footprint)&&
            fieldOrigin_==water.origin&&waterToWorld_==waterToWorld&&
            cellSize_==water.cellSize&&density_==water.density&&cellMass_==water.cellMass;
    }
    bool remember(const scalevr::LabWorld& world,const scalevr::WetFootprint& footprint,
                  const LocalWater& water,Vec waterToWorld){
        const Vec origin=water.origin+waterToWorld;
        const Vec end=origin+Vec{LocalWater::Side*water.cellSize,
                                 LocalWater::Side*water.cellSize,
                                 LocalWater::Side*water.cellSize};
        if(!pageWatch_.capture(world,origin,end))return false;
        footprint_=footprint;fieldOrigin_=water.origin;
        waterToWorld_=waterToWorld;cellSize_=water.cellSize;density_=water.density;
        cellMass_=water.cellMass;
        return true;
    }
public:
    const TerrainWaterMask* get(const scalevr::LabWorld& world,
        const scalevr::WetFootprint& footprint,const LocalWater& water,Vec waterToWorld){
        if(!finite(water.origin)||!finite(waterToWorld)||
           !std::isfinite(water.cellSize)||water.cellSize<=0||
           !std::isfinite(water.density)||water.density<=0||
           !std::isfinite(water.cellMass)||water.cellMass<=0||
           !std::isfinite(footprint.minX)||!std::isfinite(footprint.maxX)||
           !std::isfinite(footprint.minZ)||!std::isfinite(footprint.maxZ)||
           !std::isfinite(footprint.surface)||footprint.minX>=footprint.maxX||
           footprint.minZ>=footprint.maxZ){
            invalidate();++counters_.rejections;return nullptr;
        }
        if(matches(world,footprint,water,waterToWorld)){
            ++counters_.hits;return &*value_;
        }
        auto next=terrainWaterMask(world,footprint,water,waterToWorld);
        ++counters_.rebuilds;
        if(!next){invalidate();++counters_.rejections;return nullptr;}
        if(!remember(world,footprint,water,waterToWorld)){
            invalidate();++counters_.rejections;return nullptr;
        }
        value_=std::move(*next);
        return &*value_;
    }
    void invalidate(){value_.reset();pageWatch_.invalidate();}
    std::size_t watchedPageCount()const{return pageWatch_.watchedCount();}
    const Counters& counters()const{return counters_;}
    bool ready()const{return value_.has_value();}
};
}

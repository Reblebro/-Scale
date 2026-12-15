#pragma once
#include "vr-world.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

namespace leviathan {
// Exact mutation watch for the terrain pages intersecting one local world
// AABB. LabWorld's global save generation also changes for distant edits;
// those must not force an expensive local geometry rebuild. World identity
// and load generation remain mandatory, and every intersecting page is
// checked before cached geometry may be reused.
class TerrainPageWatch {
    const scalevr::LabWorld* world_{};
    std::uint64_t loadGeneration_{};
    std::array<std::uint16_t,scalevr::WorldPageCount> pages_{};
    std::array<std::uint64_t,scalevr::WorldPageCount> generations_{};
    std::size_t count_{};
public:
    void invalidate(){
        world_=nullptr;loadGeneration_=0;count_=0;
    }
    bool capture(const scalevr::LabWorld& world,Vec lo,Vec hi){
        invalidate();
        if(!finite(lo)||!finite(hi)||!scalevr::LabWorld::interior(lo)||
           !scalevr::LabWorld::interior(hi)||lo.x>hi.x||lo.z>hi.z)return false;
        const int x0=int(std::floor(lo.x))+scalevr::TerrainRadius;
        const int x1=int(std::floor(hi.x))+scalevr::TerrainRadius;
        const int z0=int(std::floor(lo.z))+scalevr::TerrainRadius;
        const int z1=int(std::floor(hi.z))+scalevr::TerrainRadius;
        if(x0<0||z0<0||x1>=scalevr::GridSide||z1>=scalevr::GridSide||
           x0>x1||z0>z1)return false;
        std::array<bool,scalevr::WorldPageCount> seen{};
        for(int z=z0;z<=z1;++z)for(int x=x0;x<=x1;++x){
            const auto page=scalevr::worldPageForCell(z*scalevr::GridSide+x);
            if(page<0||page>=scalevr::WorldPageCount)return false;
            if(!seen[std::size_t(page)]){
                seen[std::size_t(page)]=true;
                pages_[count_++]=static_cast<std::uint16_t>(page);
            }
        }
        if(!count_)return false;
        std::sort(pages_.begin(),pages_.begin()+static_cast<std::ptrdiff_t>(count_));
        for(std::size_t i=0;i<count_;++i)
            generations_[i]=world.pageGeneration[pages_[i]];
        world_=&world;loadGeneration_=world.loadGeneration;
        return true;
    }
    bool matches(const scalevr::LabWorld& world)const{
        if(!world_||world_!=&world||loadGeneration_!=world.loadGeneration||!count_)return false;
        for(std::size_t i=0;i<count_;++i)
            if(generations_[i]!=world.pageGeneration[pages_[i]])return false;
        return true;
    }
    std::size_t watchedCount()const{return count_;}
};
}

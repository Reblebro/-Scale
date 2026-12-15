#pragma once
#include "vr-residency.hpp"
#include <limits>
namespace scalevr {
// Sidecar to the single authoritative physics roster. Does not store or
// integrate mass, momentum, joints, behavior, or any persisted body state.
// Caller supplies stable IDs and complete accepted snapshots at tick boundaries.
struct EntityRegionUpdate {
    std::uint64_t id{};
    Vec center{};
    Box swept{};
};
enum class EntityRegionStatus {Accepted,WrongTick,Roster,InvalidBounds,MissingInterest};
template<std::size_t Capacity> class EntityRegions {
public:
    struct Record {std::uint64_t id{};int owner=-1;Vec center{};};
private:
    std::array<Record,Capacity> records_{};
    std::size_t count_{};
    std::uint64_t tick_{};
    bool initialized_{};
    static bool inside(Vec p,const Box& b){
        for(int a=0;a<3;++a)if(p[a]<b.lo[a]||p[a]>b.hi[a])return false;
        return true;
    }
    static EntityRegionStatus validate(const EntityRegionUpdate& u,Vec previous,const PhysicalResidency& physical){
        if(!finite(u.center)||!finite(previous)||!finite(u.swept.lo)||!finite(u.swept.hi))
            return EntityRegionStatus::InvalidBounds;
        for(int a=0;a<3;++a)if(u.swept.lo[a]>u.swept.hi[a])return EntityRegionStatus::InvalidBounds;
        if(!inside(previous,u.swept)||!inside(u.center,u.swept)||
           !physical.collisionReady(u.center)||!physical.collisionReady(previous)||
           u.swept.lo.x<-TerrainRadius||u.swept.hi.x>TerrainRadius||
           u.swept.lo.z<-TerrainRadius||u.swept.hi.z>TerrainRadius)
            return EntityRegionStatus::InvalidBounds;
        // Horizontal canonical pages only; this does not certify underwater
        // terrain shape, water-domain readiness, or continuous collision.
        for(int i=0;i<ChunkCount;++i){
            const auto b=chunkBounds(i);
            if(u.swept.hi.x<b.x0-TerrainRadius||u.swept.lo.x>b.x1-TerrainRadius||
               u.swept.hi.z<b.z0-TerrainRadius||u.swept.lo.z>b.z1-TerrainRadius)continue;
            if(!physical.requested(i,PhysicalReason::Actor))return EntityRegionStatus::MissingInterest;
        }
        return EntityRegionStatus::Accepted;
    }
    static int owner(Vec p){
        const int x=int(std::floor(p.x))+TerrainRadius,z=int(std::floor(p.z))+TerrainRadius;
        return chunkForCell(z*GridSide+x);
    }
public:
    std::uint64_t tick()const{return tick_;}
    std::size_t size()const{return count_;}
    const Record* find(std::uint64_t id)const{
        for(std::size_t i=0;i<count_;++i)if(records_[i].id==id)return &records_[i];
        return nullptr;
    }
    EntityRegionStatus initialize(std::uint64_t tick,std::span<const EntityRegionUpdate> updates,const PhysicalResidency& physical){
        if(initialized_||updates.empty()||updates.size()>Capacity)return EntityRegionStatus::Roster;
        std::array<Record,Capacity> next{};
        for(std::size_t i=0;i<updates.size();++i){
            const auto& u=updates[i];
            if(!u.id)return EntityRegionStatus::Roster;
            for(std::size_t j=0;j<i;++j)if(next[j].id==u.id)return EntityRegionStatus::Roster;
            const auto status=validate(u,u.center,physical);
            if(status!=EntityRegionStatus::Accepted)return status;
            next[i]={u.id,owner(u.center),u.center};
        }
        records_=next;count_=updates.size();tick_=tick;initialized_=true;
        return EntityRegionStatus::Accepted;
    }
    EntityRegionStatus commit(std::uint64_t tick,std::span<const EntityRegionUpdate> updates,const PhysicalResidency& physical){
        if(!initialized_||tick_==std::numeric_limits<std::uint64_t>::max()||tick!=tick_+1)
            return EntityRegionStatus::WrongTick;
        if(updates.size()!=count_)return EntityRegionStatus::Roster;
        auto next=records_;std::array<bool,Capacity> seen{};
        for(const auto& u:updates){
            std::size_t i=0;while(i<count_&&records_[i].id!=u.id)++i;
            if(i==count_||seen[i])return EntityRegionStatus::Roster;
            const auto status=validate(u,records_[i].center,physical);
            if(status!=EntityRegionStatus::Accepted)return status;
            seen[i]=true;next[i]={u.id,owner(u.center),u.center};
        }
        records_=next;tick_=tick;
        return EntityRegionStatus::Accepted;
    }
};
}

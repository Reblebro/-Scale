#pragma once
#include "leviathan-structure.hpp"
#include <span>

namespace leviathan::structure {
// Semantic checkpoint boundary for existing authoritative fragments.
// NOT a save-file schema, ID allocator, second region registry, or clock.
// Caller owns globally unique IDs, a coherent accepted tick and an immutable
// World snapshot. This first envelope forbids reusing an active source cell;
// that needs a generation/transaction contract from W01/W10.
struct FragmentRecord {
    std::uint64_t id{};
    Fragment fragment;
};
enum class CheckpointStatus {Accepted,Capacity,Identity,Material,PhysicalState,SourceUnavailable,SourceConflict};
inline bool validFragmentState(const Fragment& f){
    const auto law=materialLaw(f.material);
    if(!law||!movableMaterial(f.material)||f.matter!=FullVolume||
       f.rigid.body.mass!=law->density||f.rigid.body.volume!=1.||
       f.rigid.body.area!=1.||!f.rigid.valid())return false;
    const double i=law->density/6.;
    if(f.rigid.inertia!=Vec{i,i,i})return false;
    const auto q=f.rigid.orientation;
    const double norm=std::hypot(std::hypot(q.x,q.y),std::hypot(q.z,q.w));
    return std::isfinite(norm)&&std::abs(norm-1.)<=1e-10&&
        finite(f.rigid.body.momentum())&&finite(f.rigid.omega())&&
        std::isfinite(f.rigid.energy());
}
// The source journal must have been restored already; never erase terrain
// to make an inconsistent dynamic record appear valid. No changes on reject.
// Readiness is supplied by the canonical occupancy owner (not visibility).
template<class Ready>
CheckpointStatus validateFragmentCheckpoint(const World& w,std::span<const FragmentRecord> records,Ready&& ready){
    if(records.size()>MaxFragments)return CheckpointStatus::Capacity;
    std::set<std::uint64_t> ids;
    std::set<Cell> sources;
    for(const auto& record:records){
        const auto& f=record.fragment;
        if(!record.id||!ids.insert(record.id).second||!sources.insert(f.source).second)
            return CheckpointStatus::Identity;
        if(!movableMaterial(f.material)||!materialLaw(f.material)||f.matter!=FullVolume)
            return CheckpointStatus::Material;
        if(!validFragmentState(f))return CheckpointStatus::PhysicalState;
        const auto p=f.source;
        if(p.x< -2048||p.x>=2048||p.z< -2048||p.z>=2048||
           p.y<1||p.y>=w.heightLimit()||!ready(p))
            return CheckpointStatus::SourceUnavailable;
        if(w.sample(0,p).amount!=0||!w.playerOwned(0,p))
            return CheckpointStatus::SourceConflict;
    }
    return CheckpointStatus::Accepted;
}
// Restore semantic state into an unpublished trial roster, after validation.
// Caller must still stage other actors, registry, clock and persistence
// metadata together before publishing. No disk I/O or schema modification.
template<class Ready>
CheckpointStatus restoreFragmentCheckpoint(const World& w,std::span<const FragmentRecord> records,
        std::vector<FragmentRecord>& trial,Ready&& ready){
    const auto status=validateFragmentCheckpoint(w,records,ready);
    if(status!=CheckpointStatus::Accepted)return status;
    std::vector<FragmentRecord> next(records.begin(),records.end());
    trial.swap(next);
    return CheckpointStatus::Accepted;
}
}

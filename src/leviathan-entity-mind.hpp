#pragma once
#include "leviathan-tail-intent.hpp"
#include "vr-entity-residency.hpp"

namespace leviathan::behavior {
// Non-owning behavior state for a caller-provided stable entity ID.
// Tick is the number of committed physics steps (same convention as
// EntityRegions::tick), not the next presentation frame number.
struct EntityMind {
    std::uint64_t id{},committedTick{};
    Memory memory{};
};
struct StagedMind {
    EntityMind next{};
    TailRequest request{};
};
// No state mutation: this can be evaluated inside the owning scene's
// physical tick transaction. The caller must pair it with the same actor,
// trial body/field and complete roster before publishing any state.
template<std::size_t N,class Clearance>
std::optional<StagedMind> stageMind(const EntityMind& mind,
    const scalevr::EntityRegions<N>& regions,const PointTail& actor,
    const LocalWater& water,const Profile& profile,double yawRate,
    std::uint64_t tick,Vec goal,Clearance&& clearance){
    const auto* record=regions.find(mind.id);
    if(!mind.id||!record||mind.committedTick!=tick||regions.tick()!=tick||
       tick==std::numeric_limits<std::uint64_t>::max()||
       record->center!=actor.rigid.body.position||
       (mind.memory.initialized&&(tick==0||mind.memory.lastTick!=tick-1))||
       !finite(water.origin)||!std::isfinite(water.cellSize)||water.cellSize<=0.||
       !std::isfinite(water.density)||water.density<=0.)return {};
    StagedMind trial;
    trial.next=mind;
    trial.request=decideTail(trial.next.memory,profile,yawRate,actor,water,tick,goal,clearance);
    if(!trial.request.behavior.accepted)return {};
    trial.next.committedTick=tick+1;
    return trial;
}
// Validate the new roster and body before publishing the mind. Return a
// value, not a partial commit. Caller publishes all accepted trial states
// together. This does not serialize IDs or change the scene clock.
template<std::size_t N>
std::optional<EntityMind> acceptMind(const EntityMind& old,
    const StagedMind& trial,const scalevr::EntityRegions<N>& nextRegions,
    const PointTail& nextActor){
    const auto* record=nextRegions.find(old.id);
    if(!old.id||!record||old.committedTick==std::numeric_limits<std::uint64_t>::max()||
       trial.next.id!=old.id||trial.next.committedTick!=old.committedTick+1||
       nextRegions.tick()!=trial.next.committedTick||
       !trial.request.behavior.accepted||!trial.next.memory.initialized||
       trial.next.memory.lastTick!=old.committedTick||
       record->center!=nextActor.rigid.body.position||!nextActor.rigid.valid()||
       !std::isfinite(trial.next.memory.remainingJoules)||
       trial.next.memory.remainingJoules<0.||
       trial.next.memory.remainingJoules>old.memory.remainingJoules)return {};
    return trial.next;
}
}

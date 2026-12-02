#pragma once
#include "world.hpp"
#include <array>
#include <algorithm>

namespace civilization {
// Existing material IDs and inventory units: no new save IDs, free currency,
// or exchange cycle. Metal and quartz directly feed North's existing shop.
struct Offer { const char* role; int input, cost, output, quantity; };
inline constexpr std::array<Offer,3> Offers{{
    {"Sentinel",Stone,3,Iron,1},
    {"Forager",Timber,3,Copper,1},
    {"Merchant",Clay,3,Quartz,1}
}};
inline const Offer& offer(int role){return Offers[std::clamp(role,0,2)];}
inline constexpr int MaxReputation=100;
inline constexpr std::int64_t InventoryLimit=std::int64_t(999999)*FullBlock;
inline int reputation(int value){return std::clamp(value,0,MaxReputation);}
inline void greet(int& trust){trust=std::max(1,reputation(trust));}
enum class Exchange { Done, Insufficient, Full };
inline Exchange exchange(std::array<std::int64_t,ItemLimit>& bag,int role,int& trust){
    const auto& o=offer(role);
    const auto cost=std::int64_t(o.cost)*FullBlock, reward=std::int64_t(o.quantity)*FullBlock;
    if(bag[o.input]<cost)return Exchange::Insufficient;
    if(bag[o.output]<0 || bag[o.output]>InventoryLimit-reward)return Exchange::Full;
    // Both balances and reputation change together; no rewards on failed trades.
    bag[o.input]-=cost;bag[o.output]+=reward;
    trust=std::min(MaxReputation,reputation(trust)+2);
    return Exchange::Done;
}
// A guard encounter must compare like-sized actors. Surface populations
// use microscopic cells; hidden camps retain their existing unit scale.
inline bool guardEncounterScale(double predator,double guardCell){
    return std::isfinite(predator) && std::isfinite(guardCell) &&
        guardCell>0 && predator>=.5*guardCell && predator<=2.*guardCell;
}
inline bool peaceful(bool armed,int health,bool defending,double attackAge){
    return !armed && health==110 && !defending && attackAge<0;
}
inline double restDuration(int role,int patrolIndex,bool night){
    const double base=.65+std::fmod(double(role*3+patrolIndex)*1.93,2.1);
    return base+(night?(role==0?.5:2.5):(role==2?.8:0.));
}
inline int patrolPost(int role,int index,bool night){
    // Sentinel checks the chest/gates at night. Foragers and merchants take
    // their own staggered paths and use longer rests after dark.
    if(night && role==0)return (index%2)?4:5;
    return (index*5+role*3)%16;
}
}

#pragma once
#include "world.hpp"
#include <array>
#include <algorithm>
#include <string>
#include <string_view>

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
inline bool peaceful(bool armed,int health,bool defending,double attackAge){
    return !armed && health==110 && !defending && attackAge<0;
}
// A witness can exist elsewhere in the same realm without being a local
// danger. Hold the social caution briefly, but never pursue an absent threat.
inline bool defenseUpdate(bool& defending,double& quiet,double seconds,
                          bool nearby,bool triggered){
    constexpr double settleTime=.55;
    if(nearby && (defending || triggered)){
        defending=true;quiet=settleTime;
    }else if(defending){
        quiet=std::max(0.,quiet-seconds);
        if(quiet<=0.)defending=false;
    }
    return nearby && defending;
}

enum class ChestAlert { Unchanged, Entered, Cleared };
inline ChestAlert chestAlert(bool& alert,double& quiet,double distance,bool fighting,double seconds){
    if(distance<10.5){
        const bool first=!alert;
        alert=true;quiet=0.;
        return first?ChestAlert::Entered:ChestAlert::Unchanged;
    }
    if(!alert)return ChestAlert::Unchanged;
    if(fighting||distance<=16.){
        quiet=0.;
        return ChestAlert::Unchanged;
    }
    quiet+=seconds;
    if(quiet>=6.){
        alert=false;quiet=0.;
        return ChestAlert::Cleared;
    }
    return ChestAlert::Unchanged;
}

inline bool patrolStalled(double blocked){return blocked>2.8;}
inline bool obstructionStep(double& blocked,double seconds,bool moved,bool detouring){
    if(moved){blocked=0.;return false;}
    // A failed sidestep is still part of the same obstruction. Count until
    // an actual movement sweep succeeds or the patrol picks another post.
    blocked+=seconds;
    return blocked>.75 && !detouring;
}

// Use the same game's interaction input as the reticle mode.
inline std::string socialPrompt(const char* role,bool armed,bool available,bool trading,
                                std::string_view interact){
    std::string label=std::string("Goblin ")+role;
    if(armed)return label+" | Holster";
    if(!available)return label+" | Unavailable";
    return label+" | "+std::string(interact)+(trading?" Trade":" Greet");
}
inline double coolSuspicion(double value,double seconds){
    return std::max(0.,value-seconds*.15);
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

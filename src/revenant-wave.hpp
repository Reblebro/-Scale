#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "lifebloom-progression.hpp"

namespace revenant {
// A per-world, per-realm ledger. Rewards and the next wave transition are
// written in the same ordinary save snapshot as the player's inventory.
struct Wave {
    static constexpr int MaxWave=1000000;
    bool enabled=false, active=false;
    int number=1, kills=0;
    double wait=8.0;
    int anchorX=-1,anchorZ=-1;
    int population() const noexcept {return 6+2*std::min(7,number-1);}
    void enable(bool legacyInProgress) noexcept {
        if(enabled)return;
        enabled=true;active=legacyInProgress;wait=legacyInProgress?0.:8.;
    }
    bool tick(double dt) noexcept {
        if(!enabled || active)return false;
        if(std::isfinite(dt) && dt>0)wait=std::max(0.,wait-dt);
        return wait<=0;
    }
    void begin(int x,int z) noexcept {active=true;kills=0;wait=0;anchorX=x;anchorZ=z;}
    void killed() noexcept {if(active)kills=std::min(20,kills+1);}
    // Caller invokes only when the living hostile mask is empty. A wave
    // with no player kills (blocked spawns or predator-only clear) pays nothing.
    int finish() noexcept {
        if(!active)return 0;
        const int reward=kills>0?number:0;
        if(reward && number<MaxWave)++number;
        active=false;kills=0;wait=12.;anchorX=anchorZ=-1;
        return reward;
    }
    bool restore(int n,int running,int count,double seconds,int x,int z,int width,int depth) noexcept {
        const bool legacy=x==-1 && z==-1;
        if(n<1 || n>MaxWave || (running!=0 && running!=1) || count<0 || count>20 ||
           !std::isfinite(seconds) || seconds<0 || seconds>12 ||
           (!legacy && (x<1 || x>=width-1 || z<1 || z>=depth-1)) ||
           (!running && (count!=0 || !legacy)) || (running && seconds!=0))return false;
        enabled=true;number=n;active=running!=0;kills=count;wait=seconds;anchorX=x;anchorZ=z;
        return true;
    }
};
struct Reward {int timber,stone,iron,copper,quartz,rounds,crystals;};
inline Reward rewardFor(int wave) noexcept {
    const int tier=std::clamp(wave,1,30);
    return {3+tier,4+tier,2+tier/2,1+tier/3,1+tier/4,8+2*tier,wave%5==0?1:0};
}
// A completed wave and its material grant share Nexus's receipt gate.
// Keep a cleared wave pending if the wallet is full; never advance and lose
// its reward or issue resources a second time after a repeated receipt.
enum class Settlement { NoReward, Paid, AlreadyPaid, Pending, Invalid };
struct Completion {Settlement state;int wave;int credits;};
inline Completion settle(Wave& w,lifebloom::Progression& p,int family,int depth) noexcept {
    if(!w.active)return {Settlement::Invalid,0,0};
    if(w.kills==0){w.finish();return {Settlement::NoReward,0,0};}
    const int n=w.number;
    const int previous=p.completedWave(family,depth);
    if(previous<0)return {Settlement::Invalid,n,0};
    if(previous>=n){w.finish();return {Settlement::AlreadyPaid,n,0};}
    if(previous+1!=n)return {Settlement::Invalid,n,0};
    const int credits=5+2*std::min(n,30);
    if(!p.canEarn(credits))return {Settlement::Pending,n,credits};
    if(!p.claimWave(family,depth,n,credits))return {Settlement::Invalid,n,0};
    w.finish();
    return {Settlement::Paid,n,credits};
}
inline double speed(int wave,int id) noexcept {
    return (id%3==0?2.55:id%3==1?2.05:1.65)+.045*std::clamp(wave-1,0,20);
}
inline double attackInterval(int wave,int id) noexcept {
    return std::max(.52,(id%3==0?.80:id%3==1?1.05:1.30)-.018*std::clamp(wave-1,0,20));
}
}

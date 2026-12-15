#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <type_traits>

namespace leviathan {
// Extracted from verified distributed-wake OceanClock (d9991cbe).
// Integer time: 120 units per ns, one billion per physics tick.
// No renderer dependency. Callback owns exactly one complete physics tick.
class OceanClock {
public:
    static constexpr std::uint64_t Rate=120, UnitsPerTick=1'000'000'000, MaxTicksPerAdvance=6;
    static constexpr double Dt=1./Rate;
    enum class TickDecision {Commit,CommitStop,Reject};
    struct Result{std::uint64_t stepped{},discarded{};double alpha{};bool rejected{};};
    std::uint64_t ticks()const{return tick_;}
    std::uint64_t fractionUnits()const{return fraction_;}
    std::uint64_t discardedTicks()const{return discarded_;}
    std::uint64_t discardedFractionUnits()const{return discardedFraction_;}
    void discardFraction(){discardedFraction_+=fraction_;fraction_=0;}
    // Tracking discontinuities reject the entire elapsed interval, not just
    // the six-tick catch-up remainder. Preserve exact discarded time.
    void discardElapsed(std::uint64_t ns){
        const auto units=(ns%UnitsPerTick)*Rate+fraction_;
        discarded_+=(ns/UnitsPerTick)*Rate+units/UnitsPerTick;
        discardedFraction_+=units%UnitsPerTick;fraction_=0;
    }
    template<class Tick>
    Result advance(std::chrono::nanoseconds elapsed,Tick&& step){
        if(elapsed.count()<=0)return {0,0,double(fraction_)/UnitsPerTick};
        const auto ns=static_cast<std::uint64_t>(elapsed.count());
        const auto units=(ns%UnitsPerTick)*Rate+fraction_;
        const auto due=(ns/UnitsPerTick)*Rate+units/UnitsPerTick;
        fraction_=units%UnitsPerTick;
        const auto run=std::min(due,MaxTicksPerAdvance);
        // Drop whole missed ticks rather than sprinting through a long pause
        // or leaving a backlog for the next frame. Retain only the fraction.
        std::uint64_t executed=0;bool rejected=false;
        for(;executed<run;){
            // bool callbacks may stop after an accepted tick (water exit).
            // A false result does not reject the already executed tick.
            bool proceed=true;
            using Return=std::invoke_result_t<Tick&,std::uint64_t,double>;
            if constexpr(std::is_same_v<Return,TickDecision>){
                const auto result=step(tick_,Dt);
                if(result==TickDecision::Reject){rejected=true;break;}
                proceed=result==TickDecision::Commit;
            }else if constexpr(std::is_same_v<Return,bool>)
                proceed=step(tick_,Dt);
            else step(tick_,Dt);
            ++tick_;++executed;
            if(!proceed)break;
        }
        discarded_+=due-executed;
        return {executed,due-executed,double(fraction_)/UnitsPerTick,rejected};
    }
private:
    std::uint64_t tick_{},fraction_{},discarded_{},discardedFraction_{};
};
}

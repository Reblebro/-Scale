#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace scalevr {

struct TimingSamples {
    unsigned count{};
    double totalMs{}, peakMs{};
    void add(std::uint64_t ns) {
        const double ms=double(ns)/1'000'000;
        ++count;
        totalMs+=ms;
        peakMs=std::max(peakMs,ms);
    }
    double meanMs() const { return count?totalMs/count:0.; }
};

enum class FrameOutcome { submitted, runtimeSkip, invalidViews, imageWait };

inline constexpr std::uint64_t Target120HzNs=8'333'333;
struct FrameTiming {
    unsigned frames{}, runtimeSkips{}, invalidViews{}, imageWaits{}, submitOverBudget{},target120Misses{};
    std::int64_t lastPeriodNs{};
    TimingSamples submitWall, stereoGpu;
    void finish(FrameOutcome outcome,std::uint64_t elapsedNs,std::int64_t periodNs) {
        ++frames;
        lastPeriodNs=periodNs;
        switch(outcome){
            case FrameOutcome::submitted:
                submitWall.add(elapsedNs);
                if(elapsedNs>Target120HzNs)++target120Misses;
                if(periodNs>0&&elapsedNs>static_cast<std::uint64_t>(periodNs))
                    ++submitOverBudget;
                break;
            case FrameOutcome::runtimeSkip: ++runtimeSkips; break;
            case FrameOutcome::invalidViews: ++invalidViews; break;
            case FrameOutcome::imageWait: ++imageWaits; break;
        }
    }
};

// Standalone policy, no GLES calls or allocations. Only ended queries can
// be polled, and a false availability never performs a result read.
template<std::size_t N>
class GpuQueryQueue {
    static_assert(N>0);
    enum class State { idle, active, pending, invalid };
    std::array<State,N> slots_{};
public:
    std::optional<std::size_t> start(){
        if(std::find(slots_.begin(),slots_.end(),State::active)!=slots_.end())
            return std::nullopt;
        for(std::size_t i=0;i<N;++i) if(slots_[i]==State::idle){
            slots_[i]=State::active;
            return i;
        }
        return std::nullopt;
    }
    void finish(std::size_t i){ if(slots_.at(i)==State::active) slots_[i]=State::pending; }
    void invalidate(){
        for(auto& s:slots_) if(s==State::pending) s=State::invalid;
    }
    template<class Available,class Read,class Disjoint>
    TimingSamples collect(Available available,Read read,Disjoint disjoint){
        TimingSamples batch;
        if(std::none_of(slots_.begin(),slots_.end(),[](State s){
            return s==State::pending||s==State::invalid;
        })) return batch;

        if(disjoint()) invalidate();
        for(std::size_t i=0;i<N;++i){
            auto& s=slots_[i];
            if((s!=State::pending&&s!=State::invalid)||!available(i)) continue;
            if(s==State::pending) batch.add(read(i));
            s=State::idle;
        }
        // A discontinuity can occur between the first check and a result
        // read. Do not publish that batch or accept other in-flight samples.
        if(batch.count&&disjoint()){
            invalidate();
            return {};
        }
        return batch;
    }
};
} // namespace scalevr

#pragma once
#include <array>
#include <cstdint>
#include <istream>
#include <ostream>

namespace lifebloom {
// Campaign-local economy. Inventory and the reward receipt are persisted in
// the same world.save transaction. All calls belong to the gameplay thread.
class Progression {
public:
    static constexpr std::int64_t MaxCredits=1'000'000'000;
    static constexpr int Families=2,Depths=7,MaxWave=1'000'000;
    using WaveReceipts=std::array<std::array<int,Depths>,Families>;
private:
    std::int64_t balance_=0;
    WaveReceipts completed_{};
    static bool realm(int family,int depth) noexcept {
        return family>=0 && family<Families && depth>=0 && depth<Depths;
    }
public:
    std::int64_t balance() const noexcept {return balance_;}
    int completedWave(int family,int depth) const noexcept {
        return realm(family,depth)?completed_[family][depth]:-1;
    }
    bool canEarn(std::int64_t credits) const noexcept {
        return credits>0 && credits<=MaxCredits-balance_;
    }
    bool earn(std::int64_t credits) noexcept {
        if(!canEarn(credits))return false;
        balance_+=credits;return true;
    }
    bool spend(std::int64_t credits) noexcept {
        if(credits<=0 || credits>balance_)return false;
        balance_-=credits;return true;
    }
    // No arbitrary reward IDs or unbounded receipt storage. Each encounter
    // advances exactly once. A full wallet leaves the reward unclaimed.
    bool claimWave(int family,int depth,int wave,std::int64_t credits) noexcept {
        if(!realm(family,depth) || wave<1 || wave>MaxWave ||
           wave!=completed_[family][depth]+1 || !canEarn(credits))return false;
        balance_+=credits;
        completed_[family][depth]=wave;
        return true;
    }
    void write(std::ostream& out) const {
        out<<"lifebloom_progress 1 "<<balance_;
        for(const auto& family:completed_)for(const int wave:family)out<<' '<<wave;
        out<<'\n';
    }
    // The caller has consumed the record key. Reject unknown schemas,
    // truncated, negative, overflowing or trailing fields without mutation.
    bool read(std::istream& in) {
        int schema=0;std::int64_t balance=0;WaveReceipts waves{};
        if(!(in>>schema>>balance) || schema!=1 || balance<0 || balance>MaxCredits)return false;
        for(auto& family:waves)for(auto& wave:family)
            if(!(in>>wave) || wave<0 || wave>MaxWave)return false;
        in>>std::ws;
        if(!in.eof())return false;
        balance_=balance;completed_=waves;return true;
    }
};
}

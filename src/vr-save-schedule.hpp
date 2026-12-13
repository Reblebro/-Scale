#pragma once
#include <algorithm>
#include <chrono>
#include <optional>

namespace scalevr {
// Coalesce a short burst, but a stream of edits must eventually reach the
// storage worker. This governs enqueue times, not disk completion.
class SaveSchedule {
public:
    using Clock=std::chrono::steady_clock;
    using Time=Clock::time_point;
private:
    std::optional<Time> firstEdit,retryAt;
    Time quietAt{};
public:
    void edited(Time now){
        if(!firstEdit)firstEdit=now;
        quietAt=now+std::chrono::seconds(2);
    }
    bool due(Time now)const{
        if(firstEdit)return now>=std::min(quietAt,*firstEdit+std::chrono::seconds(5));
        return retryAt&&now>=*retryAt;
    }
    void attempted(Time now){
        firstEdit.reset();
        retryAt=now+std::chrono::seconds(5);
    }
    void clear(){
        firstEdit.reset();
        retryAt.reset();
    }
};
}

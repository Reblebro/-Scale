#include "../src/vr-save-schedule.hpp"
#include <cassert>
#include <iostream>
#include <vector>

int main(){
    using namespace scalevr;
    using namespace std::chrono_literals;
    using namespace std::chrono;
    const SaveSchedule::Time start{};
    SaveSchedule single;
    assert(!single.due(start+60s));
    single.edited(start);
    assert(!single.due(start+1999ms));
    assert(single.due(start+2s));
    single.attempted(start+2s);
    assert(!single.due(start+6999ms));
    assert(single.due(start+7s));
    single.clear();
    assert(!single.due(start+60s));

    SaveSchedule burst;
    burst.edited(start);
    burst.edited(start+1500ms);
    assert(!burst.due(start+3499ms));
    assert(burst.due(start+3500ms));

    SaveSchedule sustained;
    std::vector<int> attempts;
    for(int ms=0;ms<=16000;ms+=250){
        const auto now=start+milliseconds(ms);
        sustained.edited(now);
        if(sustained.due(now)){attempts.push_back(ms);sustained.attempted(now);}
    }
    assert((attempts==std::vector<int>{5000,10250,15500}));
    // A new revision may be saved while the old one's retry is still pending.
    SaveSchedule fresh;
    fresh.edited(start);
    fresh.attempted(start+1s); // focus loss before the normal debounce
    fresh.edited(start+1250ms);
    assert(!fresh.due(start+3249ms));
    assert(fresh.due(start+3250ms));
    fresh.clear();
    assert(!fresh.due(start+6s));
    std::cout<<"PASS quiet period, continuous edit deadline, retry and early focus-loss save\n";
}

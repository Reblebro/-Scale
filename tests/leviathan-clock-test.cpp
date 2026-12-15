#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace leviathan;
using namespace std::chrono_literals;
int main(){
    for(int hz:{72,90,120}){
        OceanClock c;std::uint64_t last=0,seen=0;
        for(int i=1;i<=hz*3;++i){
            auto next=std::uint64_t(i)*1'000'000'000/hz;
            auto r=c.advance(std::chrono::nanoseconds(next-last),[&](auto id,double dt){
                assert(id==seen++&&dt==OceanClock::Dt);
            });
            assert(!r.discarded&&r.alpha>=0&&r.alpha<1);
            last=next;
        }
        assert(c.ticks()==360&&seen==360&&c.fractionUnits()==0);
    }
    OceanClock c;
    auto r=c.advance(2s,[](auto,double){});
    assert(r.stepped==6&&r.discarded==234&&c.discardedTicks()==234);
    assert(c.advance(0ns,[](auto,double){assert(false);}).stepped==0);
    assert(c.advance(-1ns,[](auto,double){assert(false);}).stepped==0);
    r=c.advance(8333333ns,[](auto,double){assert(false);});
    assert(r.stepped==0&&c.fractionUnits()==999999960);
    r=c.advance(1ns,[](auto,double){});
    assert(r.stepped==1&&c.fractionUnits()==80);
    c.discardFraction();assert(c.discardedFractionUnits()==80&&c.fractionUnits()==0);
    c.discardElapsed(500000000);assert(c.discardedTicks()==294&&c.fractionUnits()==0);
    r=c.advance(50ms,[](auto,double){return false;});
    assert(r.stepped==1&&r.discarded==5&&c.ticks()==8&&c.discardedTicks()==299);
    OceanClock large;
    r=large.advance(std::chrono::nanoseconds::max(),[](auto,double){});
    assert(r.stepped==6&&r.discarded>1000000&&r.alpha>=0&&r.alpha<1);
    std::cout<<"PASS exact 72/90/120 Hz: 360 ticks each, zero remainder; bounded stall 6 executed/234 discarded; tracking gap 60 discarded; early exit 1 executed/5 discarded\n";
}

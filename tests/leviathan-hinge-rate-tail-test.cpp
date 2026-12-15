// Exact W08 #116 header is staged only in CI; this fixture opts in via
// the public stop configuration, without modifying W08's production source.
#include "../src/leviathan-dynamic-tail.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
int main(){
    unsigned invalid=0,rejected=0,completed=0;double maxRatio=0;
    for(auto s:{ReefFish,Leviathan}){
        for(double effort:{.6,1.})for(double phase:{0.,Pi*.5,Pi,Pi*1.5})for(double bend:{-.8,.8}){
            LocalWater w(10.,{-60,-110,-60});DynamicTail a(s,{0,-40,0});
            a.phase=phase;a.stop.maxRelativeRate=s.maxJointRate;
            double peak=0;unsigned ticks=0;bool bad=false;
            for(;ticks<720;++ticks){
                const auto before=a;const auto field=w.velocity;
                const auto z=a.step(w,{effort,bend});
                if(!z.accepted){
                    assert(a.center()==before.center()&&a.momentum()==before.momentum()&&a.phase==before.phase&&w.velocity==field);
                    ++rejected;break;
                }
                peak=std::max(peak,std::abs(z.rate)/s.maxJointRate);
                if(std::abs(z.rate)>s.maxJointRate*1.05+1e-8||z.gap>=.01*s.length||
                   std::abs(z.angle)>s.amplitude+.005||z.tilt>=.05||
                   z.motorWork+z.thrustWork>s.power*effort*Step+1e-7){
                    ++invalid;bad=true;break;
                }
            }
            completed+=ticks==720&&!bad;
            maxRatio=std::max(maxRatio,peak);
            std::cout<<std::setprecision(12)<<"W09_RATE length="<<s.length<<" effort="<<effort
                     <<" phase="<<phase<<" bend="<<bend<<" ticks="<<ticks<<" peak_rate_ratio="<<peak
                     <<" invalid="<<bad<<'\n';
        }
    }
    std::cout<<"W09_RATE_SUMMARY cases=32 completed="<<completed<<" rejected="<<rejected
             <<" accepted_invalid="<<invalid<<" max_rate_ratio="<<maxRatio<<'\n';
    // A rejected configuration is not an accepted creature. Retain exact
    // counts and never silently certify incomplete steering cases.
    assert(invalid==0);
    assert(completed==32);
}

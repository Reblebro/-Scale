// Mining's heap and single-chip shortcut must match the former stable
// distance sort, including exact distance ties at cell boundaries.
#include "world.hpp"
#include <array>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>

struct Candidate {double distance;Cell cell;int ordinal;};
int main(){
    int cases=0;
    for(double ax:{-.5,-.1,0.,.1,.25,.5,.75,1.,1.5})
        for(double ay:{-.5,0.,.01,.5,1.25})
            for(double az:{-.5,0.,.5,1.,1.5}){
                const Vec center{ax,ay,az};
                std::array<Candidate,125> nearby{};
                int count=0;
                for(int z=-2;z<=2;++z)for(int y=-2;y<=2;++y)for(int x=-2;x<=2;++x){
                    const Cell p{x,y,z};
                    const Vec d=p.v()+Vec{.5,.5,.5}-center;
                    nearby[count]={dot(d,d),p,count};
                    ++count;
                }
                auto ordered=nearby;
                std::stable_sort(ordered.begin(),ordered.end(),[](const Candidate& a,const Candidate& b){return a.distance<b.distance;});
                const auto later=[](const Candidate& a,const Candidate& b){
                    return a.distance==b.distance?a.ordinal>b.ordinal:a.distance>b.distance;
                };
                const auto first=std::min_element(nearby.begin(),nearby.end(),[&](const Candidate& a,const Candidate& b){return later(b,a);});
                assert(first->cell==ordered.front().cell);
                std::make_heap(nearby.begin(),nearby.end(),later);
                for(int i=0;i<125;++i){
                    std::pop_heap(nearby.begin(),nearby.begin()+count,later);
                    assert(nearby[--count].cell==ordered[i].cell);
                }
                ++cases;
            }
    std::cout<<"PASS "<<cases<<" exact closest-first / tied-distance orders\n";
}

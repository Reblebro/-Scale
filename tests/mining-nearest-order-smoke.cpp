// Mining's heap and single-chip shortcut must match the former stable
// distance sort, including exact distance ties at cell boundaries.
#include "world.hpp"
#include "mining-search.hpp"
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
                // O(1) axis selection must be identical to the original
                // stable sort, including exact center-boundary ties.
                assert(miningsearch::nearestInFive({0,0,0},center)==ordered.front().cell);
                for(const Cell origin:{Cell{13,-4,20},Cell{-19,30,-17}}){
                    const Vec shifted=center+origin.v();
                    assert(miningsearch::nearestInFive(origin,shifted)==origin+ordered.front().cell);
                }
                std::make_heap(nearby.begin(),nearby.end(),later);
                for(int i=0;i<125;++i){
                    std::pop_heap(nearby.begin(),nearby.begin()+count,later);
                    assert(nearby[--count].cell==ordered[i].cell);
                }
                ++cases;
            }
    // Cache every position in the bounded 13^3 connected-brush domain.
    // Visited bits must survive eligibility checks and vice versa.
    miningsearch::StrokeFlags flags;
    const Cell anchor{13,9,-17};
    int evaluations=0;
    for(int z=-6;z<=6;++z)for(int y=-6;y<=6;++y)for(int x=-6;x<=6;++x){
        const Cell p=anchor+Cell{x,y,z};
        const bool permitted=(x+y+z)%3==0;
        assert(flags.markSeen(p,anchor));
        assert(!flags.markSeen(p,anchor));
        assert(flags.eligible(p,anchor,[&](Cell q){
            assert(q==p);
            ++evaluations;
            return permitted;
        })==permitted);
        assert(flags.eligible(p,anchor,[&](Cell){
            ++evaluations;
            return !permitted;
        })==permitted);
        assert(!flags.markSeen(p,anchor));
    }
    assert(evaluations==13*13*13);
    std::cout<<"PASS "<<cases<<" exact closest-first / tied-distance orders and "
             <<evaluations<<" cached brush cells\n";
}

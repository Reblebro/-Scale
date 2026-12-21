#pragma once
#include "world-threads.hpp"
#include <array>
#include <cmath>
#include <limits>
#include <queue>
#include <vector>

namespace keeper_trail {
struct Post {
    Vec foot;
    // Heading in the world plane, pointing to the next stretch of trail.
    Vec onward;
};
using Layout=std::vector<Post>;
namespace detail {
inline constexpr double MaxRise=.62;
inline constexpr double MinGround=24.9;
inline constexpr int Buffer=9;
inline constexpr int MaxSide=88;

template<class Height,class Clear>
Layout route(Vec from,Vec to,const Height& height,const Clear& clear) {
    if(!std::isfinite(from.x)||!std::isfinite(from.z)||!std::isfinite(to.x)||
       !std::isfinite(to.z)||std::max({std::abs(from.x),std::abs(from.z),
        std::abs(to.x),std::abs(to.z)})>1e6)return {};
    const auto start=floorCell({from.x,0,from.z}),finish=floorCell({to.x,0,to.z});
    const int west=std::min(start.x,finish.x)-Buffer;
    const int north=std::min(start.z,finish.z)-Buffer;
    const int w=std::abs(start.x-finish.x)+2*Buffer+1;
    const int h=std::abs(start.z-finish.z)+2*Buffer+1;
    if(w>MaxSide||h>MaxSide||start==finish)return {};
    const auto index=[=](int x,int z){return (z-north)*w+x-west;};
    const auto foot=[=](int id,double y){return Vec{west+id%w+.5,y,north+id/w+.5};};
    const int initial=index(start.x,start.z),goal=index(finish.x,finish.z);
    struct Node {
        double height=std::numeric_limits<double>::quiet_NaN();
        double cost=std::numeric_limits<double>::infinity();
        int parent=-1;
        bool sampled=false;
    };
    std::vector<Node> nodes(w*h);
    const auto evaluate=[&](int id){
        auto& n=nodes[id];
        if(n.sampled)return std::isfinite(n.height);
        n.sampled=true;
        auto p=foot(id,0);
        p.y=height(p.x,p.z);
        if(!std::isfinite(p.y)||p.y<MinGround||!clear(p))return false;
        n.height=p.y;
        return true;
    };
    if(!evaluate(initial)||!evaluate(goal))return {};
    constexpr std::array<std::pair<int,int>,8> offsets{{
        {1,0},{0,1},{-1,0},{0,-1},{1,1},{-1,1},{-1,-1},{1,-1}}};
    const auto edge=[&](int a,int b){
        if(!evaluate(b)||std::abs(nodes[a].height-nodes[b].height)>MaxRise)return false;
        const auto mid=(foot(a,nodes[a].height)+foot(b,nodes[b].height))*.5;
        const auto sampled=height(mid.x,mid.z);
        const Vec p{mid.x,sampled,mid.z};
        return std::isfinite(sampled)&&sampled>=MinGround&&
            std::abs(sampled-mid.y)<=.34&&clear(p);
    };
    const auto heuristic=[&](int id){return std::hypot(id%w-goal%w,id/w-goal/w);};
    struct Entry{double rank,cost;int id;};
    const auto worse=[](Entry a,Entry b){return a.rank!=b.rank?a.rank>b.rank:a.id>b.id;};
    std::priority_queue<Entry,std::vector<Entry>,decltype(worse)> queue(worse);
    nodes[initial].cost=0;
    queue.push({heuristic(initial),0,initial});
    while(!queue.empty()){
        const auto item=queue.top();queue.pop();
        const int id=item.id;
        if(item.cost!=nodes[id].cost)continue;
        if(id==goal)break;
        for(auto [dx,dz]:offsets){
            const int x=id%w+dx,z=id/w+dz;
            if(x<0||x>=w||z<0||z>=h)continue;
            const int next=z*w+x;
            if(!edge(id,next))continue;
            // Don't cut through the corner of a trunk, drop or water.
            if(dx&&dz && (!edge(id,id+dx)||!edge(id,id+dz*w)||
                !edge(id+dx,next)||!edge(id+dz*w,next)))continue;
            const double cost=item.cost+(dx&&dz?1.4142135623730951:1.)+
                1.7*std::abs(nodes[next].height-nodes[id].height);
            if(cost>=nodes[next].cost)continue;
            nodes[next].cost=cost;nodes[next].parent=id;
            queue.push({cost+heuristic(next),cost,next});
        }
    }
    if(nodes[goal].parent<0)return {};
    std::vector<int> path;
    for(int id=goal;id>=0;id=nodes[id].parent)path.push_back(id);
    std::reverse(path.begin(),path.end());
    Layout posts;
    std::size_t last=0;
    for(std::size_t i=2;i+2<path.size();++i){
        const auto here=foot(path[i],nodes[path[i]].height);
        const auto step=foot(path[i+1],0)-foot(path[i],0);
        const auto previous=foot(path[i],0)-foot(path[i-1],0);
        // Keep at least two metres between posts; mark bends as well as
        // straights, but don't crowd either existing monument.
        if(i!=2&&(i-last<2||(i-last<5&&step==previous)))continue;
        const auto direction=unit(step);
        const Vec side{-direction.z,0,direction.x};
        // Offset to the shoulder instead of placing a stake down the centre.
        for(double offset:{.72,-.72}){
            auto p=here+side*offset;
            p.y=height(p.x,p.z);
            if(!std::isfinite(p.y)||p.y<MinGround||std::abs(p.y-here.y)>.38||!clear(p))continue;
            posts.push_back({p,direction});
            last=i;
            break;
        }
    }
    return posts;
}
} // namespace detail

inline Layout layout(const threads::Sites& sites,std::uint64_t seed) {
    if(!sites.refuge)return {};
    threads::detail::TimberAt timber(seed);
    const auto height=[&](double x,double z){return natural::surfaceHeight(x,z,seed);};
    const auto clear=[&](Vec at){
        return !timber.blocks(at+Vec{0,.62,0})&&!timber.blocks(at+Vec{0,1.5,0});
    };
    return detail::route(sites.at(threads::Place::Refuge),sites.at(threads::Place::Crown),height,clear);
}
} // namespace keeper_trail

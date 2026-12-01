#pragma once
#include "natural-world.hpp"
#include "world.hpp"

namespace natural {
// Support a lantern from the first continuous ground below an excavation.
// This bounded 64-cell vertical scan is only performed when a terrain chunk
// mesh rebuilds, never on every rendered frame. The light and bracket do not
// change positions when players dig beneath the post.
inline double trailFoundationBottom(const World& world,Vec foot){
    const int x=int(std::floor(foot.x)),z=int(std::floor(foot.z));
    const int top=std::clamp(int(std::ceil(foot.y))-1,1,world.heightLimit()-2);
    int missing=-1;
    for(int y=top;y>=1;--y){
        if(!world.sample(0,{x,y,z}).solid()){missing=y;break;}
    }
    if(missing<0)return foot.y;
    for(int y=missing-1;y>=0;--y){
        if(world.sample(0,{x,y,z}).solid())
            return std::min(foot.y,double(y+1));
    }
    return 1.; // defensive fallback; ordinary terrain has solid bedrock
}
// Both the post mesh and its light use the same actual terrain sample.
inline std::vector<Vec> groundedTrail(const World& world,int tx,int tz){
    std::vector<Vec> result;
    if(!world.seed || !world.sculptedTerrain)return result;
    for(Vec p:trailLanterns(tx,tz,*world.seed)){
        const Cell column{int(std::floor(p.x)),0,int(std::floor(p.z))};
        const auto* roof=world.roof(column);
        if(!roof)continue;
        p.y=roof->height(p.x-column.x,p.z-column.z);
        const Cell base=column+Cell{0,int(std::ceil(p.y))-1,0};
        // The original authored site stays anchored after an edit. The
        // previous world.altered(base) test made lamps vanish even when the
        // player merely replaced their ground. Only untouched naturally
        // unsupported locations are excluded at initial generation.
        if(!world.altered(base) && !world.sample(0,base).solid())continue;
        // Use the real sloped roof, not the enclosing unit cube. A slight
        // allowance at the foot lets the pole embed into the terrain.
        if(!world.overlaps(p+Vec{0,.18,0},.90,2.24/.90))result.push_back(p);
    }
    return result;
}
}

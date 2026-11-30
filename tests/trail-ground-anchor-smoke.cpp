// Standalone mining regression for procedural trail lantern anchors.
// c++ -std=c++20 -O1 -pthread -Wall -Wextra -Werror -Isrc
//     tests/trail-ground-anchor-smoke.cpp src/world.cpp src/shovel.cpp
//     src/settlement.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0
//     -o /tmp/scale-trail-ground-smoke && /tmp/scale-trail-ground-smoke
#include "trail-world.hpp"
#include "lantern-art.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <stdexcept>

int main(){
    constexpr std::uint64_t seed=62108432;
    int tx=0,tz=0;
    Vec seedPost{};
    bool found=false;
    for(int z=-5;z<=5 && !found;++z)
        for(int x=-5;x<=5 && !found;++x){
            const auto sites=natural::trailLanterns(x,z,seed);
            if(sites.empty())continue;
            seedPost=sites.front();tx=x;tz=z;found=true;
        }
    assert(found);
    const int top=int(std::ceil(seedPost.y))-1;
    World world([top](Cell c){return c.y>=1&&c.y<=top?Stone:Air;});
    world.setSeed(seed);
    TerrainRoof roof{};
    roof.elevation={{float(seedPost.y),float(seedPost.y),float(seedPost.y),float(seedPost.y)}};
    const Cell col{int(std::floor(seedPost.x)),0,int(std::floor(seedPost.z))};
    // The collision probe spans neighboring columns; mirror the identical
    // sloped-ground roof in each one to model a coherent natural path.
    for(int dx=-1;dx<=1;++dx)for(int dz=-1;dz<=1;++dz)
        world.defineRoof(col+Cell{dx,0,dz},roof);
    const auto locate=[&](){
        for(Vec p:natural::groundedTrail(world,tx,tz))
            if(std::abs(p.x-seedPost.x)<.0001&&std::abs(p.z-seedPost.z)<.0001)return p;
        throw std::runtime_error("Lantern disappeared after mining its ground");
    };
    const Vec initially=locate();
    assert(std::abs(initially.y-seedPost.y)<1e-4);
    const Vec light=lanternart::hangingCenter(initially,2.20,1);
    const double untouched=natural::trailFoundationBottom(world,initially);
    assert(std::abs(untouched-initially.y)<1e-6);
    Geometry frame,glow;
    lanternart::groundedFooting(frame,initially,untouched);
    assert(frame.points.empty());
    const Cell base{col.x,top,col.z};
    const Cell tile=parent(base,32);
    const auto oldMeshVersion=world.meshVersion(tile);
    assert(world.apply({0,base,Air})<0);
    assert(world.meshVersion(tile)>oldMeshVersion);
    assert(world.altered(base));
    const Vec afterMine=locate();
    assert(std::abs(afterMine.y-initially.y)<1e-6);
    assert(length(lanternart::hangingCenter(afterMine,2.20,1)-light)<1e-8);
    const double footing=natural::trailFoundationBottom(world,afterMine);
    assert(footing<afterMine.y-.10);
    lanternart::groundedFooting(frame,afterMine,footing);
    assert(!frame.points.empty());
    // Digging deeper below the post must extend its support, not erase it.
    assert(world.apply({0,base-Cell{0,1,0},Air})<0);
    const Vec tunneled=locate();
    assert(length(tunneled-initially)<1e-8);
    const double deeper=natural::trailFoundationBottom(world,tunneled);
    assert(deeper<footing);
    // Restored ground is still an edited root. The authored lantern persists.
    assert(world.apply({0,base,Stone})>0);
    assert(world.apply({0,base-Cell{0,1,0},Stone})>0);
    const Vec restored=locate();
    assert(length(restored-initially)<1e-8);
    assert(std::abs(natural::trailFoundationBottom(world,restored)-restored.y)<1e-6);
    std::cout<<"PASS path lantern survives mined base, deep undermining and ground restoration\n";
}

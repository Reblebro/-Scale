#include "../src/world.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>
static int original(const World& w,Cell c){
    for(int y=w.heightLimit()-1;y>0;--y)
        if(w.sample(0,{c.x,y,c.z}).amount)return y;
    return 0;
}
static void check(bool b){if(!b)throw std::runtime_error("root column changed");}
int main(){
    World world(std::filesystem::path{});
    world.setSeed(62108432);world.sculptedTerrain=true;
    for(int z=-1;z<=0;++z)for(int x=-1;x<=0;++x)world.require(x,z);
    std::vector<Cell> columns;
    for(int z=-32;z<32;++z)for(int x=-32;x<32;++x)columns.push_back({x,0,z});
    const auto verify=[&](const World& w){
        for(Cell c:columns)check(w.rootColumnTop(c)==original(w,c));
        check(w.rootColumnTop({-2049,0,0})==original(w,{-2049,0,0}));
    };
    verify(world);
    // High isolated fine placement, same-column removal, explicit empty
    // restoration and a procedural edit exercise both invalidation tiers.
    const int high=world.heightLimit()-1;
    const Cell a{-1,high,-1},b{0,high,0},c{-32,high,31};
    world.apply({FineDepth,a*subdivisions(FineDepth)+Cell{3,4,5},Timber,{},true});
    world.apply({0,b,Stone});
    world.apply({0,c,Clay},false);
    verify(world);
    world.apply({0,a,Air});world.apply({0,b,Air});world.restoreEdit({0,c,Air});
    const auto top=original(world,{-3,0,-3});
    world.apply({1,Cell{-3,top,-3}*4,Air});
    verify(world);
    world.clearEdits();verify(world);
    World fixture([](Cell p){return p.y<=24?Stone:Air;});
    fixture.apply({0,{-1,47,-1},Timber});
    verify(fixture);
    // Compare identical actual seeded terrain, including a mixed-tier edit.
    world.apply({FineDepth,a*subdivisions(FineDepth)+Cell{3,4,5},Timber,{},true});
    using Clock=std::chrono::steady_clock;
    const auto measure=[&](bool optimized){
        std::uint64_t checksum=0;
        const auto start=Clock::now();
        for(int i=0;i<24;++i)for(Cell col:columns){
            const int y=optimized?world.rootColumnTop(col):original(world,col);
            checksum=checksum*1099511628211ULL+std::uint64_t(y);
        }
        return std::pair{checksum,std::chrono::duration<double,std::milli>(Clock::now()-start).count()};
    };
    const auto old=measure(false),fast=measure(true);
    check(old.first==fast.first);
    std::cout<<"PASS exact column heights across real seeded tiles, edits, reset and generated fixtures; checksum="<<old.first
             <<" reference_ms="<<old.second<<" optimized_ms="<<fast.second<<"\n";
}

#include "../src/goblin-rig.hpp"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <new>
namespace {
std::size_t allocations{};
bool measuring{};
}
// The runtime reuses the same output geometry buffer. Catch hidden heap
// allocation after that buffer is warm, rather than timing a noisy GPU test.
[[gnu::noinline]] void* operator new(std::size_t size){
    if(measuring)++allocations;
    if(auto* memory=std::malloc(size?size:1))return memory;
    throw std::bad_alloc();
}
[[gnu::noinline]] void operator delete(void* p) noexcept{std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept{std::free(p);}

int main(){
    const std::array<Vec,2> planted{{Vec{-.098,.095,.02},Vec{.098,.19,-.04}}};
    for(int role=0;role<3;++role)for(bool distant:{false,true}){
        settlement::GoblinRig rig;
        rig.build(distant,role);
        Geometry pose;
        rig.poseIndexed(pose,0.,.2,1.,0.,-1.,0.,0.,&planted);
        assert(pose.points.size()==rig.compactVertexCount());
        measuring=true;
        for(int frame=1;frame<=20;++frame){
            const auto phase=double(frame)*.2;
            rig.poseIndexed(pose,phase,.70,phase,0.,-1.,.1,1.,&planted,{},.35);
        }
        measuring=false;
        assert(allocations==0);
    }
    std::cout<<"PASS no heap allocations in 120 warmed-up live poses across all roles and detail levels\n";
    settlement::goblinAnimationTests();
}

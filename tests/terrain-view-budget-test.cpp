#include "../src/terrain-view-budget.hpp"
#include <cassert>
#include <iostream>
int main(){
    using terrain_view_budget::proxyBuild;
    assert(proxyBuild(true,0,1,true,true,false));
    assert(!proxyBuild(false,0,10000,false,false,false));
    assert(!proxyBuild(false,6,18*18,false,false,false));
    assert(proxyBuild(false,6,19*19,false,false,false));
    assert(proxyBuild(false,8,19*19,false,true,true));
    assert(!proxyBuild(false,8,17*17,false,true,true));
    assert(!proxyBuild(false,8,30*30,true,true,true));
    assert(!proxyBuild(false,8,30*30,false,true,false));
    std::cout<<"PASS exact nearby and edited terrain with bounded far proxy reuse\n";
}

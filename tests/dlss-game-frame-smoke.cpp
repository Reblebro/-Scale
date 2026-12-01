#include "../src/dlss-game-bridge.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace dlssgame;
    std::vector<int> v{1,2,3,4,5,6,7,8,9,10,11,12};
    auto original=v;
    flipRows(v,{2,3},2);
    assert((v==std::vector<int>{9,10,11,12,5,6,7,8,1,2,3,4}));
    flipRows(v,{2,3},2);assert(v==original);
    assert(normalizedDepth(0,.01,100,true)==0);
    assert(normalizedDepth(1,.01,100,true)>.9999f);
    assert(std::abs(normalizedDepth(.5,.01,100,true)-.990099f)<.0001f);
    assert(normalizedDepth(.3,.01,100,false)==.3f);
    assert(normalizedDepth(NAN,.01,100,true)==1);
    bool rejected=false;try{flipRows(v,{3,3},2);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    std::cout<<"PASS gameplay DLSS frame layout, row conversion and depth normalization\n";
}

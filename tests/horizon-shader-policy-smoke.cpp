#include "../src/render-shader-policy.hpp"
#include <array>
#include <cassert>
#include <iostream>
int main(){
    using namespace horizon;
    for(bool log:{false,true})for(bool cut:{false,true})for(bool canopy:{false,true}){
        const int i=fieldProgramIndex(log,cut,canopy);
        assert(i>=0 && i<fieldProgramCount);
        assert(fieldProgramLogDepth(i)==log);
        assert(fieldProgramClipped(i)==cut);
        assert(fieldProgramWithoutCanopy(i)==(log && !canopy));
        assert((i>=initialFieldPrograms)==(log && canopy));
    }
    std::cout<<"PASS all eight depth/clip/canopy combinations preserve active shadow fallback\n";
}

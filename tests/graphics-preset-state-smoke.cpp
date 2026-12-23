#include "render.hpp"
#include <cassert>
#include <iostream>
int main(){
    GraphicsOptions g;
    assert(g.matchingPreset()==1);
    for(int p=0;p<5;++p){
        g.backend=2;g.fovScale=3;g.fps=2;g.vsync=1;g.preset(p);
        assert(g.matchingPreset()==p);
        assert(g.aa==(p==3?3:(p==1||p==2?1:0)));
        assert(g.backend==2&&g.fovScale==3);
        assert((p==4 && g.fps==4 && g.vsync==0) || (p!=4 && g.fps==2 && g.vsync==1));
        for (int field : {0,2,14,24,35}){
            auto custom=g;
            custom.adjust(field,field==0 && p==3?-1:1);
            if(custom==g)custom.adjust(field,-1);
            assert(custom.matchingPreset()==-1);
        }
        g.fps=1;
        assert(g.matchingPreset()==(p==4?-1:p));
        g.preset(p);
        g.vsync=1;
        assert(g.matchingPreset()==(p==4?-1:p));
    }
    g={};g.motionBlur=3;
    assert(g.matchingPreset()==1 && g.motionBlur==3);
    std::cout<<"PASS 5 presets, pacing, preserved view/backend, picture overrides, and legacy disabled blur\n";
}

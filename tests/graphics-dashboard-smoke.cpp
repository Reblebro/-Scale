#include "graphics-dashboard.hpp"
#include <cassert>
#include <array>
#include <iostream>
int main(){
    static_assert(graphicsui::Count==36);
    static_assert(graphicsui::Presets==5);
    static_assert(graphicsbackend::PresetRenderPercents==std::array<int,5>{70,100,100,200,75});
    for(int i=0;i<graphicsui::Presets;++i){
        const auto r=graphicsui::preset(graphicsui::frame(1920,1080),i);
        assert(r.w>0 && r.h>0);
    }
    std::array<int,graphicsui::Count> counts{};
    for(int i=0;i<graphicsui::Count;++i){
        const int option=graphicsui::VisualOrder[i];
        assert(option>=0 && option<graphicsui::Count);
        ++counts[option];
        assert(graphicsui::position(option)==i);
        assert(graphicsui::step(option,0)==option);
        assert(graphicsui::step(option,-100)==graphicsui::VisualOrder[(i/graphicsui::Rows)*graphicsui::Rows]);
        assert(graphicsui::step(option,100)==graphicsui::VisualOrder[(i/graphicsui::Rows+1)*graphicsui::Rows-1]);
        assert(graphicsui::column(graphicsui::column(graphicsui::column(option)))==option);
    }
    for(int n:counts)assert(n==1);
    for(const auto dims: {std::array<float,2>{1280,720},
                          std::array<float,2>{960,540},
                          std::array<float,2>{640,360},
                          std::array<float,2>{256,144},
                          std::array<float,2>{300,130},
                          std::array<float,2>{2560,1440}}){
        const auto l=graphicsui::frame(dims[0],dims[1]);
        assert(l.x>=-1e-4 && l.y>=-1e-4);
        assert(l.x+l.w<=dims[0]+.001 && l.y+l.h<=dims[1]+.001);
        for(int visual=0;visual<graphicsui::Count;++visual){
            const auto r=graphicsui::row(l,visual);
            assert(r.x>=l.x && r.y>=l.y);
            assert(r.x+r.w<=l.x+l.w && r.y+r.h<l.y+l.h);
            assert(graphicsui::hit(l,r.x+r.w*.5f,r.y+r.h*.5f)==
                   graphicsui::VisualOrder[visual]);
            for(int other=0;other<visual;++other){
                const auto a=graphicsui::row(l,other);
                assert(r.x>=a.x+a.w || a.x>=r.x+r.w ||
                       r.y>=a.y+a.h || a.y>=r.y+r.h);
            }
        }
    }
    std::cout<<"PASS: all 36 rows visible at compact and full sizes, unique and clickable, with stable column navigation\n";
}

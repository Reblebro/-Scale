#include "../src/fractal-dimensions.hpp"
#include <cassert>
#include <sstream>
#include <iostream>
int main(){
    using namespace fractal;
    for(auto kind:{Kind::Coast,Kind::Root,Kind::Waystone}){
        Anchor a{kind,{12.125,29.,-9.25},473};
        auto s=layout(a),repeat=layout(a);
        assert(s.count>25&&s.count<=MaxParts);
        for(size_t i=0;i<s.count;i++){
            assert(s.parts[i].box.lo==repeat.parts[i].box.lo);
            assert(s.parts[i].box.hi==repeat.parts[i].box.hi);
        }
        const Vec start=a.base+Vec{0,.004,.13};
        Box hull{start-Vec{.003,0,.003},start+Vec{.003,.023,.003}};
        assert(!overlaps(s,hull,false));
        const auto part=global(s,s.parts[4]);
        auto occupied=occupiedParts(s,part,false);
        assert(occupied.any()&&overlaps(s,part,false)&&!overlaps(s,part,false,&occupied));
        // walk directly into the pedestal: collision stops at its near face
        assert(sweep(s,hull,2,-.4,RevealSize,false)>-.4);
        // clear open right-side route is not blocked by a boundary collider
        auto side=hull;side.lo.z=a.base.z+.001;side.hi.z=a.base.z+.007;
        assert(sweep(s,side,0,.4,RevealSize,false)>.05);
        assert(collisionTier(RevealSize)&&!collisionTier(.0625));
        const Vec relic=s.relic+a.base;
        auto hit=ray(s,relic+Vec{0,0,.047},{0,0,-1},.05,false);
        assert(hit&&hit->second);
        assert(!ray(s,relic+Vec{0,0,.047},{0,0,-1},.05,true));
        auto slope=conform(a,[&](double x,double z){return a.base.y+.34*(x-a.base.x)+.07*(z-a.base.z);});
        assert(slope&&slope->count>108&&slope->count<MaxParts);
        for(std::size_t n=0;n<108;++n)assert(slope->parts[n].box.hi.y>slope->parts[n].box.lo.y);
        assert(slope->parts[1].box.hi.y-slope->parts[0].box.hi.y<.020);
        Journal j;assert(j.discover(a)&&!j.discover(a));std::stringstream data;
        j.write(data);std::string tag;data>>tag;assert(tag=="fractal1");
        Journal again;assert(again.read(data)&&again.contains(a));
        std::stringstream corrupt("2 0 1 2 3 0 1 2 3");assert(!again.read(corrupt)&&again.contains(a));
    }
    std::cout<<"PASS fractal layout determinism, real occupied boxes, exit gaps, scale gate, ray discovery, persistence\n";
}

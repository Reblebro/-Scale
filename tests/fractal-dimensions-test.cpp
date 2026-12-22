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
    const Anchor host{Kind::Coast,{18.,24.3,32.},314};
    HostFade fade;
    fade.advance(host,host.base,0.);
    assert(fade.owner&&fade.coverage()==0.);
    double prior=0.;
    for(int frame=0;frame<14;++frame){
        fade.advance(host,host.base,.017);
        assert(fade.coverage()>=prior);prior=fade.coverage();
    }
    assert(fade.coverage()==1.);
    fade.advance(std::nullopt,host.base,.017);
    assert(fade.coverage()>.90&&fade.coverage()<1.);
    for(int frame=0;frame<14;++frame)fade.advance(std::nullopt,host.base,.017);
    assert(!fade.owner&&fade.coverage()==0.);
    fade.advance(host,host.base,.025);fade.advance(std::nullopt,host.base+Vec{2,0,0},.025);
    assert(!fade.owner);
    fade.advance(Anchor{Kind::Root,host.base,314},host.base,.025);
    assert(!fade.owner);
    const auto flat=conform(host,[&](double,double){return host.base.y;});
    assert(flat);
    std::array<unsigned,6> fine{},masked{};
    const std::size_t center=55;
    terraceFaces(*flat,center,Deferred{},[&](TerraceFace face){++fine[face.side];});
    // All four neighbors are coplanar, so only top and bottom remain.
    assert((fine==std::array<unsigned,6>{0,0,1,1,0,0}));
    Deferred hidden;hidden.set(center+1);
    terraceFaces(*flat,center,hidden,[&](TerraceFace face){++masked[face.side];});
    assert(masked[1]==1); // a deferred neighbor must not conceal the real face
    const auto sloped=conform(host,[&](double x,double){return host.base.y+.44*(x-host.base.x);});
    assert(sloped);
    int foundSide=0;
    terraceFaces(*sloped,center,Deferred{},[&](TerraceFace face){
        if(face.side==0){
            assert(face.box.hi.y>face.box.lo.y);
            assert(face.box.hi.y-face.box.lo.y<.021);
            ++foundSide;
        }
    });
    assert(foundSide==1);
    std::cout<<"PASS exact host grow/reveal curve and hidden coplanar terrace sides; no occupied boxes changed\n";
    std::cout<<"PASS fractal layout determinism, real occupied boxes, exit gaps, scale gate, ray discovery, persistence\n";
}

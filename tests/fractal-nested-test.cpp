#include "../src/fractal-nested.hpp"
#include "../src/movement.hpp"
#include <cassert>
#include <sstream>
#include <iostream>
int main(){
    using namespace fractal;
    for(auto kind:{Kind::Coast,Kind::Root,Kind::Waystone}){
        auto parent=layout({kind,{10,26,-5},1234});
        auto child=nest(parent);assert(child&&child->chamber.count>=25&&child->chamber.count<MaxParts);
        auto repeat=nest(parent);assert(repeat&&repeat->chamber.relic==child->chamber.relic);
        assert(child->chamber.anchor.base==repeat->chamber.anchor.base);
        assert(identity(child->chamber.anchor)!=identity(parent.anchor));
        const auto& c=child->chamber;
        for(std::size_t i=0;i<c.count;++i){
            const auto b=global(c,c.parts[i]);
            for(int a:{0,1,2})assert(b.lo[a]>=child->host.lo[a]-1e-9&&b.hi[a]<=child->host.hi[a]+1e-9);
        }
        Vec p=c.anchor.base+Vec{0,.00086,.012};
        Box body{p-Vec{.00024,0,.00024},p+Vec{.00024,.001465,.00024}};
        assert(!overlaps(c,body,false));
        assert(overlaps(parent,body,false)); // full host at warm tier
        Deferred original;
        auto carved=parentMask(original,child,true,NestedSize);
        assert(carved.test(child->hostPart)&&!overlaps(parent,body,false,&carved));
        auto grow=parentMask(carved,child,true,.00390625);
        assert(!grow.test(child->hostPart)&&overlaps(parent,body,false,&grow));
        assert(sweep(c,body,2,-.03,NestedSize,false)>-.03);
        assert(sweep(c,body,1,-.01,NestedSize,false)>-.001);
        const Vec gem=c.anchor.base+c.relic;
        auto hit=ray(c,gem+Vec{0,0,.003},{0,0,-1},.004,false);
        assert(hit&&hit->second);
        auto held=occupiedParts(c,global(c,c.parts[c.count-1]),false);
        assert(held.test(c.count-1));
        assert(!ray(c,gem+Vec{0,0,.003},{0,0,-1},.004,false,&held));
        // Real sloped terraces must never protrude through the child host.
        auto slope=conform(parent.anchor,[&](double x,double z){
            return parent.anchor.base.y+.37*(x-parent.anchor.base.x)+.12*(z-parent.anchor.base.z);
        });assert(slope);
        auto raised=nest(*slope);assert(raised);
        for(std::size_t j=0;j<TerraceCount;++j)
            assert(!raised->host.intersects(global(*slope,slope->parts[j])));
        for(std::size_t j=0;j<raised->chamber.count;++j){
            const auto b=global(raised->chamber,raised->chamber.parts[j]);
            for(std::size_t k=0;k<TerraceCount;++k)
                assert(!b.intersects(global(*slope,slope->parts[k])));
        }
        Journal journal;assert(journal.discover(c.anchor));std::stringstream stream;
        journal.write(stream,"fractal2");std::string tag;stream>>tag;assert(tag=="fractal2");
        Journal loaded;assert(loaded.read(stream)&&loaded.contains(c.anchor)&&!loaded.contains(parent.anchor));
    }
    // Regress the observed steep coastal court: the old four stair treads
    // left a 47mm riser and the old path exceeded the 15.6mm step budget.
    const Anchor a{Kind::Coast,{0,25,0},62108432u};
    auto slope=conform(a,[](double x,double z){return 25.+.073*x-.348*z;});
    assert(slope);auto chamber=nest(*slope);assert(chamber);
    const double scale=RevealSize;
    const auto sweepParent=[&](Vec p,double size,int axis,double dist){
        const double r=size*.24;
        const Box hull{p-Vec{r,0,r},p+Vec{r,size*1.5,r}};
        return sweep(*slope,hull,axis,dist,size,true);
    };
    Vec feet=slope->anchor.base+Vec{0,.30,.13};
    feet.y+=sweepParent(feet,scale,1,-.48);feet.y+=.0002;
    bool grounded=true,prev=false;mobility::Vertical vertical;
    for(int n=0;n<1000&&feet.z>chamber->center.z+.009;++n)
        mobility::advance(feet,scale,{0,0,-mobility::scaledSpeed(scale,false,false,false,false)/60.},
            1./60.,scale*1.35,scale,false,false,prev,grounded,vertical,sweepParent);
    assert(feet.z<=chamber->center.z+.010&&std::abs(feet.y-chamber->host.hi.y)<.002);
    std::cout<<"PASS nested identity, exact host volume, real collision, safe grow, deferred ray, sloped stair traversal, separate journal\n";
}

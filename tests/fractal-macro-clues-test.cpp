#include "../src/fractal-macro-clues.hpp"
#include <cassert>
#include <iostream>

int main(){
    constexpr std::uint64_t seed=62108432;
    World world("unused-clue-fixture-archive");world.setSeed(seed);world.sculptedTerrain=true;
    const auto loadNeighbors=[&](Cell tile){
        for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x)world.require(tile.x+x,tile.z+z);
    };
    std::array<fractal::Anchor,3> anchors{};
    for(std::size_t i:{0u,2u}){
        const auto tile=i==0?Cell{-1,0,2}:Cell{0,0,0};
        const auto kind=i==0?shorestory::Kind::Boulder:shorestory::Kind::Waystone;
        const Vec point=i==0?Vec{-12.9832,24.8707,69.1599}:Vec{21.2604,29.3563,9.66679};
        loadNeighbors(tile);
        for(const auto& p:shorestory::places(world,tile.x,tile.z,seed)){
            if(p.kind==kind&&length(p.base-point)<.01)
                anchors[i]={i==0?fractal::Kind::Coast:fractal::Kind::Waystone,p.base,p.key};
        }
        assert(length(anchors[i].base-point)<.01);
    }
    {
        const Cell column{43,0,-26};
        loadNeighbors(parent(column,32));
        const auto* roof=world.roof(column);assert(roof);
        const int y=int(roof->height(.5,.5));
        for(int dy=0;dy<=2;++dy){
            const Cell stem{column.x,y+dy,column.z};
            if(world.uneditedTreeMaterial(stem)!=Timber)continue;
            const auto key=fractal::rootKey(stem,unsigned(seed)^unsigned(seed>>32));
            const auto turn=int(key&3);
            Vec anchor=Vec{column.x+.5,double(y),column.z+.5}+shorestory::polar(turn*Pi*.5)*.87;
            anchor.y=shorestory::roofAt(world,anchor);
            anchors[1]={fractal::Kind::Root,anchor,mix(key^unsigned(turn))};
            break;
        }
        assert(length(anchors[1].base-Vec{42.63,29.415,-25.5})<.01);
    }
    for(const auto& anchor:anchors){
        const Vec origin=floorCell(anchor.base).v();
        const auto fit=[&](const auto& a){
            return fractal::conform(a,[&](double x,double z){return shorestory::roofAt(world,{x,0,z});});
        };
        const auto unchanged=world.revision();
        Geometry clue,repeat,blocked;
        const auto one=std::array{anchor};
        const auto n=fractal::clues::build(clue,one,fit,world,origin,anchor.base);
        assert(n>0&&n<=fractal::clues::Dashes && clue.points.size()==n*6);
        assert(fractal::clues::build(repeat,one,fit,world,origin,anchor.base)==n);
        for(std::size_t k=0;k<clue.points.size();++k){
            const auto& a=clue.points[k];const auto& b=repeat.points[k];
            assert(a.x==b.x&&a.y==b.y&&a.z==b.z&&a.id==b.id&&a.ny>.75f);
            const double y=fractal::clues::environmentalSurface(world,a.x+origin.x,a.z+origin.z);
            assert(std::abs(a.y+origin.y-y-fractal::clues::SurfaceLift)<.0001);
        }
        const auto veto=[](const auto&)->std::optional<fractal::Site>{return {};};
        assert(fractal::clues::build(blocked,one,veto,world,origin,anchor.base)==0&&blocked.points.empty());
        assert(fractal::clues::build(blocked,one,fit,world,origin,anchor.base+Vec{4,0,0})==0&&blocked.points.empty());
        assert(world.revision()==unchanged);
        std::cout<<"PASS "<<fractal::name(anchor.kind)<<": "<<n<<" deterministic terrain-following dashes, no rejected/off-range cue\n";
    }
}

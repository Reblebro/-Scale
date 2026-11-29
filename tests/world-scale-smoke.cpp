#include "../src/ground-detail.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

int main(){
    using namespace grounddetail;
    // Projection is no longer an extreme wide-angle lens at normal size.
    const double vertical=2.*std::atan(1./SurfaceProjection)*180./Pi;
    const double horizontal=2.*std::atan((16./9.)/SurfaceProjection)*180./Pi;
    assert(vertical>65. && vertical<72.);
    assert(horizontal>96. && horizontal<105.);
    assert(FernHeightMin<FernHeightMax && FernHeightMax<PlayerHeight);
    assert(ShrubHeightMin<ShrubHeightMax && ShrubHeightMax<PlayerHeight);
    World world([](Cell p){return p.y<29 ? int(Grass):int(Air);});
    // Synthetic flat, already-streamed roof: test geometry without 1GB data.
    const int tx=2,tz=1;
    for(int z=tz*32;z<(tz+1)*32;++z)for(int x=tx*32;x<(tx+1)*32;++x){
        TerrainRoof roof;roof.elevation={29,29,29,29};
        world.defineRoof({x,0,z},roof);
    }
    Geometry a,b;
    constexpr std::uint64_t seed=1204286;
    const int first=emit(a,world,tx,tz,seed);
    const int second=emit(b,world,tx,tz,seed);
    assert(first>2 && first<=Grid*Grid && second==first);
    assert(!a.points.empty() && a.points.size()==b.points.size());
    for(std::size_t i=0;i<a.points.size();++i){
        assert(a.points[i].x==b.points[i].x);
        assert(a.points[i].y==b.points[i].y);
        assert(a.points[i].z==b.points[i].z);
        assert(a.points[i].y>28.99f && a.points[i].y<31.5f);
    }
    std::cout<<"Human-scale groundcover: "<<first<<" rooted plants, deterministic positions, "
             <<vertical<<" degree vertical projection passed\n";
}

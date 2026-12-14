#include "../src/vr-world.hpp"
#include "../src/vr-rig.hpp"
#include <cassert>
#include <iostream>
#include <random>
int main(){
    using namespace scalevr;
    LabWorld w;Vec head{0,0,0};
    assert(w.valid()&&w.resources==0&&w.terrain.size()==64u*64u*6u);
    assert(!w.edit({0,0,0},-1,head));
    assert(!w.edit({5,0,5},1,head));
    for(int i=0;i<4;i++)assert(w.edit({5,0,5},-1,head));
    assert(w.resources==4&&w.valid()&&w.dirtyCells.size()==16);
    int cell=(32+8)*64+32+8;
    assert(w.build(cell,1,head)&&w.resources==0&&w.valid());
    w.rebuildStructures();assert(w.structures.size()==36);
    auto box=w.blockBox(cell%64,cell/64);
    auto hit=w.hitBlock({8.5,box.hi.y+1,8.5},{0,-1,0},3);
    assert(hit&&hit->first==cell&&std::abs(hit->second-1)<1e-9);
    assert(!w.landing({8.5,0,8.5}));assert(!w.edit({8,0,8},-1,head));
    assert(!w.teleportTarget({8.5,box.hi.y+1,8.5},{0,-1,0},5));
    assert(w.teleportTarget({0,0,0},{0,-1,0},4));
    assert(!w.teleportTarget({0,0,0},{0,-1,0},1));
    assert(!w.teleportTarget({40,0,40},{0,-1,0},4));
    std::mt19937 rng(515);
    std::uniform_real_distribution<double> pos(-37,37),dir(-1,1),reach(.25,15.);
    for(int i=0;i<500;++i){
        const Vec from{pos(rng),dir(rng)*3,pos(rng)};
        const Vec ray{dir(rng),dir(rng),dir(rng)};
        const double dist=reach(rng);
        const auto whole=selectTerrain(w.terrain,from,ray,dist),bounded=w.terrainRay(from,ray,dist);
        assert(bool(whole)==bool(bounded));
        if(whole){
            assert(whole->triangle==bounded->triangle);
            assert(std::abs(whole->distance-bounded->distance)<1e-9);
        }
    }
    for(int x=-32;x<=32;++x)for(int z=-32;z<=32;++z){
        if(x%4!=0&&z%4!=0)continue;
        const auto whole=selectTerrain(w.terrain,{double(x),4,double(z)},{0,-1,0},12);
        const auto bounded=w.terrainRay({double(x),4,double(z)},{0,-1,0},12);
        assert(bool(whole)==bool(bounded));
        if(whole)assert(whole->triangle==bounded->triangle);
    }
    auto encoded=w.encode();LabWorld restored;
    assert(restored.decode(encoded)&&restored.valid()&&restored.blocks==w.blocks&&restored.edits==w.edits);
    assert(!restored.decode(encoded+"junk")&&restored.blocks==w.blocks);
    assert(restored.build(cell,-1,head)&&restored.resources==4);
    for(int i=0;i<4;i++)assert(restored.edit({5,0,5},1,head));
    assert(restored.resources==0&&restored.valid());
    auto path=std::filesystem::temp_directory_path()/("scale-vr-world-"+std::to_string(getpid()));
    assert(w.save(path));LabWorld disk;assert(disk.load(path)&&disk.encode()==encoded);std::filesystem::remove(path);
    TrackingRig rig;Pose left{{-.032,0,0},{}},right{{.032,0,0},{}};
    assert(rig.rescale(.25,{0,0,0},-1.65));
    assert(std::abs(length(rig.toWorld(right).position-rig.toWorld(left).position)-.016)<1e-9);
    assert(std::abs(rig.toWorld({{0,0,0},{}}).position.y-(-1.65+1.65*.25))<1e-9);
    assert(rig.teleport({3,-1.65,4},{0,0,0},-1.65));
    auto p=rig.toWorld({{0,0,0},{}}).position;
    assert(std::abs(p.x-3)<1e-9&&std::abs(p.z-4)<1e-9);
    std::cout<<"PASS conserved terrain edits, construction, exact hit, landing, save round-trip, scaled IPD and teleport\n";
}

#include "../src/terra-root-patch.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
using Clock=std::chrono::steady_clock;
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static Geometry whole(const World& world,const std::vector<Cell>& roots,Vec origin){
    Geometry out;
    for(Cell root:roots){
        Geometry local;terrain::editedRoot(local,world,root,root.v(),{1,1,1},!world.sculptedTerrain);
        const Vec offset=root.v()-origin;
        for(auto v:local.points){v.x+=float(offset.x);v.y+=float(offset.y);v.z+=float(offset.z);out.points.push_back(v);}
    }
    return out;
}
static void same(const Geometry& a,const Geometry& b){
    require(a.points.size()==b.points.size(),"patch triangle count");
    for(std::size_t i=0;i<a.points.size();++i)
        require(std::memcmp(&a.points[i],&b.points[i],sizeof(Vertex))==0,"stale or different patch vertex");
}
static double p95(std::vector<double> x){std::sort(x.begin(),x.end());return x[(x.size()*95+99)/100-1];}
int main(){
    const int n=subdivisions(FineDepth);
    World w([](Cell){return int(Air);});w.sculptedTerrain=true;
    std::vector<Cell> roots;const Vec origin{-36,10,28};
    // Cross both negative and positive 32-cell tile seams. A 64-root
    // mesh is deliberately small enough to run repeated exact comparisons.
    for(int z=28;z<36;z++)for(int x=-36;x<-28;x++){
        roots.push_back({x,10,z});w.apply({0,{x,10,z},Stone,{},true});
    }
    terrain::RootPatchCache cache;
    auto initial=cache.prepare(w,roots,origin,{1,1,1});same(initial.geometry,whole(w,roots,origin));
    std::vector<double> oldTime,newTime;std::size_t rebuilt=0,reused=0;
    for(int i=0;i<52;i++){
        const auto root=roots[std::size_t((i/2)*17)%roots.size()];
        const Cell chip=root*n+Cell{(i/2)%2==0?0:n/2,n-1,(i/2)%3==0?n-1:n/2};
        const auto delta=w.apply({FineDepth,chip,i%2==0?Air:Stone,{},true});
        require(i%2==0?delta<0:delta>0,"each paired edit/revert changes matter");
        require(!cache.current(w,initial),"old queued revision may not publish");
        Geometry old;terrain::RootPatchCache::Batch next;
        auto a=[&]{auto start=Clock::now();old=whole(w,roots,origin);return std::chrono::duration<double,std::micro>(Clock::now()-start).count();};
        auto b=[&]{auto start=Clock::now();next=cache.prepare(w,roots,origin,{1,1,1});return std::chrono::duration<double,std::micro>(Clock::now()-start).count();};
        double x,y;
        if(i%2==0){x=a();y=b();}else{y=b();x=a();}
        require(cache.current(w,next),"current batch revision");
        same(old,next.geometry);
        require(cache.rebuilt<roots.size(),"local edit rebuilt all roots");
        require(cache.cachedRoots()<=128 && cache.cachedVertices()<=1000000,"cache bound");
        if(i>=4){oldTime.push_back(x);newTime.push_back(y);rebuilt+=cache.rebuilt;reused+=cache.reused;}
        initial=std::move(next);
    }
    w.clearEdits();
    require(!cache.current(w,initial),"clear invalidates queued batch");
    auto cleared=cache.prepare(w,roots,origin,{1,1,1});
    same(cleared.geometry,whole(w,roots,origin));
    cache.reset();
    auto fresh=cache.prepare(w,roots,origin,{1,1,1});
    require(!cache.current(w,cleared) && cache.current(w,fresh),"reset epoch rejects earlier queued mesh at identical world revision");
    std::cout<<"PASS: 52 edit/revert batches, exact vertex equality, seam halo, stale publish rejection and clear/rebuild\n"
             <<"PATCH samples="<<oldTime.size()<<" roots=64 baseline_p95_us="<<p95(oldTime)
             <<" cache_p95_us="<<p95(newTime)<<" rebuilt="<<rebuilt<<" reused="<<reused
             <<" retained_vertices="<<cache.cachedVertices()<<"\n";
}

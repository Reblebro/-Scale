#include "../src/world.hpp"
#include "../src/settlement.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <iomanip>
static void check(bool value){if(!value)throw std::runtime_error("dense branch invariant");}
int main(){
    Node dense(Air,volume(0));
    for(int i=63;i>=0;--i)dense.addBranch(i,std::make_unique<Node>(i%2?Stone:Timber,volume(1)));
    for(int i=0;i<64;++i)check(dense.branch(i)->fill==(i%2?Stone:Timber));
    for(int i=0;i<64;i+=2)dense.eraseBranch(i);
    for(int i=0;i<64;++i)check(bool(dense.branch(i))==bool(i%2));
    for(int i=1;i<57;i+=2)dense.eraseBranch(i);
    check(dense.branches.size()==4);
    dense.clearBranches();check(!dense.branch(63));
    World world([](Cell root){return root.y<=27?Stone:Air;});
    using T=settlement::Territories;
    const std::uint64_t seed=62108432;
    const Vec focus{.5,0,-.75};
    const auto start=std::chrono::steady_clock::now();
    T::installVillage(world,seed,1,focus);
    const auto built=std::chrono::steady_clock::now();
    const auto origin=floorCell(T::origin(1,seed,focus)*subdivisions(FineDepth));
    std::uint64_t hash=1469598103934665603ULL;
    std::size_t faces=0;
    for(int round=0;round<12;++round)
      for(int z=0;z<T::outpostDepth;++z)for(int x=0;x<T::outpostWidth;++x)
       for(int y=-4;y<T::outpostHeight;++y){
        const auto p=origin+Cell{x,y,z};const auto sample=world.sample(FineDepth,p);
        hash^=std::uint64_t(sample.id*2+world.architectural({p,FineDepth,sample.id}));hash*=1099511628211ULL;
        if(sample.solid())for(int side=0;side<6;++side)
            world.visitFaceNeighbors({p,FineDepth,sample.id},side,[&](Leaf,Leaf other){faces+=other.material==Air;});
       }
    const auto end=std::chrono::steady_clock::now();
    const auto ms=[](auto d){return std::chrono::duration<double,std::milli>(d).count();};
    std::cout<<std::setprecision(12)<<"checksum="<<hash<<" faces="<<faces
      <<" build_ms="<<ms(built-start)<<" query_ms="<<ms(end-built)<<"\n";
}

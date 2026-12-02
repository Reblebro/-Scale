#include "../src/arboreal-mesh.hpp"
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
static void check(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
static bool identical(const Geometry& a,const Geometry& b){
    return a.points.size()==b.points.size() &&
        (a.points.empty() || std::memcmp(a.points.data(),b.points.data(),a.points.size()*sizeof(Vertex))==0);
}
int main(){
    World world(std::filesystem::path{});
    world.setSeed(62108432);world.sculptedTerrain=true;
    for(int z=-2;z<=1;++z)for(int x=-2;x<=1;++x)world.require(x,z);
    using Clock=std::chrono::steady_clock;
    const auto ms=[](auto dt){return std::chrono::duration<double,std::milli>(dt).count();};
    double oldTime=0,newTime=0,stencilTime=0;
    std::size_t vertices=0,trees=0;
    const auto sample=[&](Cell p){return world.uneditedTreeMaterial(p);};
    const auto compare=[&](Bounds b,bool detail){
        Geometry a,as,c,cs;
        const auto start=Clock::now();
        arbor::mesh(a,as,b,sample,detail);
        const auto old=Clock::now();
        std::vector<unsigned char> stencil;
        const Bounds expanded{b.lo-Cell{1,1,1},b.hi+Cell{1,1,1}};
        world.uneditedTreeStencil(expanded,stencil);
        const auto ready=Clock::now();
        arbor::mesh(c,cs,b,sample,detail,&stencil);
        const auto done=Clock::now();
        oldTime+=ms(old-start);newTime+=ms(done-old);stencilTime+=ms(ready-old);
        check(identical(a,c) && identical(as,cs),"tree geometry changed");
        vertices+=a.points.size()+as.points.size();
        std::size_t i=0;
        for(int z=expanded.lo.z;z<expanded.hi.z;++z)
            for(int y=expanded.lo.y;y<expanded.hi.y;++y)
                for(int x=expanded.lo.x;x<expanded.hi.x;++x){
                    const auto id=sample({x,y,z});
                    check(stencil.at(i++)==id,"tree stencil differs");
                    trees+=id!=Air;
                }
        check(i==stencil.size(),"tree stencil size");
    };
    for(int z=-1;z<=0;++z)for(int x=-1;x<=0;++x){
        const Cell p{x*32,0,z*32};
        compare({p,p+Cell{32,world.heightLimit(),32}},true);
    }
    // Actual natural tree roots become authoritative edited matter.
    int edited=0;
    for(int z=-32;z<32 && edited<8;++z)for(int x=-32;x<32 && edited<8;++x)
        for(int y=1;y<world.heightLimit() && edited<8;++y)if(sample({x,y,z})!=Air){
            const Cell p{x,y,z};world.apply({FineDepth,p*subdivisions(FineDepth),Air});++edited;
        }
    check(edited==8,"fixture lacks trees");
    for(int z=-1;z<=0;++z)for(int x=-1;x<=0;++x){
        const Cell p{x*32,0,z*32};
        compare({p,p+Cell{32,world.heightLimit(),32}},false);
    }
    compare({{-2049,-2,-2049},{-2045,3,-2045}},true);
    check(vertices>0 && trees>0,"empty tree witness");
    std::cout<<"PASS identical tree stencil and geometry vertices="<<vertices<<" tree_samples="<<trees
        <<" reference_ms="<<oldTime<<" optimized_ms="<<newTime<<" bulk_stencil_ms="<<stencilTime<<"\n";
}

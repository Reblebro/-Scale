// Actual World::ray workload with identical fixtures and compiler.
#include "../src/world.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>
static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static void checkContact(World& world,Vec origin,Vec direction,double reach,bool strict,int& mismatches,int& samples){
    const auto root=world.ray(origin,direction,0,reach);
    for(int tier=0;tier<=FineDepth;++tier){
        const auto fine=world.ray(origin,direction,tier,reach);
        const bool equal=bool(root)==bool(fine) && (!root ||
            (root->id==fine->id && std::abs(root->distance-fine->distance)<=2e-9));
        ++samples;
        if(!equal){++mismatches;if(strict)throw std::runtime_error("cross-tier contact mismatch");}
        if(fine && strict){
            require(fine->level>=tier,"hit is coarser than requested target");
            const auto bounds=Leaf{fine->cell,fine->level,fine->id}.bounds();
            const Vec contact=origin+unit(direction)*fine->distance;
            for(int a=0;a<3;++a)require(contact[a]>=bounds.lo[a]-2e-9 &&
                contact[a]<=bounds.hi[a]+2e-9,"contact outside projected target");
        }
    }
}
int main(int argc,char**){
    const bool strict=argc>1;
    int samples=0,mismatches=0;
    for(const Cell root:{Cell{0,10,0},Cell{-33,10,-32},Cell{2046,10,2046}}){
        World world([=](Cell p){return p.x==root.x && p.z==root.z && p.y<=root.y?int(Dirt):int(Air);});
        world.defineRoof(root,TerrainRoof{{10.12,10.81,10.64,10.27}});
        for(double x:{.19,.48,.81})for(double z:{.14,.63}){
            const double height=world.roof(root)->height(x,z);
            checkContact(world,{root.x+x,height+.4,root.z+z},{0,-1,0},.8,strict,mismatches,samples);
        }
        const int n=subdivisions(FineDepth);
        const Cell chip=root*n+Cell{n/2,n/16,n/2};
        require(world.apply({FineDepth,chip,Air})<0,"deep edit did not remove matter");
        World restored([=](Cell p){return p.x==root.x && p.z==root.z && p.y<=root.y?int(Dirt):int(Air);});
        restored.defineRoof(root,TerrainRoof{{10.12,10.81,10.64,10.27}});
        for(const auto& [key,edits]:world.saveChunks())for(const auto& e:edits)restored.apply(e);
        require(!world.sample(FineDepth,chip).amount && !restored.sample(FineDepth,chip).amount,"edit replay");
        const Vec p=chip.v()/n+Vec{.5/n,3.0/n,.5/n};
        checkContact(world,p,{0,-1,0},5.0/n,strict,mismatches,samples);
        checkContact(restored,p,{0,-1,0},5.0/n,strict,mismatches,samples);
        const Cell block=(root+Cell{0,1,0})*n+Cell{n/3,0,n/3};
        require(world.apply({FineDepth,block,Stone,{},true})>0,"place architecture");
        checkContact(world,block.v()/n+Vec{.5/n,2.0/n,.5/n},{0,-1,0},3.0/n,strict,mismatches,samples);
    }
    for(std::uint64_t seed:{62108432ull,8420ull,8421ull}){
        World world(std::filesystem::path("unused-modern-archive"));
        world.setSeed(seed);world.sculptedTerrain=true;
        world.require(9,9);world.require(10,9);
        for(double z:{319.13,319.73}){
            const auto* a=world.roof({319,0,319});const auto* b=world.roof({320,0,319});
            require(a && b && std::abs(a->height(1,z-319)-b->height(0,z-319))<1e-9,"seeded shared seam");
            for(double x:{319.38,320.38}){
                auto* roof=world.roof(floorCell({x,0,z}));
                checkContact(world,{x,roof->height(x-std::floor(x),z-319)+.4,z},{0,-1,0},.8,strict,mismatches,samples);
            }
        }
    }
    World wall([](Cell p){return p.x==2 && p.y==10 && p.z==0?int(Stone):int(Air);});
    std::vector<double> timings;
    for(int i=-4;i<96;++i){
        auto start=std::chrono::steady_clock::now();
        auto hit=wall.ray({.01,10.25,.25+(i+4)%10*.01},{1,0,0},FineDepth,2.5);
        require(hit && hit->id==Stone && std::abs(hit->distance-1.99)<2e-9,"deep wall hit");
        if(i>=0)timings.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
    }
    std::sort(timings.begin(),timings.end());
    std::cout<<std::setprecision(10)<<"CONTACT samples="<<samples<<" mismatches="<<mismatches<<"\n"
             <<"RAY samples="<<timings.size()<<" median_us="<<timings[timings.size()/2]
             <<" p95_us="<<timings[91]<<" p99_us="<<timings[95]<<" max_us="<<timings.back()<<"\n";
}

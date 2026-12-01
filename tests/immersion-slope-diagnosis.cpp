#include "../src/world.hpp"
#include <iostream>
#include <iomanip>
#include <stdexcept>
#include <filesystem>
#include <chrono>
#include <vector>
int main(){
    World w(std::filesystem::path("unused-modern-seeded-archive"));
    w.setSeed(62108432);w.sculptedTerrain=true;
    w.stream({320,45,319},2);
    const auto* roof=w.roof({319,0,319});
    if(!roof)throw std::runtime_error("missing roof");
    const Vec p{319.38,roof->height(.38,.28),319.28};
    std::cout<<std::setprecision(16)<<"original slope "<<p.x<<" "<<p.y<<" "<<p.z<<"\n";
    for(int tier=0;tier<=FineDepth;++tier){
        const double cell=1.0/subdivisions(tier);
        const double offset=tier==0?.42:cell*2;
        const auto h=w.ray(p+Vec{0,offset,0},{0,-1,0},tier,offset*2);
        if(h)std::cout<<"tier "<<tier<<" hit "<<h->distance<<" expected "<<offset<<" material "<<materialName(h->id)<<" level "<<h->level<<" cell "<<h->cell.x<<","<<h->cell.y<<","<<h->cell.z<<"\n";
        else std::cout<<"tier "<<tier<<" MISS expected "<<offset<<"\n";
    }
    for(int y=int(p.y)-2;y<=int(p.y)+2;++y){
        const Cell c{319,y,319};auto s=w.sample(0,c);
        std::cout<<"root y "<<y<<" material "<<materialName(s.id)<<" naturalTree "<<w.naturalTree(c)<<" trunkThroughRoof "<<w.treeThroughRoof(c)<<" leafRoof "<<bool(w.leafRoof({c,0,s.id}))<<"\n";
    }
    std::cout<<"sweep "<<w.sweep(p+Vec{0,.45,0},.006,1,-.9)<<"\n";
}

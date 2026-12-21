// Standalone: c++ -std=c++20 -O2 -Isrc tests/mesh-bounds-regression.cpp src/render.cpp -Wl,-l:libSDL2-2.0.so.0 -o /tmp/mesh-bounds && /tmp/mesh-bounds
#include "render.hpp"
#include <chrono>
#include <iostream>
#include <random>
#include <stdexcept>

viewvisibility::Sphere meshBounds(const std::vector<Vertex>&);
[[gnu::noinline]] static viewvisibility::Sphere indexed(const std::vector<Vertex>& pts){
    if(pts.empty())return {};
    Vec lo{INFINITY,INFINITY,INFINITY},hi{-INFINITY,-INFINITY,-INFINITY};
    for(const auto& p:pts){
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return {};
        for(int i=0;i<3;i++){
            lo[i]=std::min(lo[i],double(i==0?p.x:i==1?p.y:p.z));
            hi[i]=std::max(hi[i],double(i==0?p.x:i==1?p.y:p.z));
        }
    }
    return {(lo+hi)*.5,length((hi-lo)*.5),true};
}
[[gnu::noinline]] static viewvisibility::Sphere direct(const std::vector<Vertex>& p){return meshBounds(p);}
int main(){
    std::mt19937 rng(0x5c4ae);
    std::uniform_real_distribution<float> coord(-80,80);
    std::vector<Vertex> pts;
    auto equal=[&]{
        const auto a=indexed(pts),b=direct(pts);
        if(a.valid!=b.valid || a.center!=b.center || a.radius!=b.radius)
            throw std::runtime_error("mesh bounds changed");
    };
    equal();
    for(int n=1;n<=12000;++n){
        Vertex v{};
        v.x=coord(rng); v.y=n%3?coord(rng):0; v.z=n%4?coord(rng):1;
        pts.push_back(v);
        if(n%23==0||n<6)equal();
    }
    for(float invalid:{INFINITY,-INFINITY,NAN}){
        for(float* c:{&pts[125].x,&pts[125].y,&pts[125].z}){
            const auto save=*c;*c=invalid;equal();*c=save;
        }
    }
    auto bench=[&](auto fn){
        auto start=std::chrono::steady_clock::now();
        double result=0;
        for(int n=0;n<1500;++n){pts[0].z=coord(rng); result+=fn(pts).radius;}
        if(result<=0)throw std::runtime_error("unexpected checksum");
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    };
    double old=INFINITY,next=INFINITY;
    for(int pass=0;pass<5;++pass){old=std::min(old,bench(indexed));next=std::min(next,bench(direct));}
    std::cout<<"PASS: exact valid bounds and invalid handling; best of five (18M vertices each): "
             <<old<<" ms indexed, "<<next<<" ms direct\n";
}

#include "../src/world.hpp"
#include <filesystem>
#include <iostream>
#include <iomanip>
#include <stdexcept>
#include <cmath>
static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static void probe(World& world,Vec p,double scale,const char* label){
    double width=4.15*scale,h=2.25/4.15;
    auto box=World::playerBox(p,width,h);
    std::cout<<std::setprecision(16)<<"TERRA "<<label<<" feet="<<p.x<<","<<p.y<<","<<p.z
       <<" scale="<<scale<<" overlaps="<<world.overlaps(p,width,h)
       <<" initialSweep="<<world.sweep(p,width,1,-19.0/7200*scale,h)
       <<" landingSweep="<<world.sweep(p,width,1,-6*scale,h)<<"\n";
    world.visitMatter(box,[&](Leaf l){
        std::cout<<"leaf "<<l.position.x<<","<<l.position.y<<","<<l.position.z<<" level="<<l.level
           <<" "<<materialName(l.material)<<" roof="<<bool(world.leafRoof(l))
           <<" shaped="<<bool(world.shapedPiece(l))<<"\n";return true;
    });
    for(double x:{-.9,0.,.9})for(double z:{-.9,0.,.9}){
        auto hit=world.ray(p+Vec{x*scale,.01*scale,z*scale},{0,-1,0},0,6*scale);
        std::cout<<"support "<<x<<","<<z<<" "<<(hit?materialName(hit->id):"miss")
            <<" "<<(hit?hit->distance:-1)<<"\n";
    }
}
int main(){
    World w(std::filesystem::path("unused-modern-archive"));
    w.setSeed(62108432);w.sculptedTerrain=true;w.stream({40,61,88},2);
    for(int x=47;x<=52;x++)for(int z=86;z<=90;z++)w.apply({0,{x,60,z},Stone});
    probe(w,{49.5,64,88.5},1,"seeded legacy fixture");
    // Geometry controls use the same real world queries and witness-sized
    // hull at three scales, not a substitute physics implementation.
    for(int tier:{0,4,8}){
        const int n=subdivisions(tier);const double s=1.0/n;
        World room([](Cell){return int(Air);});room.sculptedTerrain=true;
        Cell base{0,10*n,0};
        for(int x=-2;x<=2;x++)for(int z=-2;z<=2;z++)
            room.apply({tier,base+Cell{x,0,z},Stone,{},true});
        Vec p{.5*s,10+4*s,.5*s};
        const double width=4.15*s,h=2.25/4.15;
        require(!room.overlaps(p,width,h),"unsupported body is clear");
        for(int hz:{30,60,120}){
            const double dt=1.0/hz;
            double d=-.5*19*dt*dt*s;
            require(std::abs(room.sweep(p,width,1,d,h)-d)<2e-9,"free initial sweep");
            double land=room.sweep(p,width,1,-5*s,h);
            require(std::abs(p.y+land-(10+s))<=2e-7,"landing height");
            Vec contact=p+Vec{0,land,0};
            require(!room.overlaps(contact,width,h),"landing not embedded");
            require(std::abs(room.sweep(contact,width,1,-.2*s,h))<2e-7,"support arrests sweep");
        }
        for(int x=-2;x<=2;x++)for(int z=-2;z<=2;z++)
            room.apply({tier,base+Cell{x,0,z},Air});
        require(std::abs(room.sweep(p,width,1,-5*s,h)+5*s)<2e-9,"support removal opens sweep");
        std::cout<<"PASS: free, grounded, removed support tier "<<tier<<" 30/60/120 Hz\n";
    }
}

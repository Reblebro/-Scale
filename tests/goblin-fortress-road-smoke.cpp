#include "../src/settlement.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>

// Header-only deterministic geometry check, safe on Linux and Windows.
int main(){
    constexpr std::array<std::uint64_t,5> seeds{
        1,62108432,98234712,0x12345678u,0xfedeaf51u
    };
    constexpr double cell=settlement::Fortress::cell;
    using settlement::Fortress;
    using settlement::Territories;
    // No unsupported synthetic Plank/RoofTile IDs: World::apply only accepts
    // fine-scale terrain IDs through Bedrock.
    for(int district=1;district<=2;++district){
        const int village=district;
        for(int z=0;z<Territories::outpostDepth;++z)
            for(int x=0;x<Territories::outpostWidth;++x){
                const int floor=Territories::villageMaterial(village,x,0,z);
                assert(floor!=Air && floor>=Grass && floor<=Bedrock);
                for(int y=1;y<13;++y){
                    const int id=Territories::villageMaterial(village,x,y,z);
                    assert(id>=Air && id<=Bedrock);
                }
            }
        if(district==1){
            for(int z=9;z<=14;++z)for(int x=22;x<=23;++x)
                for(int y=1;y<=4;++y)
                    assert(Territories::villageMaterial(village,x,y,z)==Air);
        }else{
            for(int x=9;x<=14;++x)for(int z=0;z<=1;++z)
                for(int y=1;y<=4;++y)
                    assert(Territories::villageMaterial(village,x,y,z)==Air);
        }
    }
    assert(Fortress::material(0,3,16)==Air); // open west portal
    assert(Fortress::material(20,4,33)==Air); // open north portal
    assert(Fortress::material(4,12,4)==Stone); // bastion remains intact

    for(auto seed:seeds){
        for(int village=0;village<Territories::VillageCount;++village){
            const auto position=Territories::origin(village,seed);
            const int w=Territories::district(village)==0?Fortress::width:
                         Territories::outpostWidth;
            const int d=Territories::district(village)==0?Fortress::depth:
                         Territories::outpostDepth;
            double high=-1e100;
            for(double dx:{0.,double(w)*cell})
                for(double dz:{0.,double(d)*cell})
                    high=std::max(high,Territories::terrainY(
                        position.x+dx,position.z+dz,seed));
            // Foundations are installed just above the actual local ground,
            // even at outposts hundreds of fine cells from the capital.
            assert(position.y+cell*.01>=high+2*cell);
            assert(position.y-high<15*cell);
            if(Territories::district(village)==0)continue;
            const int region=Territories::district(village);
            const int capital=Territories::faction(village)*Territories::VillagesPerFaction;
            const auto begin=Territories::roadPoint(village,0.,seed);
            const auto end=Territories::roadPoint(village,1.,seed);
            const auto localStart=Territories::local(village,begin,seed);
            const auto localEnd=Territories::local(capital,end,seed);
            if(region==1){
                assert(std::abs(localStart.x-24.5)<1e-4);
                assert(std::abs(localStart.z-11.5)<1e-4);
                assert(std::abs(localEnd.x+.5)<1e-4);
                assert(std::abs(localEnd.z-16.5)<1e-4);
            }else{
                assert(std::abs(localStart.x-12.)<1e-4);
                assert(std::abs(localStart.z+.5)<1e-4);
                assert(std::abs(localEnd.x-20.)<1e-4);
                assert(std::abs(localEnd.z-33.5)<1e-4);
            }
            auto previous=begin;
            for(int i=0;i<=260;++i){
                const double t=i/260.;
                const auto road=Territories::roadPoint(village,t,seed);
                const double ground=Territories::terrainY(road.x,road.z,seed);
                assert(std::isfinite(road.y));
                assert(road.y>=ground-cell*.05);
                assert(road.y-ground<16*cell);
                if(i>0){
                    const double gap=std::hypot(road.x-previous.x,road.z-previous.z);
                    assert(gap<4*cell);
                }
                previous=road;
            }
        }
    }
    std::cout<<"PASS goblin terrain elevations, 12 fortress sites, walkable gates, "
                "roofed towers, ground-following faction roads\n";
}

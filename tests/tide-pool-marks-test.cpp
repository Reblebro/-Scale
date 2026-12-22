#include "../src/tide-pool-marks.hpp"
#include "../src/world.hpp"
#include "../src/world-threads.hpp"
#include <cassert>
#include <iostream>
#include <sstream>

int main(){
    int checked=0;
    for(std::uint64_t i=0;i<48;++i){
        const auto seed=62108432+i*81173;
        const auto sites=threads::layout(seed);
        assert(sites.coast);
        const auto shore=sites.at(threads::Place::Shore);
        const auto marks=tide_pool_marks::layout(shore,seed);
        assert(marks==tide_pool_marks::layout(shore,seed));
        World world(std::filesystem::path{});
        world.setSeed(seed);world.sculptedTerrain=true;
        tide_pool_marks::Log log;
        for(int id=0;id<tide_pool_marks::Count;++id){
            assert(marks[id]);
            assert(log.see(id)&&!log.see(id));
            const Vec at=*marks[id];
            world.stream(floorCell(at),0);
            assert(world.waterAt(at));
            constexpr Vec pad{.20,.17,.20};
            assert(!world.overlaps(Box{at-pad,at+pad}));
            for(int tier=0;tier<=FineDepth;++tier){
                const double size=1./subdivisions(tier);
                const Vec feet=at+Vec{-.12*size,-.31*size,0};
                const double distance=.24*size;
                assert(!world.overlaps(feet,size));
                assert(world.sweep(feet,size,0,distance)==distance);
                assert(!world.overlaps(feet+Vec{distance,0,0},size));
                ++checked;
            }
        }
        assert(world.edits().empty());
        std::stringstream file;log.write(file);
        std::string tag;file>>tag;
        tide_pool_marks::Log restored;
        assert(tag=="tide_pool_marks"&&restored.read(file));
        for(int id=0;id<tide_pool_marks::Count;++id)assert(restored.seen(id));
        for(auto bad:{"2 1","1 8","1 0","1 1 trailing","1 -1"}){
            std::istringstream malformed(bad);
            assert(!restored.read(malformed)&&restored.seen(0));
        }
    }
    std::stringstream absent;tide_pool_marks::Log{}.write(absent);
    assert(absent.str().empty());
    std::cout<<"PASS 48 seeds, 144 near-shore anchors, "<<checked
             <<" real terrain clearance/sweep combinations, deterministic save round-trips\n";
}

#include "../src/world-threads.hpp"
#include "../src/lantern-gardens.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
int main(){
    const auto seed=62108432u;
    const auto sea=threads::layout(seed);
    assert(sea.coast);
    const auto origin=sea.at(threads::Place::Sounding);
    const auto sites=lantern_gardens::layout(origin,seed);
    assert(sites==lantern_gardens::layout(origin,seed));
    int colonies=0;
    for(int i=0;i<lantern_gardens::Count;++i)if(sites[i]){
        ++colonies;
        const auto p=*sites[i];
        const auto d=std::hypot(p.x-origin.x,p.z-origin.z);
        assert(d>=11. && d<=41. && p.y>=16.5 && p.y<=21.65);
        for(int j=0;j<i;++j)if(sites[j])
            assert(std::hypot(p.x-sites[j]->x,p.z-sites[j]->z)>=8.);
    }
    assert(colonies==lantern_gardens::Count);
    using lantern_gardens::light;
    assert(light(0,1.,2.,true)>light(0,1.,12.,true));
    assert(light(0,1.,2.,false)==light(0,1.,12.,true));
    assert(std::abs(light(1,11.999999,1.,true)-light(1,12.000001,1.,true))<1e-5f);
    lantern_gardens::Log log;
    assert(!log.observe(-1)&&!log.observe(3)&&log.observe(2)&&!log.observe(2));
    std::ostringstream out;
    log.write(out);
    assert(out.str()=="reef_field_log 1 4\n");
    std::istringstream saved("1 4"),bad("1 8"),trailing("1 6 extra");
    lantern_gardens::Log restored;
    assert(restored.read(saved)&&restored.seen(2)&&!restored.seen(0));
    assert(!restored.read(bad)&&!restored.read(trailing)&&restored.seen(2));
    std::cout<<"PASS Lantern Gardens: repeatable underwater placement, distance pulses and durable observation\n";
}

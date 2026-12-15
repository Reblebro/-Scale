#include "../src/leviathan-living-water.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
int main(){
    scalevr::LabWorld world(true);WaterArea area(world);
    LivingWaterScene s(area);
    assert(s.selectDynamicAnimal(true));
    const auto original=*s.dynamicAnimal;const auto field=s.water.velocity;
    LivingWaterInputs in{};in.animal={.6,0};
    // Pressure failure after staged animal actuation preserves all state.
    auto fail=s.advance(std::chrono::milliseconds(25),[&](auto){return in;},0);
    assert(fail.rejected>0&&s.clock.ticks()==0&&s.ledger.committed==0);
    assert(s.dynamicAnimal->phase==original.phase&&s.dynamicAnimal->center()==original.center()&&s.water.velocity==field);
    auto ok=s.advance(std::chrono::milliseconds(25),[&](auto){return in;});
    assert(ok.stepped==3&&s.ledger.committed==3&&s.dynamicAnimal->phase!=original.phase);
    assert(s.ledger.animalWork>0&&s.last.articulatedAnimal.accepted);
    assert(!s.selectDynamicAnimal(false));
    // Full-segment envelope rejects a fin near the declared tank boundary,
    // even when the center is still inside. Keep actual scene transaction.
    LivingWaterScene edge(area);assert(edge.selectDynamicAnimal(true));
    edge.dynamicAnimal->torso.body.position.x=3.9;edge.dynamicAnimal->tail.body.position.x=3.9;
    const auto e=*edge.dynamicAnimal;const auto w=edge.water.velocity;
    fail=edge.advance(std::chrono::milliseconds(25),[&](auto){return in;});
    assert(fail.rejected>0&&edge.lastReject==LivingWaterReject::Domain&&edge.ledger.committed==0);
    assert(edge.dynamicAnimal->phase==e.phase&&edge.dynamicAnimal->center()==e.center()&&edge.water.velocity==w);
    std::cout<<"PASS dynamic scene pressure rollback, full-segment domain and mode gate\n";
}

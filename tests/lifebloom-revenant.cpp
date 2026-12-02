#include "revenant-wave.hpp"
#include <stdexcept>
#include <iostream>
#include <limits>
#ifndef REVENANT_LEDGER_ONLY
#include "expedition.hpp"
#include <set>
#endif
static void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(){
    revenant::Wave w;
    w.enable(false);
    check(!w.active && !w.tick(7.5) && w.tick(.5),"first preparation");
    w.begin(24,5);
    check(w.population()==6 && w.active,"first horde");
    check(w.finish()==0 && w.number==1,"no spawn or predator-only clear must not pay");
    check(w.tick(12),"retry delay");
    w.begin(24,5);w.killed();
    revenant::Wave loaded;
    check(loaded.restore(w.number,w.active,w.kills,w.wait,w.anchorX,w.anchorZ,48,58),"restore active wave");
    check(loaded.finish()==1 && loaded.number==2 && loaded.finish()==0,"reward once");
    revenant::Wave next;
    check(next.restore(loaded.number,loaded.active,loaded.kills,loaded.wait,loaded.anchorX,loaded.anchorZ,48,58),"restore committed reward");
    check(next.finish()==0 && next.number==2,"reload cannot issue prior reward");
    check(!next.restore(0,1,0,0,24,5,48,58),"reject invalid wave");
    check(!next.restore(2,1,21,0,24,5,48,58),"reject invalid kills");
    check(!next.restore(2,0,1,12,-1,-1,48,58),"reject intermission with kills");
    check(!next.restore(2,1,1,std::numeric_limits<double>::quiet_NaN(),24,5,48,58),"reject NaN");
    check(!next.restore(2,1,1,0,999,5,48,58),"reject invalid anchor");
    for(int i=2;i<=10000;++i){
        check(next.number==i && next.tick(12),"escalation and intermission");
        next.begin(24,5);next.killed();
        check(next.population()>=6 && next.population()<=20,"bounded population");
        const auto reward=revenant::rewardFor(i);
        check(reward.rounds>=10 && reward.rounds<=68 && reward.timber>0 && reward.iron>0,"bounded reward");
        check(next.finish()==i && next.finish()==0,"one-time completion");
    }
    check(revenant::speed(10,0)>revenant::speed(1,0) && revenant::speed(1,0)!=revenant::speed(1,2),"varied escalating behavior");
    std::cout<<"PASS: 10000 wave numbers, preparation, reward replay, save validation and bounded escalation\n";
#ifndef REVENANT_LEDGER_ONLY
    int tested=0;
    for(bool modern:{false,true})for(int family=0;family<2;++family)for(int depth=0;depth<micro::Count;++depth){
        if(depth==expedition::Village)continue;
        micro::Area area(family,depth,modern?std::optional<std::uint64_t>{62108432}:std::nullopt,modern);
        expedition::Wildlife wildlife;
        wildlife.wave.enable(false);
        wildlife.prepare(area);
        check(wildlife.defeated.all(),"no live intermission enemies");
        wildlife.beginWave(area,floorCell(micro::Arrival));
        check(wildlife.wave.active && !wildlife.defeated.all(),"valid initial horde");
        std::set<Cell> positions;
        for(int id=0;id<expedition::Hostiles;++id)if(!wildlife.defeated[id]){
            const auto& mob=wildlife.enemies[id];
            check(positions.insert(floorCell(mob.feet)).second,"unique spawn");
            check(!area.overlaps(mob.feet,.62),"spawn collision");
            check(std::hypot(mob.feet.x-micro::Arrival.x,mob.feet.z-micro::Arrival.z)>=6,"spawn exclusion");
        }
        const auto old=wildlife.defeated;
        int target=0;while(wildlife.defeated[target])++target;
        const auto center=wildlife.enemies[target].feet+Vec{0,.79,0};
        double contact=0;
        check(wildlife.hit(center-Vec{0,0,.1},{0,0,1},.2,contact,85),"real weapon hit path");
        check(wildlife.defeated.count()==old.count()+1 && wildlife.wave.kills==1,"kill ledger");
        expedition::Wildlife restored;
        restored.wave=wildlife.wave;restored.defeated=wildlife.defeated;
        for(int id=0;id<expedition::Hostiles;++id)if(!wildlife.defeated[id])restored.restoredWaveMobs[id]=wildlife.enemies[id];
        restored.prepare(area);
        check(restored.defeated[target] && restored.wave.kills==1,"reload does not resurrect or duplicate kill");
        ++tested;
    }
    std::cout<<"PASS: "<<tested<<" hidden-realm spawn and combat fixtures\n";
#endif
}

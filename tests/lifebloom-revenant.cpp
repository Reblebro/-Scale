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
    // A committed receipt owns the sequence, whether the stale snapshot
    // still has live enemies or has skipped ahead and can no longer pay.
    revenant::Wave stale;
    check(stale.restore(3,1,2,0,24,5,48,58),"old live snapshot fixture");
    check(stale.reconcile(4)&&!stale.active&&stale.number==5&&stale.kills==0&&
          stale.wait==12.&&stale.anchorX==-1&&stale.anchorZ==-1,"paid wave cannot spawn again");
    check(stale.restore(8,1,1,0,24,5,48,58),"ahead snapshot fixture");
    check(stale.reconcile(4)&&!stale.active&&stale.number==5,"unrewardable skipped wave recovers");
    check(stale.restore(5,1,3,0,24,5,48,58),"pending-credit fixture");
    check(!stale.reconcile(4)&&stale.active&&stale.kills==3,"next-wave payout is retained pending capacity");
    check(stale.reconcile(revenant::Wave::MaxWave)&&!stale.active&&
          stale.number==revenant::Wave::MaxWave&&!stale.reconcile(revenant::Wave::MaxWave),
          "completed campaign no longer runs stale waves");
    revenant::Wave absent;
    check(!absent.reconcile(0)&&!absent.enabled,"original legacy realm remains a first visit");
    check(absent.reconcile(5)&&absent.enabled&&!absent.active&&absent.number==6,"missing wave record uses saved receipt");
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
    micro::Area edited(0,0,62108432,true);
    expedition::Wildlife shifted;
    shifted.wave.enable(false);
    const auto requested=floorCell(micro::Arrival);
    for(int y=2;y<=13;++y)edited.set({requested.x,y,requested.z},Stone);
    check(shifted.beginWave(edited,requested),"sealed anchor uses nearby same-level footing");
    check(shifted.wave.anchorX!=requested.x||shifted.wave.anchorZ!=requested.z,"sealed anchor not reused");
    check(!shifted.defeated.all(),"re-anchored wave actually spawns hostiles");
    shifted.restoredWaveMobs[0]=shifted.enemies[0];
    check(shifted.reconcileWave(1)&&!shifted.wave.active&&shifted.defeated.all()&&
          !shifted.restoredWaveMobs[0],"stale active hostiles erased before world prepares");
    const auto impossible=Cell{requested.x,micro::Height-1,requested.z};
    check(!shifted.beginWave(edited,impossible)&&!shifted.wave.active&&shifted.wave.wait==2.,
          "no nearby footing waits instead of attempting every frame");
    check(!shifted.wave.tick(1.)&&shifted.wave.tick(1.),"quiet retry is bounded");
    micro::Area changedFloor(0,0,62108432,true);
    expedition::Wildlife prior;
    prior.wave.enable(false);
    check(prior.beginWave(changedFloor,floorCell(micro::Arrival)),"saved fallback fixture starts");
    int damaged=0;while(prior.defeated[damaged])++damaged;
    expedition::Wildlife surfaceReload;
    surfaceReload.wave=prior.wave;surfaceReload.defeated=prior.defeated;
    auto hovering=prior.enemies[damaged];
    hovering.feet={20.5,16.,25.5};hovering.health=23;hovering.attack=.41;
    check(!changedFloor.overlaps(hovering.feet,.62)&&
          changedFloor.sweep(hovering.feet,.62,1,-1.95)<=-1.949,"floating save position fixture");
    surfaceReload.restoredWaveMobs[damaged]=hovering;
    surfaceReload.prepare(changedFloor);
    const auto& replacement=surfaceReload.enemies[damaged];
    check(!surfaceReload.defeated[damaged]&&replacement.feet!=hovering.feet&&
          changedFloor.sweep(replacement.feet,.62,1,-1.95)>-1.949,
          "unsupported save position relocates to genuine foothold");
    check(replacement.health==23&&replacement.attack==.41,"fallback does not heal previously damaged creature");

    micro::Area trapped(0,0,62108432,true);
    const auto isolated=Cell{24,11,8};
    trapped.set({isolated.x,isolated.y-1,isolated.z},Stone,true);
    // Force the standable column onto a tiny platform with no linked
    // neighbours at that elevation; a wave cannot actually start there.
    for(int y=1;y<isolated.y-1;++y)trapped.set({isolated.x,y,isolated.z},Stone,true);
    trapped.set(isolated,Air,true);
    trapped.set(isolated+Cell{0,1,0},Air,true);
    const Vec top=isolated.v()+Vec{.5,.02,.5};
    check(!trapped.overlaps(top,.62)&&trapped.sweep(top,.62,1,-.1)>-.1,
          "empty-ring fixture has a genuinely standable but isolated platform");
    expedition::Wildlife emptyRing;
    emptyRing.wave.enable(false);
    check(!emptyRing.beginWave(trapped,isolated)&&!emptyRing.wave.active&&
          emptyRing.wave.number==1&&emptyRing.wave.wait==2.,
          "empty spawn ring defers without an active phantom encounter");
    expedition::Wildlife interrupted;
    interrupted.wave.enable(false);
    interrupted.wave.begin(isolated.x,isolated.z);
    interrupted.wave.killed();
    interrupted.defeated.set();
    interrupted.defeated.reset(0);
    interrupted.restoredWaveMobs[0]=hovering;
    interrupted.prepare(trapped);
    check(!interrupted.wave.active&&interrupted.wave.number==1&&interrupted.wave.kills==0&&
          interrupted.wave.wait==2.,"invalidated last survivor retries the same wave instead of awarding a partial clear");
    expedition::Wildlife earned;
    earned.wave.enable(false);
    earned.wave.begin(isolated.x,isolated.z);
    earned.wave.killed();
    earned.defeated.set();
    earned.prepare(trapped);
    check(earned.wave.active&&earned.wave.kills==1&&earned.defeated.all(),
          "actual clear still has a payable receipt after the terrain changes");

    micro::Area flooded(0,0,62108432,true);
    const Cell pool=requested;
    for(int y=1;y<pool.y;++y)flooded.set({pool.x,y,pool.z},Water,true);
    for(int y=pool.y;y<=pool.y+1;++y)flooded.set({pool.x,y,pool.z},Air,true);
    const Vec poolFeet=pool.v()+Vec{.5,.02,.5};
    check(flooded.at(pool+Cell{0,-1,0})==Water&&!flooded.overlaps(poolFeet,.62)&&
          flooded.sweep(poolFeet,.62,1,-1.95)<=-1.949,"non-solid flooded anchor fixture");
    expedition::Wildlife onWater;
    onWater.wave.enable(false);
    check(onWater.beginWave(flooded,pool),"valid adjacent shore begins the wave");
    check(onWater.wave.anchorX!=pool.x||onWater.wave.anchorZ!=pool.z,
          "open water is not accepted as an encounter foothold");
    std::cout<<"PASS: "<<tested<<" hidden-realm spawn and combat fixtures\n";
#endif
}

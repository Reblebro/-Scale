#include "../src/leviathan-living-autonomy.hpp"
#include <iostream>
#include <iomanip>
#include <stdexcept>
using namespace leviathan;
using namespace leviathan::behavior;
using namespace std::chrono_literals;
static void check(bool x,const char* why){if(!x)throw std::runtime_error(why);}
static LivingWaterInputs idle(std::uint64_t){return {};}
static std::optional<double> clearance(Vec p,Vec d,double range,double radius){
    // Bounded reference pool only; no claim of actual terrain avoidance.
    double hit=range;
    for(int k:{0,2}){
        const double lo=(k==0?WaterArea::MinX:WaterArea::MinZ)+radius;
        const double hi=(k==0?WaterArea::MaxX:WaterArea::MaxZ)-radius;
        if(p[k]<lo||p[k]>hi)return {};
        if(d[k]>1e-12)hit=std::min(hit,(hi-p[k])/d[k]);
        if(d[k]<-1e-12)hit=std::min(hit,(lo-p[k])/d[k]);
    }
    return std::clamp(hit,0.,range);
}
static constexpr Vec goal{0,-1.3,-9.};
static bool sameMemory(const Memory& a,const Memory& b){
    return a.remainingJoules==b.remainingJoules&&a.desiredYaw==b.desiredYaw&&
        a.effort==b.effort&&a.lastTick==b.lastTick&&a.nextDecision==b.nextDecision&&
        a.turnSide==b.turnSide&&a.mode==b.mode&&a.initialized==b.initialized&&
        a.decisions==b.decisions&&a.limitedTicks==b.limitedTicks&&a.missingSensors==b.missingSensors;
}
static void sameScene(const LivingWaterScene& a,const LivingWaterScene& b){
    check(a.water.velocity==b.water.velocity&&a.flow.pressureImpulse==b.flow.pressureImpulse,"field state differs");
    for(auto pair:{std::pair{a.human.rigid,b.human.rigid},std::pair{a.animal.rigid,b.animal.rigid},std::pair{a.hull.rigid,b.hull.rigid}}){
        const auto& x=pair.first;const auto& y=pair.second;
        check(x.body.position==y.body.position&&x.body.velocity==y.body.velocity&&
              x.angularMomentum==y.angularMomentum,"body state differs");
        check(x.orientation.x==y.orientation.x&&x.orientation.y==y.orientation.y&&
              x.orientation.z==y.orientation.z&&x.orientation.w==y.orientation.w,"orientation differs");
    }
    check(a.animal.phase==b.animal.phase&&a.animal.angle==b.animal.angle,"gait state differs");
}
struct Result{
    LivingWaterScene scene;
    Memory mind;
    double hull{},human{},p{},div{},peakWork{};
    explicit Result(const WaterArea& a,double budget):scene(a),mind{budget}{}
};
static Result replay(const WaterArea& area,int hz,double budget){
    Result r(area,budget);
    const auto initial=r.scene.momentum();
    for(int i=0;i<2*hz;++i){
        const auto ns=std::int64_t(i+1)*1000000000/hz-std::int64_t(i)*1000000000/hz;
        const auto q=advanceAutonomous(r.scene,r.mind,Reef,ReefRequestRate,goal,
            std::chrono::nanoseconds(ns),idle,clearance);
        check(!q.rejected&&!q.discarded,"actual scene rejected autonomy fixture");
        const auto delta=r.scene.momentum()-initial;
        r.p=std::max(r.p,std::hypot(delta.x,delta.z));
        r.div=std::max(r.div,r.scene.last.divergence);
        r.peakWork=std::max(r.peakWork,r.scene.last.animalWork);
        check(r.scene.last.humanWork==0&&r.scene.last.pilotWork==0,"receiver was actively powered");
        r.hull=std::max(r.hull,length(horizontal(r.scene.hull.rigid.body.velocity)));
        r.human=std::max(r.human,length(horizontal(r.scene.human.rigid.body.velocity)));
    }
    check(r.scene.clock.ticks()==240&&r.mind.lastTick==239&&r.scene.clock.fractionUnits()==0,"one accepted tick owner");
    check(r.p<1e-6&&r.div<=1e-8,"field or momentum contract");
    std::cout<<std::setprecision(12)<<"W04_SCENE hz="<<hz<<" budget="<<budget<<" hull="<<r.hull
        <<" human="<<r.human<<" P="<<r.p<<" div="<<r.div<<" peakWork="<<r.peakWork
        <<" spent="<<budget-r.mind.remainingJoules<<" decisions="<<r.mind.decisions
        <<" fishZ="<<r.scene.animal.rigid.body.position.z<<"\n";
    return r;
}
int main(){
    std::cout<<std::unitbuf;
    scalevr::LabWorld world(true);WaterArea area(world);
    const auto empty=replay(area,72,0.),a=replay(area,72,48.);
    check(empty.hull<1e-12&&empty.human<1e-12&&empty.peakWork==0.,"idle reference has horizontal source");
    check(a.hull>1e-10&&a.human>1e-10&&a.peakWork>0.&&a.mind.remainingJoules<48.,"autonomous shared field response absent");
    check(a.scene.animal.rigid.body.position.z<-6.6,"actual autonomous forward movement absent");
    for(int hz:{90,120}){
        const auto b=replay(area,hz,48.);
        sameScene(a.scene,b.scene);check(sameMemory(a.mind,b.mind),"presentation changed decision memory");
    }
    // First tick commits; second rejects due to invalid pilot. The memory
    // must match a one-tick reference, not a two-decision trial.
    LivingWaterScene partial(area),one(area);Memory pm{48.},om{48.};
    const auto pr=advanceAutonomous(partial,pm,Reef,ReefRequestRate,goal,25ms,
        [](std::uint64_t tick){auto x=idle(tick);if(tick==1)x.pilot.surge=std::numeric_limits<double>::quiet_NaN();return x;},clearance);
    const auto once=advanceAutonomous(one,om,Reef,ReefRequestRate,goal,8333334ns,idle,clearance);
    check(pr.rejected&&pr.stepped==1&&pr.discarded==2&&once.stepped==1,"mid-frame rejection fixture failed");
    sameScene(partial,one);check(sameMemory(pm,om),"rejected second tick charged behavior");
    const auto resumed=advanceAutonomous(partial,pm,Reef,ReefRequestRate,goal,8333334ns,idle,clearance);
    const auto twice=advanceAutonomous(one,om,Reef,ReefRequestRate,goal,8333334ns,idle,clearance);
    check(resumed.stepped==1&&twice.stepped==1,"recovery tick absent");
    sameScene(partial,one);check(sameMemory(pm,om),"recovery repeated prior decision");
    // Real pressure rejection with actual nonzero autonomous intent.
    LivingWaterScene failed(area);Memory fm{48.};const auto savedMind=fm;
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x)
        failed.water.velocity[LocalWater::index(x,y,z)]={std::sin(2*Pi*x/12)+.4*std::sin(6*Pi*x/12),0,0};
    const auto snapshot=failed;
    const auto rejected=advanceAutonomous(failed,fm,Reef,ReefRequestRate,goal,25ms,idle,clearance,1);
    check(rejected.rejected&&rejected.stepped==0&&rejected.discarded==3,"pressure rejection absent");
    sameScene(failed,snapshot);check(sameMemory(fm,savedMind),"pressure rejection consumed behavior energy");
    std::cout<<"PASS actual LivingWaterScene autonomous input, passive actors, exact cadence, partial/pressure rollback and recovery\n";
}

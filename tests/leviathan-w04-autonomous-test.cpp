// Extends W08's pinned cross-lane fixture with autonomous behavior and
// transactional behavior memory; no production encounter/tick owner added.
#include "../src/leviathan-tail-intent.hpp"
#include "../src/leviathan-piloted-sub.hpp"
#include "../src/leviathan-flow.hpp"
#include "../src/leviathan-clock.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace leviathan;
using namespace leviathan::behavior;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
struct Result {
    Vec creature,sub,velocity;
    double hullPeak{},impulse{},work{},reserved{},residual{},divergence{},decisionUs{};
    std::uint64_t ticks{},decisions{},limitedTicks{};
};
static Result replay(int hz,double budget,bool solve){
    LocalWater water(10.,{-60,-110,-60});
    PointTail giant(Leviathan,{0,-40,0});
    PilotedSub sub;sub.rigid.body.position={0,-40,30};
    Memory mind{budget};
    WaterFlow flow;OceanClock clock;
    const Vec initial=water.momentum()+giant.rigid.body.momentum()+sub.rigid.body.momentum();
    const Vec goal{0,-40,-25}; // known waypoint in bounded reference domain
    Result r;
    for(int frame=0;frame<2*hz;++frame){
        const auto ns=(std::int64_t(frame+1)*1'000'000'000/hz)-
                      (std::int64_t(frame)*1'000'000'000/hz);
        const auto timing=clock.advance(std::chrono::nanoseconds(ns),[&](std::uint64_t tick,double dt){
            check(tick==r.ticks,"duplicate authoritative tick");
            auto w=water;auto g=giant;auto s=sub;auto f=flow;auto m=mind;
            // Conservative bounded sensor for this reference: sphere-enlarged
            // hull AABB and finite patch bounds, not global object knowledge.
            const auto clearance=[&](Vec p,Vec d,double range,double radius)->std::optional<double>{
                const Vec half{radius,radius,radius};
                const Vec lo=w.origin+half,hi=w.origin+Vec{1,1,1}*(w.cellSize*LocalWater::Side)-half;
                double hit=range;
                for(int k=0;k<3;++k){
                    if(p[k]<lo[k]||p[k]>hi[k])return {};
                    if(d[k]>1e-12)hit=std::min(hit,(hi[k]-p[k])/d[k]);
                    if(d[k]<-1e-12)hit=std::min(hit,(lo[k]-p[k])/d[k]);
                }
                const Vec center=s.rigid.body.position;
                const Vec bounds=half+Vec{1,1,1}*s.rigid.body.radius();
                return std::clamp(std::min(hit,rayBox(p,d,center-bounds,center+bounds,hit)),0.,range);
            };
            const auto began=std::chrono::steady_clock::now();
            const auto request=decideTail(m,Giant,GiantRequestRate,g,w,tick,goal,clearance);
            r.decisionUs+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-began).count();
            check(request.behavior.accepted,"invalid autonomous decision");
            const auto thrust=g.step(w,request.actuator,dt);
            check(thrust.positiveWork<=request.behavior.reservedWork+1e-7,"autonomous work exceeded reservation");
            PilotReport pilot;
            check(s.step(w,{},pilot,dt)&&pilot.positiveWork==0&&pilot.wetThrusters==0,"receiver was powered");
            if(solve){
                const auto report=f.advance(w,dt,.04);
                check(report.accepted&&report.advancedSeconds==dt,"field rejected tick");
                r.divergence=std::max(r.divergence,report.after);
            }
            check(g.rigid.valid()&&s.rigid.valid(),"invalid body after coupled tick");
            // Publish the behavior memory with the accepted body/water state,
            // not before a field failure. No additional body advancement.
            water=w;giant=g;sub=s;flow=f;mind=m;
            ++r.ticks;r.impulse+=thrust.impulse;r.work+=thrust.positiveWork;
            r.reserved+=request.behavior.reservedWork;
            r.residual=std::max(r.residual,length(water.momentum()+giant.rigid.body.momentum()+sub.rigid.body.momentum()-initial));
            r.hullPeak=std::max(r.hullPeak,length(sub.rigid.body.velocity));
        });
        check(timing.discarded==0,"unexpected dropped physics tick");
    }
    check(clock.ticks()==240&&r.ticks==240,"wrong simulated time");
    r.creature=giant.rigid.body.position;r.sub=sub.rigid.body.position;r.velocity=sub.rigid.body.velocity;
    r.decisions=mind.decisions;r.limitedTicks=mind.limitedTicks;
    check(r.residual<1e-5,"closed horizontal momentum balance");
    check(r.reserved<=budget+1e-7&&r.work<=r.reserved+1e-7,"cumulative effort allowance");
    return r;
}
int main(){
    const auto empty=replay(72,0.,true),disconnected=replay(72,360000.,false);
    const auto active=replay(72,360000.,true);
    check(empty.impulse==0.&&empty.hullPeak<1e-10,"unpowered source or receiver moved");
    check(disconnected.impulse>0.&&disconnected.hullPeak<1e-10,"separate sampling stencils coupled without field");
    check(active.impulse>0.&&active.hullPeak>1e-8&&active.divergence<=1e-8,"autonomous field-mediated influence absent");
    check(active.decisions==8&&active.creature.z<0.,"expected autonomous cadence and forward motion");
    std::cout<<std::setprecision(12)<<"W04_AUTONOMOUS empty_mps="<<empty.hullPeak
       <<" disconnected_mps="<<disconnected.hullPeak<<" active_mps="<<active.hullPeak
       <<" impulse_Ns="<<active.impulse<<" work_J="<<active.work<<" reserved_J="<<active.reserved
       <<" P_residual_Ns="<<active.residual<<" divergence_per_s="<<active.divergence
       <<" decisions="<<active.decisions<<" limited_ticks="<<active.limitedTicks
       <<" mean_decision_us="<<active.decisionUs/active.ticks<<" (host only)\n";
    for(int hz:{90,120}){
        const auto a=replay(hz,360000.,true);
        check(a.creature==active.creature&&a.sub==active.sub&&a.velocity==active.velocity&&
              a.reserved==active.reserved&&a.decisions==active.decisions,"presentation changed physical/behavior state");
        std::cout<<"W04_REPLAY hz="<<hz<<" ticks="<<a.ticks<<" final_hull_mps="<<length(a.velocity)<<"\n";
    }
    std::cout<<"PASS autonomous creature, passive hull, accepted shared fluid and exact presentation replay\n";
}

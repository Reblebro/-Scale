#include "../src/leviathan-entity-mind.hpp"
#include "../src/leviathan-clock.hpp"
#include <iostream>
#include <iomanip>
#include <stdexcept>
using namespace leviathan;
using namespace leviathan::behavior;
using namespace scalevr;
using namespace std::chrono_literals;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static auto clear=[](Vec,Vec,double range,double)->std::optional<double>{return range;};
struct Fixture {
    PointTail a{ReefFish,{-8.05,-12,-7.1}},b{ReefFish,{7.95,-12,7.1}};
    LocalWater water{4.,{-24,-24,-24}};
    EntityMind ma{11,0,Memory{48.}},mb{22,0,Memory{12.}};
    EntityRegions<2> owners;
    PhysicalResidency physical;
    OceanClock clock;
    unsigned seams{},rejected{},wrongIdentity{};
    double work{},residual{};
    Vec initial{};
    Fixture(){
        a.rigid.body.velocity={1,0,0};b.rigid.body.velocity={1,0,0};
        initial=water.momentum()+a.rigid.body.momentum()+b.rigid.body.momentum();
        const auto u=updates(a,b);
        const std::array<PhysicalInterest,2> requests{{{u[0].swept,PhysicalReason::Actor},{u[1].swept,PhysicalReason::Actor}}};
        physical.update(requests,0.);
        check(owners.initialize(0,u,physical)==EntityRegionStatus::Accepted,"initial roster");
    }
    std::array<EntityRegionUpdate,2> updates(const PointTail& x,const PointTail& y)const{
        return {{{ma.id,x.rigid.body.position,sweptInterest(a.rigid.body.position,x.rigid.body.position,2.,PhysicalReason::Actor).swept},
                 {mb.id,y.rigid.body.position,sweptInterest(b.rigid.body.position,y.rigid.body.position,2.,PhysicalReason::Actor).swept}}};
    }
    OceanClock::Result advance(std::chrono::nanoseconds elapsed,bool inject=false){
        return clock.advance(elapsed,[&](std::uint64_t tick,double dt){
            auto aa=a,bb=b;auto ww=water;auto rr=owners;auto pp=physical;
            check(!stageMind(ma,owners,b,water,Reef,ReefRequestRate,tick,{10,-12,-7},clear),"swapped body accepted");++wrongIdentity;
            auto am=stageMind(ma,owners,a,water,Reef,ReefRequestRate,tick,{10,-12,-7},clear);
            auto bm=stageMind(mb,owners,b,water,Reef,ReefRequestRate,tick,{25,-12,7},clear);
            check(am&&bm,"valid roster rejected before actuation");
            auto ar=aa.step(ww,am->request.actuator,dt);
            auto br=bb.step(ww,bm->request.actuator,dt);
            check(ar.advanced&&br.advanced,"physical advancement failed");
            check(ar.positiveWork<=am->request.behavior.reservedWork+1e-8&&br.positiveWork<=bm->request.behavior.reservedWork+1e-8,"work bound");
            auto u=updates(aa,bb);
            const std::array<PhysicalInterest,2> requests{{{u[0].swept,PhysicalReason::Actor},{u[1].swept,PhysicalReason::Actor}}};
            pp.update(requests,dt);
            if(inject&&tick==1){
                // Late roster failure after both actual body/field trials.
                u[1].id=u[0].id;
                check(rr.commit(tick+1,u,pp)==EntityRegionStatus::Roster,"late duplicate not rejected");
                check(!acceptMind(ma,*am,rr,aa),"uncommitted roster accepted memory");
                ++rejected;return OceanClock::TickDecision::Reject;
            }
            std::swap(u[0],u[1]); // roster order must not identify minds
            check(rr.commit(tick+1,u,pp)==EntityRegionStatus::Accepted,"valid region commit rejected");
            auto m1=acceptMind(ma,*am,rr,aa),m2=acceptMind(mb,*bm,rr,bb);
            check(m1&&m2,"accepted trial memory rejected");
            check(!acceptMind(ma,*bm,rr,aa)&&!acceptMind(*m1,*am,rr,aa),"swapped or duplicate publication accepted");
            seams+=rr.find(ma.id)->owner!=owners.find(ma.id)->owner;
            seams+=rr.find(mb.id)->owner!=owners.find(mb.id)->owner;
            a=aa;b=bb;water=ww;owners=rr;physical=pp;ma=*m1;mb=*m2;
            work+=ar.positiveWork+br.positiveWork;
            residual=std::max(residual,length(water.momentum()+a.rigid.body.momentum()+b.rigid.body.momentum()-initial));
            return OceanClock::TickDecision::Commit;
        });
    }
};
static void equal(const Fixture& a,const Fixture& b){
    check(a.water.velocity==b.water.velocity&&a.a.rigid.body.position==b.a.rigid.body.position&&
          a.b.rigid.body.position==b.b.rigid.body.position&&a.a.rigid.angularMomentum==b.a.rigid.angularMomentum&&
          a.b.rigid.angularMomentum==b.b.rigid.angularMomentum&&a.a.rigid.body.velocity==b.a.rigid.body.velocity&&
          a.b.rigid.body.velocity==b.b.rigid.body.velocity&&a.a.phase==b.a.phase&&a.b.phase==b.b.phase,
          "actor or water state differed after retry");
    check(a.owners.tick()==b.owners.tick()&&a.physical.remaining==b.physical.remaining&&
          a.ma.memory.remainingJoules==b.ma.memory.remainingJoules&&a.mb.memory.remainingJoules==b.mb.memory.remainingJoules&&
          a.ma.memory.decisions==b.ma.memory.decisions&&a.mb.memory.decisions==b.mb.memory.decisions&&
          a.ma.committedTick==b.ma.committedTick&&a.mb.committedTick==b.mb.committedTick&&a.work==b.work,
          "ownership or mind state differed after retry");
}
int main(){
    Fixture fault,reference;
    auto rejected=fault.advance(25ms,true);
    auto first=reference.advance(8333334ns);
    check(rejected.rejected&&rejected.stepped==1&&rejected.discarded==2&&first.stepped==1,"late rejection accounting");
    equal(fault,reference);
    // Rejected due ticks were discarded; feed equivalent subsequent
    // accepted ticks, not equal wall time with different discarded work.
    for(int i=1;i<240;++i){
        // Each interval is one tick rounded UP to nanoseconds. Both
        // clocks have different fractional remainders after the rejection;
        // 240 such intervals cannot accumulate another whole physics tick.
        check(fault.advance(8333334ns).stepped==1,"fault recovery tick");
        check(reference.advance(8333334ns).stepped==1,"reference tick");
    }
    equal(fault,reference);
    check(fault.clock.ticks()==240&&fault.owners.tick()==240&&fault.seams>=2&&fault.rejected==1,"missing seam or recovery");
    check(fault.ma.memory.remainingJoules>=0&&fault.mb.memory.remainingJoules>=0&&
          fault.work<=60.-fault.ma.memory.remainingJoules-fault.mb.memory.remainingJoules+1e-8&&fault.residual<1e-7,"conservation");
    std::cout<<std::setprecision(12)<<"W04_ENTITY ticks="<<fault.clock.ticks()<<" seams="<<fault.seams
       <<" rejected="<<fault.rejected<<" wrong_identity_rejected="<<fault.wrongIdentity
       <<" a_remaining_J="<<fault.ma.memory.remainingJoules<<" b_remaining_J="<<fault.mb.memory.remainingJoules
       <<" work_J="<<fault.work<<" P_residual_Ns="<<fault.residual<<" mind_bytes="<<sizeof(EntityMind)<<"\n";
    std::cout<<"PASS identity-bound minds, reordered roster, late rejection, atomic retry, no duplicate expenditure\n";
}

#include "../src/leviathan-mesh-hull-loads.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static const std::array<Vec,8> vertices{{{-.5,-.5,-1},{.5,-.5,-1},{.5,.5,-1},{-.5,.5,-1},
                                         {-.5,-.5,1},{.5,-.5,1},{.5,.5,1},{-.5,.5,1}}};
static const std::array<HydroTriangle,12> faces{{{0,2,1},{0,3,2},{4,5,6},{4,6,7},
    {0,1,5},{0,5,4},{3,7,6},{3,6,2},{0,4,7},{0,7,3},{1,2,6},{1,6,5}}};
struct State{
    PilotedSub hull;
    LocalWater water;
    OceanClock clock;
    double work{},loss{},maxP{},maxEnergyExcess{};
    explicit State(double salinity):water(*makeNearSurfaceWater(2.,{-12,-24,-12},20,salinity)){
        auto& b=hull.rigid.body;
        b.position={0,-8,-5};b.volume=2.;b.mass=water.density*b.volume;
        hull.halfExtent={.5,.5,1};
        hull.rigid.inertia={5.*b.mass/12.,5.*b.mass/12.,2.*b.mass/12.};
    }
    Vec p()const{return hull.rigid.body.momentum()+water.momentum();}
    double e()const{return hull.rigid.energy()+water.kineticEnergy();}
};
static State replay(int hz,double salinity,bool powered,double cn,double initialSpeed=0.){
    State s(salinity);
    s.hull.rigid.body.velocity.z=-initialSpeed;
    // Coefficients and geometry are a reference box fixture, not measured hull data.
    const MeshHullProfile profile{vertices,faces,20,salinity,cn,.001,0};
    for(int frame=0;frame<hz;++frame){
        const auto elapsed=std::chrono::nanoseconds((frame+1)*1'000'000'000LL/hz-frame*1'000'000'000LL/hz);
        const auto result=s.clock.advance(elapsed,[&](std::uint64_t,double dt){
            auto h=s.hull;auto w=s.water;MeshHullLoadReport r;
            const Vec p0=s.p();const double e0=s.e();
            PilotCommand command;command.surge=powered?.35:0.;
            if(!applyMeshHullLoads(h,w,command,profile,r,dt)){
                std::cerr<<"rejected stage "<<r.rejectedStage<<" tick "<<s.clock.ticks()<<" hz "<<hz<<" salt "<<salinity<<" powered "<<powered<<" cn "<<cn<<" speed "<<initialSpeed<<"\n";
                return OceanClock::TickDecision::Reject;
            }
            const Vec p1=h.rigid.body.momentum()+w.momentum();
            s.maxP=std::max(s.maxP,length(p1-p0-r.externalImpulse));
            assert(length(r.externalImpulse)<1e-8&&length(r.externalAngularImpulse)<1e-8);
            const double diss=r.normal.dissipated+r.shear.dissipated;
            const double after=h.rigid.energy()+w.kineticEnergy();
            const double excess=after-e0-r.pilot.positiveWork+diss;
            s.maxEnergyExcess=std::max(s.maxEnergyExcess,excess);
            assert(excess<1e-7*std::max(1.,e0+r.pilot.positiveWork));
            if(!h.rigid.advance(dt))return OceanClock::TickDecision::Reject;
            s.hull=h;s.water=w;s.work+=r.pilot.positiveWork;s.loss+=diss;
            return OceanClock::TickDecision::Commit;
        });
        assert(!result.rejected&&result.discarded==0);
    }
    assert(s.clock.ticks()==120&&s.clock.discardedTicks()==0&&s.maxP<1e-8);
    return s;
}
int main(){
    auto a=replay(72,35,true,1.),b=replay(90,35,true,1.),c=replay(120,35,true,1.);
    for(const auto* r:{&b,&c}){
        assert(a.hull.rigid.body.position==r->hull.rigid.body.position);
        assert(a.hull.rigid.body.velocity==r->hull.rigid.body.velocity);
        assert(a.hull.rigid.angularMomentum==r->hull.rigid.angularMomentum);
        assert(a.water.velocity==r->water.velocity&&a.work==r->work&&a.loss==r->loss);
    }
    assert(a.hull.rigid.body.position.z<-5.&&a.work>0&&a.loss>0);
    auto off=replay(72,35,false,1.);
    assert(length(off.hull.rigid.body.velocity)<1e-9&&off.work==0&&off.loss<1e-15);
    auto coast=replay(72,35,false,1.,2.);
    auto shearOnly=replay(72,35,false,0.,2.);
    assert(coast.hull.rigid.body.velocity.z>-2.&&coast.loss>shearOnly.loss);
    assert(coast.hull.rigid.body.velocity.z>shearOnly.hull.rigid.body.velocity.z);
    auto fresh=replay(72,0,true,1.);assert(fresh.water.density<a.water.density&&fresh.work>0);
    State invalid(35);MeshHullLoadReport r;auto old=invalid.water.velocity;
    auto oldBody=invalid.hull.rigid.body;
    auto wrong=MeshHullProfile{vertices,faces,20,0,1.,.001,0};
    assert(!applyMeshHullLoads(invalid.hull,invalid.water,{.35},wrong,r));
    wrong.salinity=35;invalid.hull.rigid.body.volume=3.;
    assert(!applyMeshHullLoads(invalid.hull,invalid.water,{.35},wrong,r));
    assert(invalid.water.velocity==old&&invalid.hull.rigid.body.position==oldBody.position);
    invalid.hull.rigid.body.volume=2.;invalid.hull.rigid.body.position.y=-.25;
    assert(!applyMeshHullLoads(invalid.hull,invalid.water,{.35},wrong,r));
    assert(invalid.water.velocity==old);
    std::cout.precision(12);
    std::cout<<"PASS 120 ticks each at 72/90/120 Hz, actual powered hull displacement "
        <<-5.-a.hull.rigid.body.position.z<<" m; work "<<a.work<<" J; loss "<<a.loss
        <<" J; max momentum residual "<<a.maxP<<" Ns; max force-stage energy excess "<<a.maxEnergyExcess
        <<" J; coast speed "<<-coast.hull.rigid.body.velocity.z
        <<" m/s; shear-only speed "<<-shearOnly.hull.rigid.body.velocity.z<<" m/s\n";
}

#include "../src/leviathan-mesh-hull-loads.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static constexpr std::array<Vec,8> vertices{{{-.5,-.5,-1},{.5,-.5,-1},{.5,.5,-1},{-.5,.5,-1},
                                            {-.5,-.5,1},{.5,-.5,1},{.5,.5,1},{-.5,.5,1}}};
static constexpr std::array<HydroTriangle,12> faces{{{0,2,1},{0,3,2},{4,5,6},{4,6,7},
    {0,1,5},{0,5,4},{3,7,6},{3,6,2},{0,4,7},{0,7,3},{1,2,6},{1,6,5}}};
static bool near(double a,double b){return std::abs(a-b)<=1e-9*std::max({1.,std::abs(a),std::abs(b)});}
static LocalWater field(double salt){return *makeNearSurfaceWater(1.,{-6,-6,-6},20,salt);}
static PilotedSub hull(double rho,double y){
    PilotedSub h;h.rigid.body.position={0,y,0};
    h.rigid.body.volume=2.;h.rigid.body.mass=rho;
    h.halfExtent={.5,.5,1.};
    h.rigid.inertia={5.*rho/12.,5.*rho/12.,2.*rho/12.};
    return h;
}
static Vec momentum(const PilotedSub& h,const LocalWater& w){return h.rigid.body.momentum()+w.momentum();}
static void staticSweep(double salt){
    auto w=field(salt);MeshHullProfile p{vertices,faces,20,salt,1.,.001,0.};
    for(int i=0;i<=200;++i){
        const double y=(100-i)*.01;
        auto h=hull(w.density,y);auto trial=w;
        MeshHullLoadReport r;
        assert(applyMeshHullLoads(h,trial,{},p,r));
        const double depth=std::clamp(.5-y,0.,1.);
        const double area=depth==0?0.:2.+6.*depth+(y<-.5?2.:0.);
        assert(near(r.loadWettedArea,area)&&near(r.hydro.totalVolume,2.));
        assert(near(r.hydro.displacedVolume,2.*depth));
        assert(near(r.externalImpulse.y,w.density*Gravity*(2.*depth-1.)*Step));
        assert(length(r.externalAngularImpulse)<1e-8&&trial.velocity==w.velocity);
    }
    auto h=hull(w.density,0.);h.rigid.body.velocity={1.,0,0};
    MeshHullLoadReport r;
    const auto old=h;const auto oldWater=w;
    assert(!applyMeshHullLoads(h,w,{.1},p,r));
    assert(h.rigid.body.velocity==old.rigid.body.velocity&&w.velocity==oldWater.velocity);
    assert(applyMeshHullLoads(h,w,{},p,r)&&r.normal.applied>0&&r.shear.applied>0);
    assert(h.rigid.body.velocity.x<1.&&r.pilot.positiveWork==0.);
    // A missing wet interpolation halo rejects atomically.
    auto missing=*makeNearSurfaceWater(1.,{-6,-12,-6},20,salt);
    h=old;auto saved=missing.velocity;
    assert(!applyMeshHullLoads(h,missing,{},p,r));
    assert(h.rigid.body.velocity==old.rigid.body.velocity&&missing.velocity==saved);
}
struct Replay{
    LocalWater water=field(35);
    PilotedSub body=hull(water.density,.7);
    OceanClock clock;
    unsigned dry{},partial{},full{};
    double maxResidual{};
};
static Replay crossing(int hz,double entrySpeed,bool expectFull){
    Replay s;s.body.rigid.body.velocity.y=-entrySpeed;
    const MeshHullProfile p{vertices,faces,20,35,.8,.001,0.};
    for(int f=0;f<2*hz;++f){
        const auto ns=std::chrono::nanoseconds((f+1)*1'000'000'000LL/hz-f*1'000'000'000LL/hz);
        const auto result=s.clock.advance(ns,[&](std::uint64_t,double dt){
            auto h=s.body;auto w=s.water;
            MeshHullLoadReport r;
            const Vec before=momentum(h,w);
            if(!applyMeshHullLoads(h,w,{},p,r,dt)){
                std::cerr<<"stage "<<r.rejectedStage<<" tick "<<s.clock.ticks()<<" y "<<h.rigid.body.position.y<<"\n";
                return OceanClock::TickDecision::Reject;
            }
            s.maxResidual=std::max(s.maxResidual,length(momentum(h,w)-before-r.externalImpulse));
            if(r.hydro.displacedVolume<1e-9)++s.dry;
            else if(r.hydro.displacedVolume>2.-1e-9)++s.full;
            else ++s.partial;
            assert(r.pilot.positiveWork==0&&r.normal.dissipated>=0&&r.shear.dissipated>=0);
            if(!h.rigid.advance(dt))return OceanClock::TickDecision::Reject;
            s.body=h;s.water=w;
            return OceanClock::TickDecision::Commit;
        });
        assert(!result.rejected&&result.discarded==0);
    }
    std::cerr<<"coverage hz "<<hz<<" ticks "<<s.clock.ticks()<<" dry "<<s.dry<<" partial "<<s.partial<<" full "<<s.full<<" residual "<<s.maxResidual<<" final y "<<s.body.rigid.body.position.y<<"\n";
    assert(s.clock.ticks()==240&&s.dry&&s.partial&&s.maxResidual<1e-8);
    assert(expectFull?s.full>0:s.full==0);
    return s;
}
int main(){
    staticSweep(0);staticSweep(35);
    // Keep the original low-energy trajectory as a no-full-immersion control.
    const auto gentle=crossing(72,.8,false);
    const auto a=crossing(72,4.,true),b=crossing(90,4.,true),c=crossing(120,4.,true);
    for(const auto* s:{&b,&c}){
        assert(s->body.rigid.body.position==a.body.rigid.body.position);
        assert(s->body.rigid.body.velocity==a.body.rigid.body.velocity);
        assert(s->body.rigid.angularMomentum==a.body.rigid.angularMomentum);
        assert(s->water.velocity==a.water.velocity&&s->dry==a.dry&&s->partial==a.partial&&s->full==a.full);
    }
    std::cout<<"PASS 402 freshwater/seawater waterline loads; 240 ticks each at 72/90/120 Hz; dry "<<a.dry
        <<", partial "<<a.partial<<", full "<<a.full<<"; max external-accounted P residual "<<a.maxResidual<<" Ns; gentle entry partial ticks "<<gentle.partial<<"\n";
}

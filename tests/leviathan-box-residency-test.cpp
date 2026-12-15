#include "../src/leviathan-box-residency.hpp"
#include <cassert>
#include <iostream>
#include <random>
using namespace leviathan;
using namespace scalevr;
static bool inside(Vec p,Box b){
    for(int i=0;i<3;++i)if(p[i]<b.lo[i]||p[i]>b.hi[i])return false;
    return true;
}
int main(){
    RigidSwimBody b;b.body.position={-8.5,-12,0.5};
    b.inertia={1,1,1};b.angularMomentum={0,40,0};
    const Vec half{.3,.3,1.2};
    auto initial=sweptRigidBoxBounds(b,half,0);
    auto swept=sweptRigidBoxBounds(b,half,Step);
    assert(initial&&swept&&initial->hi.x<-8&&swept->hi.x>-8);
    PhysicalResidency physical;
    const std::array<PhysicalInterest,1> begin{{{*initial,PhysicalReason::Actor}}};
    physical.update(begin,0.);
    EntityRegions<1> owner;
    std::array<EntityRegionUpdate,1> u{{{1,b.body.position,*initial}}};
    assert(owner.initialize(0,u,physical)==EntityRegionStatus::Accepted);
    const int page=owner.find(1)->owner;
    assert(b.advance(Step));
    u[0]={1,b.body.position,*swept};
    // Body center is unchanged, but a rotated corner crosses the seam.
    assert(owner.commit(1,u,physical)==EntityRegionStatus::MissingInterest);
    assert(owner.tick()==0&&owner.find(1)->owner==page);
    const std::array<PhysicalInterest,1> request{{{*swept,PhysicalReason::Actor}}};
    physical.update(request,Step);
    assert(owner.commit(1,u,physical)==EntityRegionStatus::Accepted);
    assert(owner.tick()==1&&owner.find(1)->owner==page);
    // Two distinct free intervals around an impulse. Endpoint-only bounds
    // would miss the reversal point. Preserve the union of accepted sweeps.
    RigidSwimBody turn;turn.body.position={0,0,0};turn.body.velocity={240,0,0};
    const Vec h{.1,.1,.1};
    auto a=sweptRigidBoxBounds(turn,h,Step*.5);assert(a&&turn.advance(Step*.5));
    turn.body.velocity={-240,0,0};
    auto c=sweptRigidBoxBounds(turn,h,Step*.5);assert(c&&turn.advance(Step*.5));
    auto merged=unionRigidSweeps(*a,*c);
    assert(merged&&merged->hi.x>=1.1&&turn.body.position==Vec{});
    // Check all eight actual vertices at 17 elapsed times per free
    // segment with the existing midpoint integrator, across five scales.
    std::mt19937 rng(562);std::uniform_real_distribution<double> f(-1.,1.);
    unsigned checked=0;
    for(double s:{1e-6,1e-3,1.,40.,1e6})for(int i=0;i<160;++i){
        RigidSwimBody p;
        p.body.position={s*f(rng),s*f(rng),s*f(rng)};
        p.body.velocity={s*100*f(rng),s*100*f(rng),s*100*f(rng)};
        p.inertia={1,3,7};p.angularMomentum={300*f(rng),300*f(rng),300*f(rng)};
        const Vec axis=unit(Vec{f(rng),f(rng),f(rng)});
        const double angle=Pi*f(rng);
        p.orientation={axis.x*std::sin(angle*.5),axis.y*std::sin(angle*.5),axis.z*std::sin(angle*.5),std::cos(angle*.5)};
        const Vec dims{s*.1,s*.5,s*1.2};
        auto bounds=sweptRigidBoxBounds(p,dims,Step);assert(bounds);
        for(int j=0;j<=16;++j){
            auto q=p;assert(q.advance(Step*j/16.));
            for(int k=0;k<8;++k){
                const Vec v{(k&1)?dims.x:-dims.x,(k&2)?dims.y:-dims.y,(k&4)?dims.z:-dims.z};
                assert(inside(q.body.position+scalevr::rotate(q.orientation,v),*bounds));++checked;
            }
        }
    }
    assert(!sweptRigidBoxBounds(b,{0,1,1},Step));
    assert(!sweptRigidBoxBounds(b,half,Step*2));
    std::cout<<"PASS W02 registry rotating seam readiness, rollback, reversal union and "<<checked<<" sampled vertices within bounds\n";
}

#include "../src/leviathan-mixed-island.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static RigidSwimBody segment(double m,Vec p,Vec v={}){
    RigidSwimBody a;a.body.mass=m;a.body.position=p;a.body.velocity=v;a.inertia={m,m,m};return a;
}
template<std::size_t N> static Vec p(const std::array<RigidSwimBody,N>& b){Vec v{};for(auto& x:b)v+=x.body.momentum();return v;}
template<std::size_t N> static Vec l(const std::array<RigidSwimBody,N>& b){Vec v{};for(auto& x:b)v+=x.angularMomentum+cross(x.body.position,x.body.momentum());return v;}
template<std::size_t N> static bool same(const std::array<RigidSwimBody,N>& a,const std::array<RigidSwimBody,N>& b){
    for(std::size_t i=0;i<N;++i){
        const auto& x=a[i];const auto& y=b[i];
        if(x.body.position!=y.body.position||x.body.velocity!=y.body.velocity||x.angularMomentum!=y.angularMomentum||
           x.orientation.x!=y.orientation.x||x.orientation.y!=y.orientation.y||x.orientation.z!=y.orientation.z||x.orientation.w!=y.orientation.w)return false;
    }return true;
}
static HingeSolve h(Vec a,Vec b){
    HingeSolve x;x.anchor.localA=a;x.anchor.localB=b;x.maxSweeps=64;
    x.linearTolerance=1e-7;x.angularTolerance=1e-7;return x;
}
static auto chain(){
    return std::array<IslandHinge,3>{{{0,1,h({.5,0,0},{-.5,0,0})},{1,2,h({.5,0,0},{-.5,0,0})},{2,3,h({.5,0,0},{-.5,0,0})}}};
}
static MixedIslandLimits limits(){MixedIslandLimits x;x.maxPasses=128;x.maxHingeSweeps=8192;x.contactTolerance=1e-7;return x;}
static void wall(){
    std::array<RigidSwimBody,4> b{segment(1,{-3.5,0,0},{2,0,0}),segment(1,{-2.5,0,0},{2,0,0}),segment(1,{-1.5,0,0},{2,0,0}),segment(1,{-.5,0,0},{2,0,0})};
    const auto before=b;const auto hinges=chain();
    std::array<IslandContact,1> contacts{{{3,4,ContactPoint{{0,0,0},{1,0,0},0,0,0},100}}};
    auto cap=contacts;cap[0].maxImpulse=.1;
    auto r=solveMixedIsland(b,hinges,cap,limits());
    assert(r.status==MixedIslandStatus::ImpulseBudget&&same(b,before));
    auto one=limits();one.maxPasses=1;
    r=solveMixedIsland(b,hinges,contacts,one);
    assert(r.status==MixedIslandStatus::Unconverged&&same(b,before));
    auto limited=hinges;for(auto& x:limited)x.constraint.anchor.maxImpulse=.1;
    r=solveMixedIsland(b,limited,contacts,limits());
    assert(r.status==MixedIslandStatus::Unconverged&&same(b,before));
    r=solveMixedIsland(b,hinges,contacts,limits());
    if(!r.accepted())std::cerr<<"WALL_FAIL status="<<int(r.status)<<" passes="<<r.passes<<" inner="<<r.hingeSweeps<<std::endl;
    assert(r.accepted());
    double residual=0;for(auto& x:b)residual=std::max(residual,length(x.body.velocity));
    assert(residual<1e-6&&std::abs(r.anchorReaction.x-8)<1e-5);
    assert(length(p(b)+r.anchorReaction-p(before))<1e-10&&length(l(b)+r.anchorAngularReaction-l(before))<1e-10);
    assert(std::abs(r.kineticChange+8)<1e-9&&r.positiveRowEnergy<1e-10);
    std::cout<<"wall passes="<<r.passes<<" hinge_sweeps="<<r.hingeSweeps<<" residual_m_s="<<residual
             <<" reaction_Ns="<<r.anchorReaction.x<<" energy_change_J="<<r.kineticChange<<" rollback=1\n";
}
static void impact(){
    std::array<RigidSwimBody,5> b{segment(1,{-3.5,0,0},{2,0,0}),segment(1,{-2.5,0,0},{2,0,0}),segment(1,{-1.5,0,0},{2,0,0}),segment(1,{-.5,0,0},{2,0,0}),segment(4,{.5,0,0})};
    const auto before=b;const auto hinges=chain();
    std::array<IslandContact,1> contacts{{{3,4,ContactPoint{{0,0,0},{1,0,0},0,0,0},100}}};
    const auto r=solveMixedIsland(b,hinges,contacts,limits());assert(r.accepted());
    double residual=0,e=0;for(auto& x:b){residual=std::max(residual,std::abs(x.body.velocity.x-1));e+=x.energy();}
    assert(residual<1e-6&&std::abs(e-4)<1e-9);
    assert(length(p(b)-p(before))<1e-10&&length(l(b)-l(before))<1e-10&&length(r.anchorReaction)==0);
    std::cout<<"impact passes="<<r.passes<<" hinge_sweeps="<<r.hingeSweeps<<" residual_m_s="<<residual
             <<" final_energy_J="<<e<<" impulse_Ns="<<r.contacts[0].impulse<<"\n";
    // Inelastic mode refuses unimplemented restitution and friction.
    auto invalid=contacts;invalid[0].contact.restitution=.5;
    const auto saved=b;assert(solveMixedIsland(b,hinges,invalid,limits()).status==MixedIslandStatus::Invalid&&same(b,saved));
    invalid=contacts;invalid[0].contact.friction=.5;
    assert(solveMixedIsland(b,hinges,invalid,limits()).status==MixedIslandStatus::Invalid&&same(b,saved));
}
static void multiple(){
    // Two independent orthogonal contacts can stop a joined body pair.
    std::array<RigidSwimBody,2> b{segment(1,{0,0,0},{2,1,0}),segment(1,{0,0,0},{2,1,0})};
    const auto before=b;
    const std::array<IslandHinge,1> hinges{{{0,1,h({},{})}}};
    std::array<IslandContact,2> contacts{{{1,2,ContactPoint{{.5,0,0},{1,0,0},0,0,0},100},
        {1,2,ContactPoint{{0,.5,0},{0,1,0},0,0,0},100}}};
    auto r=solveMixedIsland(b,hinges,contacts,limits());
    assert(r.accepted()&&length(b[0].body.velocity)<1e-6&&length(b[1].body.velocity)<1e-6);
    assert(length(r.anchorReaction-Vec{4,2,0})<1e-6);
    assert(length(p(b)+r.anchorReaction-p(before))<1e-10&&length(l(b)+r.anchorAngularReaction-l(before))<1e-10);
    for(auto& c:r.contacts)assert(c.normalResidual<=limits().contactTolerance&&c.complementarityResidual<=limits().contactTolerance);
    std::cout<<"orthogonal_two_contacts passes="<<r.passes<<" reaction_error="<<length(r.anchorReaction-Vec{4,2,0})<<'\n';
    // Nonorthogonal contact rows can overconstrain if the first accumulated
    // impulse needs release. This limited solver must reject atomically.
    b=before;contacts[1].contact.point={.3,.4,0};contacts[1].contact.normal={.6,.8,0};
    r=solveMixedIsland(b,hinges,contacts,limits());
    assert(r.status==MixedIslandStatus::Unconverged&&same(b,before));
    assert(r.contacts[0].complementarityResidual>limits().contactTolerance);
    std::cout<<"oblique_active_set_reject passes="<<r.passes<<" complementarity_residual="
             <<r.contacts[0].complementarityResidual<<" rollback=1\n";
}
int main(){std::cout<<std::unitbuf<<std::setprecision(12);wall();impact();multiple();std::cout<<"PASS mixed island contact/joint simultaneous acceptance and rollback\n";}

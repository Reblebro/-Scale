#include "../src/leviathan-finite-face.hpp"
#include "../src/leviathan-structure.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace leviathan::structure;
int main(){
    const Cell source{0,11,0},support{0,10,0},solid{3,11,0};
    World world([&](Cell p){return p==support||p==solid?Stone:Air;});
    const Bounds region{{-2,7,-2},{2,15,3}};
    const std::set<Cell> anchors{support};
    const auto ready=[](Cell){return true;};
    assert(world.apply({0,source,Timber,{},true})==FullVolume);
    assert(world.apply({0,support,Air})==-FullVolume);
    std::vector<Fragment> active;
    assert(detachOne(world,region,anchors,ready,active)&&active.size()==1);
    assert(!detachOne(world,region,anchors,ready,active));
    auto& f=active.front();
    assert(f.source==source&&f.matter==FullVolume&&f.rigid.body.mass==550);
    assert(fullCube(world,solid,Stone));
    const Box obstacle{solid.v(),solid.v()+Vec{1,1,1}};
    constexpr Vec half{.5,.5,.5};
    // Controlled lateral initial condition and restitution reference,
    // not a measured timber/stone impact law. No force/gravity application
    // in this collision-only tick; the common owner stages forces first.
    f.rigid.body.velocity={360,0,0};
    const auto revision=world.revision();
    const auto p=f.rigid.body.momentum();
    const double initialEnergy=f.rigid.energy();
    const auto start=f.rigid.body.position;
    constexpr double size=1./.48,height=.48;
    const Vec feet=start-Vec{0,.5,0};
    assert(!world.overlaps(feet,size,height));
    const double desktopAllowed=world.sweep(feet,size,0,360*Step,height);
    assert(std::abs(desktopAllowed-2.)<2e-7);
    OceanClock clock;
    double residual=0.,entryError=0.;
    auto tick=clock.advance(std::chrono::nanoseconds(8333334),[&](std::uint64_t index,double dt){
        assert(index==0);
        auto hit=finiteFaceImpact(f.rigid,half,obstacle,dt,0.,.5);
        assert(hit&&std::abs(hit->time-2./360.)<1e-12);
        entryError=std::abs(hit->time*360.-desktopAllowed);
        assert(entryError<2e-7&&f.rigid.advance(hit->time));
        const auto reaction=solveContact(f.rigid,nullptr,hit->contact);
        assert(reaction.accepted&&reaction.normalImpulse>0&&f.rigid.angularMomentum==Vec{});
        assert(f.rigid.body.velocity.x==-180);
        residual=length(f.rigid.body.momentum()-p+reaction.anchorReaction);
        assert(residual<1e-8&&std::abs(f.rigid.energy()/initialEnergy-.25)<1e-12);
        assert(f.rigid.advance(dt-hit->time));
    });
    assert(tick.stepped==1&&tick.discarded==0&&clock.ticks()==1);
    assert(!world.overlaps(f.rigid.body.position-Vec{0,.5,0},size,height));
    assert(sweepFiniteBox(f.rigid,half,obstacle).kind==FiniteSweepKind::Clear);
    assert(world.revision()==revision&&world.sample(0,source).amount==0&&world.playerOwned(0,source));
    assert(fullCube(world,solid,Stone)&&f.matter==FullVolume&&f.rigid.body.mass==550);
    std::cout<<"PASS actual W03 detached timber cube, desktop World sweep oracle, W01 tick, W05 finite contact and ownership preservation\n";
    std::cout<<"desktop sweep skin difference "<<entryError<<" m; anchored momentum residual "<<residual<<" N s; energy ratio "<<f.rigid.energy()/initialEnergy<<"\n";
}

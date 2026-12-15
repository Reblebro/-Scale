#include "../src/leviathan-hinge-island.hpp"
#include "../src/leviathan-clock.hpp"
#include <chrono>
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static RigidSwimBody body(Vec p){
    RigidSwimBody b;b.body.mass=1;b.body.position=p;b.inertia={1,1,1};return b;
}
template<std::size_t N> static Vec momentum(const std::array<RigidSwimBody,N>& b){
    Vec p{};for(const auto& x:b)p+=x.body.momentum();return p;
}
template<std::size_t N> static Vec angular(const std::array<RigidSwimBody,N>& b){
    Vec p{};for(const auto& x:b)p+=x.angularMomentum+cross(x.body.position,x.body.momentum());return p;
}
template<std::size_t N> static bool same(const std::array<RigidSwimBody,N>& a,const std::array<RigidSwimBody,N>& b){
    for(std::size_t i=0;i<N;++i){
        const auto& x=a[i];const auto& y=b[i];
        if(x.body.position!=y.body.position||x.body.velocity!=y.body.velocity||x.angularMomentum!=y.angularMomentum||
           x.orientation.x!=y.orientation.x||x.orientation.y!=y.orientation.y||x.orientation.z!=y.orientation.z||x.orientation.w!=y.orientation.w)return false;
    }return true;
}
static HingeSolve hinge(Vec a,Vec b){
    HingeSolve h;h.anchor.localA=a;h.anchor.localB=b;h.maxSweeps=64;
    h.linearTolerance=1e-6;h.angularTolerance=1e-6;
    h.stop.maxRelativeRate=2;return h;
}
static void chain(){
    std::array<RigidSwimBody,4> b{body({0,0,0}),body({1,0,0}),body({2,0,0}),body({3,0,0})};
    b[0].body.velocity={4,0,0};const auto before=b;
    std::array<IslandHinge,3> links{{{0,1,hinge({.5,0,0},{-.5,0,0})},{1,2,hinge({.5,0,0},{-.5,0,0})},{2,3,hinge({.5,0,0},{-.5,0,0})}}};
    auto one=links;for(auto& x:one)x.constraint.maxSweeps=1;
    auto r=solveHingeIsland(b,one);assert(r.status==HingeStatus::Unconverged&&same(b,before));
    auto limited=links;for(auto& x:limited)x.constraint.anchor.maxImpulse=.01;
    r=solveHingeIsland(b,limited);assert(r.status==HingeStatus::Unconverged&&same(b,before));
    for(const auto& x:r.links)assert(x.anchorImpulse<=.01+1e-14);
    auto duplicate=links;duplicate[2]=duplicate[0];
    assert(solveHingeIsland(b,duplicate).status==HingeStatus::Invalid&&same(b,before));
    r=solveHingeIsland(b,links);assert(r.accepted());
    double vError=0,e=0;for(const auto& x:b){vError=std::max(vError,std::abs(x.body.velocity.x-1));e+=x.energy();}
    assert(vError<2e-6&&std::abs(e-2)<1e-9);
    assert(length(momentum(b)-momentum(before))<1e-12&&length(angular(b)-angular(before))<1e-12);
    std::cout<<"chain sweeps="<<r.sweeps<<" max_velocity_error_m_s="<<vError<<" final_energy_J="<<e
             <<" rollback_single_sweep=1 rollback_caps=1\n";
}
static void branched(){
    std::array<RigidSwimBody,4> b{body({0,0,0}),body({1,0,0}),body({-1,0,0}),body({0,1,0})};
    std::array<IslandHinge,3> links{{{0,1,hinge({.5,0,0},{-.5,0,0})},{0,2,hinge({-.5,0,0},{.5,0,0})},{0,3,hinge({0,.5,0},{0,-.5,0})}}};
    const Vec p0=momentum(b),l0=angular(b);Vec external{};
    double maxGap=0,peak=0,energy=0,pe=0,le=0;
    unsigned sweeps=0;
    for(int tick=0;tick<240;++tick){
        const Vec load{0,0,.08*Step};b[1].angularMomentum+=load;external+=load;
        const auto drive=actuateAxis(b[0],b[2],{0,0,1},.3*std::sin(tick*Step*2*Pi),.3,.2,.002);
        assert(drive.accepted&&drive.positiveWork<=.002+1e-12);
        auto r=solveHingeIsland(b,links);
        if(!r.accepted()){std::cerr<<"REJECT tick="<<tick<<" sweeps="<<r.sweeps<<std::endl;std::abort();}
        sweeps+=r.sweeps;peak=std::max(peak,double(r.sweeps));energy+=r.positiveRowEnergy;
        for(const auto& x:r.links){maxGap=std::max(maxGap,x.gap);assert(x.linearResidual<=1e-6&&x.alignmentResidual<=1e-6&&x.stopResidual<=1e-6);}
        for(auto& x:b)assert(x.advance(Step));
        pe=std::max(pe,length(momentum(b)-p0));le=std::max(le,length(angular(b)-l0-external));
    }
    assert(maxGap<.005&&pe<1e-10&&le<1e-10);
    std::cout<<"branched ticks=240 mean_sweeps="<<double(sweeps)/240<<" peak_sweeps="<<peak<<" max_gap_m="<<maxGap
             <<" gross_row_energy_J="<<energy<<" P_error="<<pe<<" L_error="<<le<<'\n';
    // Whole-island energy cap: a correction on one limb must roll back every
    // body, not just the body or link that exceeded the cap.
    b[1].body.position.x+=.01;for(auto& x:b){x.body.velocity={};x.angularMomentum={};}
    const auto original=b;
    const auto r=solveHingeIsland(b,links,Step,0.);
    assert(r.status==HingeStatus::EnergyBudget&&r.positiveRowEnergy>0&&same(b,original));
}
struct WetResult{std::array<RigidSwimBody,4> bodies;LocalWater water;double maxGap{},pError{},lError{},gain{},impulse{},energyUpper{};unsigned ticks{},sweeps{};};
static WetResult wet(unsigned hz,double current,bool axial=false){
    WetResult o{{body({-1.5,-12,0}),body({-.5,-12,0}),body({.5,-12,0}),body({1.5,-12,0})},LocalWater{}};
    const Vec direction=axial?Vec{1,0,0}:Vec{0,0,1};
    o.water.velocity.fill(direction*current);
    std::array<IslandHinge,3> links{{{0,1,hinge({.5,0,0},{-.5,0,0})},{1,2,hinge({.5,0,0},{-.5,0,0})},{2,3,hinge({.5,0,0},{-.5,0,0})}}};
    const auto p0=momentum(o.bodies)+o.water.momentum(),l0=angular(o.bodies)+angularMomentumWater(o.water);
    auto energy=[&](){double e=o.water.kineticEnergy();for(const auto& x:o.bodies)e+=x.energy();return e;};
    const double e0=energy();
    OceanClock clock;
    for(unsigned f=1;f<=hz*2;++f){
        auto ns=std::int64_t(f)*1000000000/hz-std::int64_t(f-1)*1000000000/hz;
        clock.advance(std::chrono::nanoseconds(ns),[&](std::uint64_t,double dt){
            auto& fin=o.bodies.back();
            const Vec offset=scalevr::rotate(fin.orientation,{.3,0,0});
            const auto sample=o.water.sample(fin.body.position+offset);assert(sample);
            const Vec rel=sample->velocity-fin.pointVelocity(offset);
            const double speed=length(rel);
            const auto load=pointImpulse(fin,o.water,offset,unit(rel),.5*o.water.density*.025*speed*speed*dt,0.);
            o.impulse+=load.impulse;
            const auto solved=solveHingeIsland(o.bodies,links,dt);
            if(!solved.accepted()){
                std::cerr<<"WET_REJECT tick="<<o.ticks<<" sweeps="<<solved.sweeps<<std::endl;
                std::abort();
            }
            o.gain+=solved.positiveRowEnergy;o.sweeps+=solved.sweeps;
            for(const auto& link:solved.links)o.maxGap=std::max(o.maxGap,link.gap);
            for(auto& x:o.bodies)assert(x.advance(dt));
            ++o.ticks;
            o.pError=std::max(o.pError,length(momentum(o.bodies)+o.water.momentum()-p0));
            o.lError=std::max(o.lError,length(angular(o.bodies)+angularMomentumWater(o.water)-l0));
        });
    }
    o.energyUpper=energy()-e0-o.gain;
    const double parentTravel=dot(o.bodies.front().body.position-Vec{-1.5,-12,0},direction);
    Vec center{};for(const auto& b:o.bodies)center+=b.body.position*.25;
    const double parentDistance=length(o.bodies.front().body.position-Vec{-1.5,-12,0});
    std::cout<<"wet hz="<<hz<<" current="<<current<<" axial="<<axial<<" ticks="<<o.ticks<<" parent_travel_m="<<parentTravel
             <<" parent_distance_m="<<parentDistance<<" center_downstream_m="<<dot(center-Vec{0,-12,0},direction)<<" body_P_downstream_Ns="<<dot(momentum(o.bodies),direction)
             <<" impulse_Ns="<<o.impulse<<" max_gap_m="<<o.maxGap<<" P_error="<<o.pError
             <<" L_error="<<o.lError<<" energy_upper_J="<<o.energyUpper<<" sweeps="<<o.sweeps<<'\n';
    assert(o.ticks==240&&clock.discardedTicks()==0&&clock.fractionUnits()==0);
    assert(o.maxGap<.005&&o.pError<1e-5&&o.lError<1e-4&&o.energyUpper<1e-5);
    if(current==0)assert(parentTravel==0&&parentDistance==0&&o.impulse==0);
    else{
        // The off-axis load produces rotation and articulation. The failed
        // 802f6e6 / 97a2522 fixture assumed every point must translate
        // downstream by >.1m; total body momentum and COM are the appropriate
        // directional observables. Retain a nonzero root motion requirement.
        assert(parentDistance>.1&&dot(center-Vec{0,-12,0},direction)>.1&&
               dot(momentum(o.bodies),direction)>0&&o.impulse>0);
        // For a collinear load with no induced torque, the original
        // downstream root displacement gate is physically appropriate.
        if(axial)assert(parentTravel>.1);
    }
    return o;
}
int main(){
    std::cout<<std::unitbuf<<std::setprecision(12);chain();branched();
    const auto off=wet(72,0),a=wet(72,1.5),b=wet(90,1.5),c=wet(120,1.5);
    (void)off;
    assert(same(a.bodies,b.bodies)&&same(b.bodies,c.bodies));
    assert(a.water.velocity==b.water.velocity&&b.water.velocity==c.water.velocity);
    assert(a.sweeps==b.sweeps&&b.sweeps==c.sweeps);
    const auto axial=wet(120,1.5,true);(void)axial;
    std::cout<<"PASS chain and branched island, all-link residual, aggregate budgets, rollback\n";
}

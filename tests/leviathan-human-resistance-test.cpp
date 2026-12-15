#include "../src/leviathan-human-resistance.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static double energy(const RigidSwimBody& b,const LocalWater& w){return b.energy()+w.kineticEnergy();}
static Vec momentum(const RigidSwimBody& b,const LocalWater& w){return b.body.momentum()+w.momentum();}
int main(){
    RigidSwimBody b;b.body.position={0,-4,0};
    const auto profile=HumanResistanceProfile::from(HumanDimensions{},b.body);
    assert(profile);
    const auto r=profile->radius;
    assert(std::abs(4*Pi*r.x*r.y*r.z/3-b.body.volume)<1e-15);
    const double forward=profile->area({0,0,1}),head=profile->area({0,1,0}),side=profile->area({1,0,0});
    assert(forward==b.body.area&&head>0&&head<side&&side<forward);
    assert(std::abs(side/forward-r.z/r.x)<1e-15);
    assert(profile->area({1,2,3})==profile->area({-1,-2,-3}));
    LocalWater field(1.5,{-9,-15,-9});
    b.body.velocity={0,0,2};
    auto legacy=b;auto oldField=field;
    const Vec old=dragImpulse(legacy.body,oldField,Step);
    const auto p=momentum(b,field);const double e=energy(b,field);
    const auto report=applyHumanFormResistance(b,field,*profile,1);
    assert(length(report.impulse-old)<1e-13);
    assert(length(momentum(b,field)-p)<1e-10);
    assert(std::abs(e-energy(b,field)-report.dissipatedJ)<1e-10);
    assert(report.dissipatedJ>0&&b.body.position==(Vec{0,-4,0}));
    RigidSwimBody streamlined;streamlined.body.position={0,-4,0};
    streamlined.body.velocity={0,0,2};
    streamlined.orientation={std::sqrt(.5),0,0,std::sqrt(.5)};
    LocalWater calm(1.5,{-9,-15,-9});
    const auto low=applyHumanFormResistance(streamlined,calm,*profile,1);
    assert(std::abs(low.projectedArea-head)<1e-12);
    assert(std::abs(length(low.impulse)/length(report.impulse)-head/forward)<1e-12);
    auto dry=streamlined;auto water=calm;
    assert(applyHumanFormResistance(dry,water,*profile,0).impulse==Vec{});
    assert(dry.body.velocity==streamlined.body.velocity&&water.velocity==calm.velocity);
    auto invalid=HumanDimensions{};invalid.stature=0;
    assert(!HumanResistanceProfile::from(invalid,b.body));
    // Common translation cannot create relative drag.
    for(auto& v:water.velocity)v={1,0,2};
    dry.body.velocity={1,0,2};
    assert(length(applyHumanFormResistance(dry,water,*profile,1).impulse)<1e-12);
    // Repeated high-speed and rotated passive encounters: never add energy
    // or reverse the pair's along-flow relative motion.
    double maxP=0,maxE=0;
    for(int i=0;i<1000;++i){
        RigidSwimBody trial;trial.body.position={0,-4,0};
        const double angle=.002*i;
        trial.orientation={std::sin(angle),0,0,std::cos(angle)};
        trial.body.velocity={.1*i,0,1.};
        LocalWater w(1.5,{-9,-15,-9});
        auto prior=momentum(trial,w);auto initial=energy(trial,w);
        auto initialV=trial.body.velocity;
        auto sample=w.sample(trial.body.position);assert(sample);
        const auto f=applyHumanFormResistance(trial,w,*profile,1);
        maxP=std::max(maxP,length(momentum(trial,w)-prior));
        maxE=std::max(maxE,energy(trial,w)-initial);
        auto after=w.sample(trial.body.position);assert(after);
        assert(dot(trial.body.velocity-after->velocity,initialV)>=-1e-8);
        assert(f.dissipatedJ>=0);
    }
    assert(maxP<1e-8&&maxE<1e-8);
    std::cout<<std::setprecision(12)<<"W6_FORM broadside_m2="<<forward<<" side_m2="<<side<<" headfirst_m2="<<head
             <<" broadside_impulse_Ns="<<length(report.impulse)<<" headfirst_impulse_Ns="<<length(low.impulse)
             <<" momentum_residual_Ns="<<maxP<<" positive_energy_error_J="<<maxE<<std::endl;
    std::cout<<"PASS human form geometry, legacy broadside parity, passive coupling, dry/current controls and 1000 rotated cases\n";
}

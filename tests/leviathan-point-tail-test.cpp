#include "../src/leviathan-point-tail.hpp"
#include <cassert>
#include <iostream>
#include <iomanip>
using namespace leviathan;
static Vec totalP(const PointTail& a,const LocalWater& w){
    return a.rigid.body.momentum()+w.momentum();
}
static Vec totalL(const PointTail& a,const LocalWater& w){
    return cross(a.rigid.body.position,a.rigid.body.momentum())+a.rigid.angularMomentum+angularMomentumWater(w);
}
static LocalWater pool(){return LocalWater(10.,{-60,-110,-60});}
int main(){
    std::cout<<std::setprecision(10);
    for(auto species:{ReefFish,Leviathan}){
        auto water=pool();
        PointTail animal(species,{0,-40,0});
        const auto p0=totalP(animal,water),l0=totalL(animal,water);
        const double e0=animal.rigid.energy()+water.kineticEnergy();
        double j=0,work=0,maxP=0,maxL=0,maxAngle=0,maxRate=0;
        for(int i=0;i<240;++i){
            auto r=animal.step(water,{1,.9});
            j+=r.impulse;work+=r.positiveWork;
            maxAngle=std::max(maxAngle,std::abs(r.angle));
            maxRate=std::max(maxRate,std::abs(r.rate));
            maxP=std::max(maxP,length(totalP(animal,water)-p0));
            maxL=std::max(maxL,length(totalL(animal,water)-l0));
            assert(animal.rigid.valid()&&r.sampled);
            assert(std::abs(length(r.offset)-species.tailLever)<1e-9*species.length);
            assert(r.positiveWork<=species.power*Step+1e-7);
        }
        assert(j>0 && work>0 && animal.rigid.body.position.z<0);
        assert(animal.rigid.angularMomentum.y>0);
        assert(maxAngle<=species.amplitude+1e-10 && maxRate<=species.maxJointRate+1e-9);
        assert(maxP<1e-7*std::max(1.,j));
        assert(maxL<1e-7*std::max(1.,j*species.tailLever));
        assert(animal.rigid.energy()+water.kineticEnergy()<=e0+work+1e-6*std::max(1.,work));
        const auto speed=length(animal.rigid.body.velocity),omega=animal.rigid.omega().y;
        // Idle from rest cannot inject propulsion; a uniform current can drag.
        auto still=pool();PointTail idle(species,{0,-40,0});
        for(int i=0;i<120;++i)assert(idle.step(still,{0,1}).impulse==0);
        assert(length(idle.rigid.body.velocity)<1e-10 && length(idle.rigid.angularMomentum)<1e-10);
        still.velocity.fill({.3,0,0});
        const auto before=totalP(idle,still);
        for(int i=0;i<120;++i)assert(idle.step(still,{0,1}).impulse==0);
        assert(idle.rigid.body.velocity.x>0);
        assert(length(totalP(idle,still)-before)<.001);
        // Reversing bias changes the sign of the applied angular impulse.
        auto reverse=pool();PointTail other(species,{0,-40,0});
        for(int i=0;i<240;++i)other.step(reverse,{1,-.9});
        assert(other.rigid.angularMomentum.y<0);
        // No new active propulsion during an actuator stop, even with a
        // nonzero tail angle returning toward neutral.
        for(int i=0;i<60;++i)assert(animal.step(water,{0,0}).impulse==0);
        std::cout<<"W8_SPECIES length_m="<<species.length<<" inertia_y="<<animal.rigid.inertia.y
                 <<" impulse_Ns="<<j<<" work_J="<<work<<" speed_mps="<<speed<<" yaw_rate_radps="<<omega
                 <<" p_residual_Ns="<<maxP<<" L_residual_Nms="<<maxL
                 <<" max_angle_rad="<<maxAngle<<" max_rate_radps="<<maxRate<<"\n";
    }
    // One shared domain. No direct force from the animal to the observer.
    // Identical initial conditions; only the source's effort differs.
    auto encounter=[](double effort){
        auto water=pool();
        PointTail giant(Leviathan,{0,-40,0}),reef(ReefFish,{0,-40,8});
        for(int i=0;i<120;++i){
            giant.step(water,{effort,0});
            reef.step(water,{0,0});
        }
        return length(reef.rigid.body.velocity);
    };
    const double off=encounter(0),on=encounter(1);
    assert(off<1e-10 && on>1e-6);
    std::cout<<"W8_SHARED_WATER passive_reef_source_off_mps="<<off<<" source_on_mps="<<on<<"\n";
    std::cout<<"PASS point-tail angular reaction, bounded work, passive current, shared water\n";
}

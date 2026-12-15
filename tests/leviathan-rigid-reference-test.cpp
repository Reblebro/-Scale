#include "../src/leviathan-swim3d.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace std::chrono_literals;
// Exact previous production rotation update, retained as reference only.
static void legacyAdvance(RigidSwimBody& b,double dt){
    const Vec w=b.omega();double speed=length(w),angle=speed*dt;
    if(speed>1e-12){
        Vec axis=w/speed;double s=std::sin(angle*.5);
        b.orientation=multiplyQ({axis.x*s,axis.y*s,axis.z*s,std::cos(angle*.5)},b.orientation);
    }
    b.body.position+=b.body.velocity*dt;
}
static double drift(int hz,bool legacy){
    RigidSwimBody b;b.inertia={1,2,4};b.angularMomentum={3,5,7};
    const auto initial=b.angularMomentum;
    const double e=b.energy();double worst=0;
    for(int i=0;i<hz*10;++i){
        if(legacy)legacyAdvance(b,1./hz);
        else assert(b.advance(1./hz));
        assert(b.valid()&&b.angularMomentum==initial);
        const auto q=b.orientation;
        assert(std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1)<1e-12);
        worst=std::max(worst,std::abs(b.energy()-e)/e);
    }
    return worst;
}
static double fall(int hz){
    RigidSwimBody b;LocalWater water;
    b.body.position={0,100,0};
    const double dt=1./hz;
    for(int i=0;i<hz*2;++i){hydrostatics(b.body,water,dt);assert(b.advance(dt));}
    assert(std::abs(b.body.velocity.y+2*Gravity)<1e-10);
    const double error=std::abs(b.body.position.y-(100-2*Gravity));
    assert(std::abs(error-Gravity*dt)<1e-9); // semi-implicit Euler, 2 s
    return error;
}
static RigidSwimBody replay(int hz){
    RigidSwimBody b;b.body.position={0,100,0};b.inertia={1,2,4};b.angularMomentum={3,5,7};
    OceanClock clock;std::uint64_t last=0;
    for(int i=1;i<=hz*2;++i){
        const auto next=std::uint64_t(i)*1'000'000'000/hz;
        clock.advance(std::chrono::nanoseconds(next-last),[&](auto,double dt){
            b.body.velocity+=Vec{2,-Gravity,0}*dt;
            assert(b.advance(dt));
        });
        last=next;
    }
    assert(clock.ticks()==240&&clock.discardedTicks()==0&&clock.fractionUnits()==0);
    return b;
}
int main(){
    const double old120=drift(120,true),new120=drift(120,false),new240=drift(240,false);
    // Adopted before running candidate: <0.1% torque-free energy error
    // over 10 s for this asymmetric inertia/initial angular momentum fixture.
    assert(old120>.1&&new120<.001&&new240<new120);
    const auto error120=fall(120),error240=fall(240);
    assert(std::abs(error120/error240-2)<1e-8);
    RigidSwimBody spin;spin.inertia={1,2,4};spin.angularMomentum={0,2,0};
    for(int i=0;i<120;++i)assert(spin.advance(Step));
    const auto v=scalevr::rotate(spin.orientation,{1,0,0});
    assert(length(v-Vec{std::cos(1.),0,-std::sin(1.)})<1e-10);
    auto a=replay(72),b=replay(90),c=replay(120);
    for(auto other:{a,b}){
        assert(other.body.position==c.body.position&&other.body.velocity==c.body.velocity);
        assert(other.orientation.x==c.orientation.x&&other.orientation.y==c.orientation.y&&
            other.orientation.z==c.orientation.z&&other.orientation.w==c.orientation.w);
    }
    RigidSwimBody invalid;
    const auto initial=invalid.body.position;
    invalid.inertia.x=0;assert(!invalid.advance(Step)&&invalid.body.position==initial);
    invalid.inertia.x=1;assert(!invalid.advance(2*Step)&&invalid.body.position==initial);
    invalid.orientation={0,0,0,0};assert(!invalid.advance(Step)&&invalid.body.position==initial);
    RigidSwimBody impulse;LocalWater fluid;
    const auto p0=impulse.body.momentum()+fluid.momentum();
    const auto l0=impulse.angularMomentum+cross(impulse.body.position,impulse.body.momentum())+angularMomentumWater(fluid);
    const auto r=pointImpulse(impulse,fluid,{.4,.2,0},{0,0,-1},1000,3);
    const auto p1=impulse.body.momentum()+fluid.momentum();
    const auto l1=impulse.angularMomentum+cross(impulse.body.position,impulse.body.momentum())+angularMomentumWater(fluid);
    assert(r.impulse>0&&r.work<=3+1e-8&&length(p1-p0)<1e-8&&length(l1-l0)<1e-7);
    std::cout<<std::setprecision(12)<<"Torque-free max relative energy drift legacy120="<<old120<<" midpoint120="<<new120<<" midpoint240="<<new240<<"\n";
    std::cout<<"Free fall absolute position error (m) 120Hz="<<error120<<" 240Hz="<<error240<<"\n";
    std::cout<<"Point impulse P residual (N s)="<<length(p1-p0)<<" L residual (N m s)="<<length(l1-l0)<<"\n";
    std::cout<<"PASS actual body rotation, principal spin, fixed-step fall, paired point impulse, invalid pose refusal, identical body replay 72/90/120Hz\n";
}

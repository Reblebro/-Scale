#include "../src/leviathan-quest-swim.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static std::optional<double> noFloor(Vec){return {};}
static TrackedPalms hands(double z,Vec normal={0,0,1}){
    return {TrackedPalm{{-.30,.25,z},normal,{-.30,.25,z}},
            TrackedPalm{{.30,.25,z},normal,{.30,.25,z}}};
}
struct Result {Vec position,velocity;unsigned ticks;double maxWork;};
static Result replay(const WaterArea& area,int hz,bool pulse,Vec normal={0,0,1}){
    TrackedSwimmer swimmer;
    Vec initial{0,area.surface-1.1,-6},p=initial;
    double maxWork=0;
    for(int i=0;i<=hz;++i){
        // Equal positions at every 120Hz tick boundary. At 240Hz the
        // measured displacement occurs in the FIRST half of each tick,
        // followed by a stationary half. The 120Hz reduced-order model
        // must account for that first half rather than discard it.
        const double t=pulse?double((i+1)/2)/120.:double(i)/hz;
        p+=swimmer.frame(area,p,{},hands(-.35+.60*t,normal),
            std::int64_t(i)*1000000000/hz,true,noFloor);
        maxWork=std::max(maxWork,swimmer.work);
    }
    return {p-initial,swimmer.swimmer.rigid.body.velocity,swimmer.ticks,maxWork};
}
int main(int argc,char**){
    scalevr::LabWorld world(true);WaterArea area(world);
    const auto ref=replay(area,120,false);
    const auto pulse=replay(area,240,true);
    const double positionError=length(ref.position-pulse.position);
    const double velocityError=length(ref.velocity-pulse.velocity);
    std::cout<<std::setprecision(12)<<"TRACKED_TICK reference_z_m="<<ref.position.z
             <<" pulse_z_m="<<pulse.position.z<<" position_error_m="<<positionError
             <<" velocity_error_mps="<<velocityError<<" ticks="<<ref.ticks<<"/"<<pulse.ticks
             <<" max_work_j="<<pulse.maxWork<<std::endl;
    if(ref.ticks!=120||pulse.ticks!=120||ref.position.z>=-.001)return 3;
    if(positionError>.0001||velocityError>.0001)return 2;
    if(argc>1)return 0; // baseline comparison stops after the discriminating witness
    assert(pulse.maxWork<=Swim3D::Power*Step+1e-10);
    const auto feather=replay(area,240,true,{1,0,0});
    assert(feather.position.z<0&&std::abs(feather.position.z)<std::abs(pulse.position.z));
    // An incomplete tick must not contribute a stroke after suspension.
    TrackedSwimmer s;Vec p{0,area.surface-1.1,-6};
    assert(length(s.frame(area,p,{},hands(-.3),0,true,noFloor))==0);
    assert(length(s.frame(area,p,{},hands(-.295),4166667,true,noFloor))==0);
    assert(s.ticks==0);
    s.suspend();
    assert(length(s.frame(area,p,{},hands(-.295),8333333,true,noFloor))==0);
    const Vec delta=s.frame(area,p,{},hands(-.295),16666667,true,noFloor);
    assert(s.ticks==1&&s.work==0&&length(delta)<1e-9);
    // A lost hand while a tick is pending must reset the same history.
    auto lost=hands(-.29);lost[0].reset();
    s.frame(area,p,{},hands(-.29),20833333,true,noFloor);
    assert(length(s.frame(area,p,{},lost,25000000,true,noFloor))==0);
    assert(length(s.frame(area,p,{},hands(-.29),29166667,true,noFloor))==0);
    assert(length(s.frame(area,p,{},hands(-.29),37500001,true,noFloor))<1e-9);
    assert(s.ticks==2&&s.work==0);
    assert(s.clock.ticks()==s.ticks);
    assert(s.clock.fractionUnits()<OceanClock::UnitsPerTick);
    std::cout<<"PASS tracked partial-tick displacement, directional resistance, work bound, suspension and lost-hand reseed\n";
}

#pragma once
#include "math.hpp"
#include <stdexcept>
#include <vector>
#include <limits>

namespace leviathan {
// SI units. Reduced-order local fluid coupling, not a full Navier-Stokes solver.
// No renderer dependency. The outer ocean supplies boundary conditions later.
inline constexpr double Gravity=9.81, SeaDensity=1025., Step=1./120.;
inline bool finite(Vec v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
inline double pressure(double depth,double density=SeaDensity){
    if(!std::isfinite(depth)||!std::isfinite(density)||density<=0)throw std::invalid_argument("pressure input");
    return 101325.+density*Gravity*std::max(0.,depth);
}
struct LocalWater {
    static constexpr int Side=12;
    static constexpr int Count=Side*Side*Side;
    double cellSize,density,cellMass;
    Vec origin;
    std::array<Vec,Count> velocity{};
    struct Sample {std::array<int,8> id{};std::array<double,8> weight{};Vec velocity{};double inverseMass{};};
    explicit LocalWater(double cell=2.,Vec min={-12,-24,-12},double rho=SeaDensity)
        :cellSize(cell),density(rho),cellMass(rho*cell*cell*cell),origin(min){
        if(!std::isfinite(cell)||cell<=0||!finite(min)||!std::isfinite(rho)||rho<=0||!std::isfinite(cellMass)||cellMass<=0)
            throw std::invalid_argument("water patch");
    }
    static int index(int x,int y,int z){return (z*Side+y)*Side+x;}
    std::optional<Sample> sample(Vec p)const{
        if(!finite(p))return {};
        Vec q=(p-origin)/cellSize-Vec{.5,.5,.5};
        int lo[3];double f[3];
        for(int i=0;i<3;++i){
            // Cells own their half-cell collars up to the real patch boundary.
            // Extend boundary-center velocity through that collar, never
            // extrapolate it or deposit momentum outside the water patch.
            if(!std::isfinite(q[i])||q[i]<-.5||q[i]>Side-.5)return {};
            const double centered=std::clamp(q[i],0.,double(Side-1));
            lo[i]=std::min(int(std::floor(centered)),Side-2);f[i]=centered-lo[i];
        }
        Sample s;
        for(int i=0;i<8;++i){
            const int x=i&1,y=(i>>1)&1,z=(i>>2)&1;
            s.id[i]=index(lo[0]+x,lo[1]+y,lo[2]+z);
            double w=(x?f[0]:1-f[0])*(y?f[1]:1-f[1])*(z?f[2]:1-f[2]);
            s.weight[i]=w;s.velocity+=velocity[s.id[i]]*w;s.inverseMass+=w*w/cellMass;
        }
        return s;
    }
    void impulse(const Sample& s,Vec impulse){
        for(int i=0;i<8;++i)velocity[s.id[i]]+=impulse*(s.weight[i]/cellMass);
    }
    Vec momentum()const{Vec p{};for(auto v:velocity)p+=v*cellMass;return p;}
    double kineticEnergy()const{double e=0;for(auto v:velocity)e+=.5*cellMass*dot(v,v);return e;}
    // Conservative pairwise momentum spreading. Closed patch, no advection,
    // free-surface waves or incompressibility pressure projection yet.
    void diffuse(double fraction){
        if(!std::isfinite(fraction)||fraction<=0)return;
        fraction=std::min(fraction,1./6.);
        auto old=velocity;
        auto exchange=[&](int a,int b){
            Vec delta=(old[b]-old[a])*fraction;velocity[a]+=delta;velocity[b]+=delta*(-1.);
        };
        for(int z=0;z<Side;++z)for(int y=0;y<Side;++y)for(int x=0;x<Side;++x){
            int a=index(x,y,z);
            if(x+1<Side)exchange(a,index(x+1,y,z));
            if(y+1<Side)exchange(a,index(x,y+1,z));
            if(z+1<Side)exchange(a,index(x,y,z+1));
        }
    }
};
struct Body {
    double mass=1025.,volume=1.,area=1.,drag=.7;
    Vec position{0,-12,0},velocity{};
    bool valid()const{
        return finite(position)&&finite(velocity)&&std::isfinite(mass)&&mass>0&&std::isfinite(volume)&&volume>0&&
            std::isfinite(area)&&area>=0&&std::isfinite(drag)&&drag>=0;
    }
    // Spherical displacement proxy; actual hulls need measured sectional volumes.
    struct Immersion {double fraction;Vec center;};
    double radius()const{return std::cbrt(volume)*std::cbrt(3./(4.*Pi));}
    Immersion immersion(double surface=0)const{
        const double r=radius();
        if(!std::isfinite(r)||r<=0||!std::isfinite(surface)||!finite(position))return {0.,position};
        const double t=std::clamp((surface-position.y)/r+1.,0.,2.);
        if(t<=0.)return {0.,position};
        if(t>=2.)return {1.,position};
        // First moment of the immersed spherical cap, measured from its base.
        // Use the wetted centroid for sampling the current instead of a center
        // that may be above the surface even while part of the hull is wet.
        const double offset=r*(t*(8.-3.*t)/(4.*(3.-t))-1.);
        return {t*t*(3.-t)/4.,position+Vec{0.,offset,0.}};
    }
    double submerged(double surface=0)const{return immersion(surface).fraction;}
    Vec momentum()const{return velocity*mass;}
    double energy()const{return .5*mass*dot(velocity,velocity);}
};
inline void exchangeImpulse(Body& body,LocalWater& water,const LocalWater::Sample& sample,Vec impulse){
    body.velocity+=impulse/body.mass;water.impulse(sample,impulse*(-1));
}
inline Vec dragImpulse(Body& body,LocalWater& water,double dt){
    if(!body.valid()||!std::isfinite(dt)||dt<=0||dt>Step)return {};
    const auto wet=body.immersion();if(wet.fraction<=0.)return {};
    auto s=water.sample(wet.center);if(!s)return {};
    Vec relative=body.velocity-s->velocity;
    double speed=length(relative);if(speed<1e-10||!std::isfinite(speed))return {};
    double inverse=1./body.mass+s->inverseMass;
    // Limit the impulse at velocity equilibrium; drag cannot reverse relative
    // motion or add kinetic energy to a closed pair.
    double amount=std::min(.5*water.density*body.drag*body.area*wet.fraction*speed*speed*dt,speed/inverse);
    Vec impulse=relative*(-amount/speed);
    exchangeImpulse(body,water,*s,impulse);return impulse;
}
inline double poweredImpulse(Body& body,LocalWater& water,Vec at,Vec direction,double requested,double joules){
    if(!body.valid()||!finite(direction)||!std::isfinite(requested)||requested<=0||!std::isfinite(joules)||joules<=0)return 0.;
    auto s=water.sample(at);if(!s)return 0.;
    Vec n=unit(direction);if(length(n)<.5)return 0.;
    // Exact change in combined body + sampled water kinetic energy:
    // dE = j*v_relative + .5*j^2*(1/m_body + sum(w_i^2/m_cell)).
    // Bound powered motion by work budget even in a strong opposing current.
    double inverse=1./body.mass+s->inverseMass,relative=dot(body.velocity-s->velocity,n);
    double disc=std::hypot(relative,std::sqrt(2*inverse*joules));
    double maxJ=relative>=0?2*joules/(disc+relative):(disc-relative)/inverse;
    double j=std::min(requested,maxJ);
    if(!std::isfinite(j)||j<=0)return 0.;
    exchangeImpulse(body,water,*s,n*j);return j;
}
inline void hydrostatics(Body& b,const LocalWater& water,double dt){
    b.velocity.y+=Gravity*(water.density*b.volume*b.submerged()/b.mass-1.)*dt;
}
struct Species {
    double length,mass,volume,area,drag,tailArea,tailLever,amplitude,frequency,maxJointRate,maxYawRate,power,thrustCoefficient;
};
inline constexpr Species ReefFish{.8,8.,8./SeaDensity,.06,.42,.025,.27,.43,2.1,6.,1.8,24.,.65};
inline constexpr Species Leviathan{40.,180000.,180000./SeaDensity,31.,.55,14.,10.,.38,.23,.7,.12,180000.,.70};
struct SwimCommand {double effort=0,desiredYaw=0;};
struct Swimmer {
    Species species;
    Body body;
    double yaw=0,phase=0,tailAngle=0,lastTailRate=0;
    explicit Swimmer(Species s,Vec p={0,-12,0}):species(s),body{s.mass,s.volume,s.area,s.drag,p,{}}{
        const double values[]={s.length,s.tailArea,s.tailLever,s.amplitude,s.frequency,s.maxJointRate,s.maxYawRate,s.power,s.thrustCoefficient};
        for(double v:values)if(!std::isfinite(v)||v<0)throw std::invalid_argument("species");
        if(!body.valid()||s.length<=0)throw std::invalid_argument("body");
    }
    Vec forward()const{return {std::sin(yaw),0,-std::cos(yaw)};}
    double step(LocalWater& water,SwimCommand command,double dt=Step){
        if(!body.valid()||!std::isfinite(command.effort)||!std::isfinite(command.desiredYaw)||!std::isfinite(dt)||dt<=0||dt>Step)return 0.;
        const double effort=std::clamp(command.effort,0.,1.);
        // Bounded heading actuator, not a torque-resolved multi-body skeleton.
        double delta=std::remainder(command.desiredYaw-yaw,2*Pi);
        double authority=std::clamp(length(body.velocity)/std::max(.2,species.length*.1)+effort,0.,1.);
        yaw=std::remainder(yaw+std::clamp(delta,-species.maxYawRate*authority*dt,species.maxYawRate*authority*dt),2*Pi);
        phase=std::remainder(phase+2*Pi*species.frequency*effort*dt,2*Pi);
        double target=species.amplitude*effort*std::sin(phase);
        double change=std::clamp(target-tailAngle,-species.maxJointRate*dt,species.maxJointRate*dt);
        tailAngle+=change;lastTailRate=change/dt;
        const auto wet=body.immersion();
        Vec f=forward(),tail=wet.center-f*species.tailLever;
        // Reduced-order fin thrust: lateral swept speed produces axial force.
        // This is a calibrated coefficient model, not resolved fin lift/wake.
        double speed=species.tailLever*lastTailRate;
        double force=.5*water.density*species.tailArea*species.thrustCoefficient*speed*speed*wet.fraction;
        double impulse=poweredImpulse(body,water,tail,f,force*dt,species.power*effort*dt);
        dragImpulse(body,water,dt);hydrostatics(body,water,dt);
        body.position+=body.velocity*dt;
        return impulse;
    }
};
struct Vehicle {
    Body body{2200.,2200./SeaDensity,3.2,.8,{0,-12,0},{}};
    double maxThrust=4500.,power=18000.;
    double step(LocalWater& water,Vec direction,double throttle,double dt=Step){
        if(!body.valid()||!finite(direction)||!std::isfinite(throttle)||!std::isfinite(dt)||dt<=0||dt>Step)return 0.;
        throttle=std::clamp(throttle,-1.,1.);
        const auto wet=body.immersion();
        double j=poweredImpulse(body,water,wet.center,direction*(throttle<0?-1.:1.),maxThrust*std::abs(throttle)*dt*wet.fraction,power*std::abs(throttle)*dt);
        dragImpulse(body,water,dt);hydrostatics(body,water,dt);body.position+=body.velocity*dt;return j;
    }
};
}

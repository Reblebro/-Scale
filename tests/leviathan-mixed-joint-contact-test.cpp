#include "../src/leviathan-joint.hpp"
#include "../src/leviathan-contact-impulse.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;

static RigidSwimBody segment(double m,Vec pos,Vec v={}){
    RigidSwimBody b;
    b.body.mass=m;b.body.position=pos;b.body.velocity=v;
    b.body.volume=4.*Pi*.5*.5*.5/3.;
    b.inertia={.1*m,.1*m,.1*m}; // uniform sphere proxy
    return b;
}
static const JointAnchor pin{{.5,0,0},{-.5,0,0},.2,.25,100};

static double collision(unsigned sweeps){
    // Two joined spheres hit a third at exact contact. All impulses are
    // internal. Inelastic analytic final velocity = total P / total mass.
    auto a=segment(2,{-1.5,0,0},{2,0,0});
    auto b=segment(1,{-.5,0,0},{2,0,0});
    auto c=segment(3,{.5,0,0});
    const Vec p0=jointMomentum(a,b)+c.body.momentum();
    const Vec l0=jointAngularMomentum(a,b)+c.angularMomentum+cross(c.body.position,c.body.momentum());
    double e0=a.energy()+b.energy()+c.energy();
    const ContactPoint contact{{0,0,0},{1,0,0},0,0,0};
    double j=0;
    for(unsigned i=0;i<sweeps;++i){
        auto link=solveAnchor(a,b,pin,Step,1);
        auto hit=solveContact(b,&c,contact);
        assert(link.accepted&&hit.accepted);
        assert(link.kineticChange<=1e-9&&hit.kineticChange<=1e-9);
        j+=hit.normalImpulse;
    }
    const double residual=std::abs(a.body.velocity.x-b.body.velocity.x);
    const double pe=length(jointMomentum(a,b)+c.body.momentum()-p0);
    const double le=length(jointAngularMomentum(a,b)+c.angularMomentum+cross(c.body.position,c.body.momentum())-l0);
    const double e=a.energy()+b.energy()+c.energy();
    std::cout<<"impact sweeps="<<sweeps<<" residual_m_s="<<residual<<" contact_impulse_N_s="<<j
             <<" P_residual="<<pe<<" L_residual="<<le<<" energy_J="<<e<<'\n';
    assert(pe<1e-10&&le<1e-10&&e<=e0+1e-9);
    if(sweeps==32){
        assert(std::abs(a.body.velocity.x-1)<1e-8);
        assert(std::abs(b.body.velocity.x-1)<1e-8);
        assert(std::abs(c.body.velocity.x-1)<1e-8);
        assert(std::abs(e-3)<1e-8);
        assert(std::abs(j-3)<1e-8);
    }
    // Advance exactly once after all impulses, never inside a constraint.
    assert(a.advance(Step)&&b.advance(Step)&&c.advance(Step));
    return residual;
}

struct Outcome {
    Vec a{},b{},wallReaction{};
    double gap{},penetration{},residual{},linear{},angular{},correctionWork{},contactLoss{},fluidImpulse{};
    unsigned ticks{},contacts{};
};
static Outcome wall(unsigned rate,double current){
    LocalWater water;
    water.velocity.fill({current,0,0});
    auto a=segment(2,{-1.5,-12,0}),b=segment(1,{-.5,-12,0});
    const Vec p0=jointMomentum(a,b)+water.momentum();
    const Vec l0=jointAngularMomentum(a,b)+angularMomentumWater(water);
    Vec wallL{};
    Outcome out;
    OceanClock clock;
    const auto start=std::chrono::steady_clock::now();
    // Fixture: fixed wall at x=0, planar sphere contact, horizontal only.
    // No gravity or fluid transport: isolate paired point loading and wall
    // reaction. The 1e-10 m contact skin only absorbs roundoff.
    for(unsigned frame=1;frame<=rate*2;++frame){
        const auto t=std::int64_t(frame)*1000000000/rate;
        const auto prev=std::int64_t(frame-1)*1000000000/rate;
        clock.advance(std::chrono::nanoseconds(t-prev),[&](std::uint64_t,double dt){
            const auto sample=water.sample(a.body.position);
            assert(sample);
            Vec rel=sample->velocity-a.body.velocity;
            const double speed=length(rel);
            const auto load=pointImpulse(a,water,{},unit(rel),.5*water.density*.025*speed*speed*dt,0.);
            out.fluidImpulse+=load.impulse;
            const double separation=-(b.body.position.x+.5);
            const Vec point={0,b.body.position.y,b.body.position.z};
            for(unsigned sweep=0;sweep<24;++sweep){
                const auto link=solveAnchor(a,b,pin,dt,1);
                assert(link.accepted);
                out.gap=std::max(out.gap,link.separation);
                out.correctionWork+=std::max(0.,link.kineticChange);
                const ContactPoint cp{point,{1,0,0},separation-1e-10,0,0};
                const auto hit=solveContact(b,nullptr,cp);
                assert(hit.accepted&&hit.kineticChange<=1e-10);
                out.wallReaction+=hit.anchorReaction;
                wallL+=cross(point,hit.anchorReaction);
                out.contactLoss-=hit.kineticChange;
                if(hit.normalImpulse>0)++out.contacts;
            }
            out.residual=std::max(out.residual,length(a.body.velocity-b.body.velocity));
            assert(a.advance(dt)&&b.advance(dt));
            out.penetration=std::max(out.penetration,std::max(0.,b.body.position.x+.5));
            ++out.ticks;
        });
    }
    out.a=a.body.position;out.b=b.body.position;
    out.linear=length(jointMomentum(a,b)+water.momentum()+out.wallReaction-p0);
    out.angular=length(jointAngularMomentum(a,b)+angularMomentumWater(water)+wallL-l0);
    const double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/out.ticks;
    std::cout<<"wall rate="<<rate<<" current="<<current<<" ticks="<<out.ticks<<" contact_rows="<<out.contacts
             <<" fluid_impulse="<<out.fluidImpulse<<" wall_reaction="<<out.wallReaction.x<<" gap_m="<<out.gap
             <<" penetration_m="<<out.penetration<<" residual_m_s="<<out.residual<<" P_residual="<<out.linear
             <<" L_residual="<<out.angular<<" positive_joint_work_J="<<out.correctionWork
             <<" contact_dissipation_J="<<out.contactLoss<<" mean_host_us_tick="<<us<<'\n';
    assert(clock.ticks()==240&&out.ticks==240&&clock.discardedTicks()==0&&clock.fractionUnits()==0);
    assert(out.gap<1e-5&&out.penetration<1e-8&&out.residual<1e-5);
    assert(out.linear<1e-5&&out.angular<1e-4&&out.correctionWork<1e-5);
    if(current>0){
        assert(out.fluidImpulse>1&&out.wallReaction.x>1&&out.contacts>0);
        assert(std::abs(out.fluidImpulse-out.wallReaction.x)<1e-4);
    }else assert(out.fluidImpulse==0&&out.contacts==0&&length(out.wallReaction)==0);
    return out;
}
// Instantaneous oblique impact against a plane. Friction acts at the
// physical sphere surface and can spin the child. The parent receives only
// the existing joint impulses. No integration or pose correction during rows.
static double obliqueImpact(double friction){
    auto a=segment(2,{-1.5,0,0},{2,1,0});
    auto b=segment(1,{-.5,0,0},{2,1,0});
    const Vec p0=jointMomentum(a,b),l0=jointAngularMomentum(a,b);
    const double e0=a.energy()+b.energy();
    const Vec point{0,0,0},normal{1,0,0};
    Vec reaction{};
    double normalTotal=0,tangentTotal=0;
    for(int i=0;i<64;++i){
        const auto link=solveAnchor(a,b,pin,Step,1);
        const auto align=solveHingeAlignment(a,b,HingeAlignment{},Step,1);
        const auto stop=solveHingeStop(a,b,HingeStop{});
        const auto hit=solveContact(b,nullptr,ContactPoint{point,normal,0,friction,0});
        assert(link.accepted&&align.accepted&&stop.accepted&&hit.accepted);
        assert(link.kineticChange<=1e-10&&align.kineticChange<=1e-10&&
               stop.kineticChange<=1e-10&&hit.kineticChange<=1e-10);
        reaction+=hit.anchorReaction;
        normalTotal+=hit.normalImpulse;tangentTotal+=length(hit.tangentImpulse);
    }
    Vec va=a.pointVelocity({.5,0,0}),vb=b.pointVelocity({-.5,0,0});
    const Vec contactV=b.pointVelocity(point-b.body.position);
    const double pe=length(jointMomentum(a,b)+reaction-p0);
    const double le=length(jointAngularMomentum(a,b)+cross(point,reaction)-l0);
    const double e=a.energy()+b.energy(),residual=length(vb-va);
    std::cout<<"oblique mu="<<friction<<" normal_impulse_Ns="<<normalTotal
             <<" tangent_impulse_Ns="<<tangentTotal<<" contact_normal_m_s="<<contactV.x
             <<" contact_slip_m_s="<<contactV.y<<" child_spin_rad_s="<<b.omega().z
             <<" joint_residual_m_s="<<residual<<" P_error="<<pe<<" L_error="<<le
             <<" energy_J="<<e<<'\n';
    assert(pe<1e-10&&le<1e-10&&e<=e0+1e-10);
    assert(residual<1e-8&&std::abs(contactV.x)<1e-8&&std::abs(normalTotal-6)<1e-8);
    assert(tangentTotal<=friction*normalTotal+1e-10);
    if(friction==0){
        assert(std::abs(contactV.y-1)<1e-9&&std::abs(b.omega().z)<1e-9);
    }else{
        assert(std::abs(contactV.y)<1e-7&&std::abs(b.omega().z)>.1&&tangentTotal>0);
    }
    assert(a.advance(Step)&&b.advance(Step));
    return e;
}

int main(){
    std::cout<<std::setprecision(12);
    const double smooth=obliqueImpact(0),rough=obliqueImpact(.5);
    assert(rough<smooth);
    const double one=collision(1),many=collision(32);
    assert(one>1&&many<1e-8);
    const auto off=wall(72,0),a=wall(72,1.5),b=wall(90,1.5),c=wall(120,1.5);
    assert(off.a==Vec(-1.5,-12,0)&&off.b==Vec(-.5,-12,0));
    assert(a.a==b.a&&b.a==c.a&&a.b==b.b&&b.b==c.b);
    assert(a.wallReaction==b.wallReaction&&b.wallReaction==c.wallReaction);
    std::cout<<"PASS mixed contact/joint/fluid, 72/90/120 identical, external wall accounted\n";
}

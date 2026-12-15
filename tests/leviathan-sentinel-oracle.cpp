// Independent reference suite. No renderer or production changes.
#include "../src/leviathan-flow.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <string_view>
using namespace leviathan;
namespace {
unsigned checks=0;
void check(bool ok,const char* reason){
    ++checks;
    if(!ok)throw std::runtime_error(reason);
}
void near(double got,double want,double tolerance,const char* why){
    if(!std::isfinite(got)||std::abs(got-want)>tolerance){
        std::cerr<<why<<": measured="<<got<<" reference="<<want<<" tolerance="<<tolerance<<"\n";
        check(false,why);
    }
    ++checks;
}
double potential(int x,int y,int z){
    const double k=2*Pi/LocalWater::Side;
    return .3*std::sin(k*x)+.17*std::cos(k*(2*y+z))+.11*std::sin(k*(x+3*z));
}
Vec solenoidal(int x,int y,int z){
    const double k=2*Pi/LocalWater::Side;
    // Each component is independent of its own axis; backward divergence is zero.
    return {.4+.21*std::sin(k*y),-.1+.13*std::cos(k*z),.2+.19*std::sin(k*x)};
}
void manufactured(LocalWater& water,WaterFlow::Field& reference){
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x){
        int i=LocalWater::index(x,y,z);
        double p=potential(x,y,z);
        reference[i]=solenoidal(x,y,z);
        water.velocity[i]=reference[i]+Vec{potential(x+1,y,z)-p,potential(x,y+1,z)-p,potential(x,y,z+1)-p};
    }
}
void projectionOracle(){
    for(double cell:{.25,2.,8.}){
        LocalWater water(cell);WaterFlow::Field reference{};
        manufactured(water,reference);
        const Vec p=water.momentum();
        const double before=water.kineticEnergy();
        WaterFlow flow;
        const auto r=flow.project(water,128,1e-8);
        check(r.accepted,"manufactured field projection rejected");
        double err=0;
        for(int i=0;i<LocalWater::Count;++i)err=std::max(err,length(water.velocity[i]-reference[i]));
        // Predetermined 1e-6 m/s bound for the discrete reference field.
        near(err,0,1e-6,"projected velocity vs exact discrete Helmholtz decomposition");
        near(r.after,0,1.01e-8,"accepted divergence s^-1");
        near(length(water.momentum()-p),0,1e-6+1e-12*length(p),"periodic momentum N s");
        check(water.kineticEnergy()<=before,"projection added kinetic energy");
        std::cout<<"PROJECTION cell_m="<<cell<<" max_velocity_error_m_s="<<err
                 <<" divergence_before_s_inv="<<r.before<<" divergence_after_s_inv="<<r.after
                 <<" iterations="<<r.iterations<<" momentum_error_Ns="<<length(water.momentum()-p)<<"\n";
    }
}
void buoyancyOracle(){
    LocalWater water;
    Body b;b.volume=4*Pi/3;b.mass=SeaDensity*b.volume;
    near(b.radius(),1,1e-12,"unit sphere radius");
    for(auto [y,f]:std::array<std::pair<double,double>,5>{{{-1,1},{-.5,27./32},{0,.5},{.5,5./32},{1,0}}}){
        b.position.y=y;
        near(b.submerged(),f,1e-12,"spherical cap submerged volume fraction");
        for(double ratio:{.5,1.,2.}){
            b.mass=ratio*SeaDensity*b.volume;b.velocity={};
            hydrostatics(b,water,Step);
            near(b.velocity.y,9.81*(f/ratio-1)/120.,1e-12,"Archimedes vertical delta-v");
        }
    }
    near(pressure(37,1000),101325+1000*9.81*37,1e-8,"hydrostatic pressure Pa");
}
void dragOracle(){
    std::mt19937 rng(0x53454e54);
    // Portable seeded mapping (no implementation-defined distribution).
    auto u=[&]{return double(rng())/double(rng.max());};
    double maxImpulse=0,maxMomentum=0,maxBoost=0;
    for(int trial=0;trial<64;++trial){
        LocalWater water,boosted;
        Body a;a.mass=20+2000*u();a.area=.1+4*u();a.drag=.1+u();
        a.position={0,-12,0};a.velocity={.1+10*u(),-3+6*u(),-3+6*u()};
        const Vec boost{-2+4*u(),-2+4*u(),-2+4*u()};
        boosted.velocity.fill(boost);
        Body b=a;b.velocity+=boost;
        const auto v=a.velocity;
        const double speed=length(v);
        // At patch midpoint, 8 equal weights. Effective sample inverse mass = 1/(8*m_cell).
        const double inverse=1/a.mass+1/(8*water.cellMass);
        const double expected=std::min(.5*SeaDensity*a.drag*a.area*speed*speed*Step,speed/inverse);
        const double e=a.energy()+water.kineticEnergy();
        const auto p=a.momentum()+water.momentum();
        const Vec j=dragImpulse(a,water,Step);
        const Vec jb=dragImpulse(b,boosted,Step);
        maxImpulse=std::max(maxImpulse,length(j-v*(-expected/speed)));
        maxBoost=std::max(maxBoost,length(j-jb));
        maxMomentum=std::max(maxMomentum,length(a.momentum()+water.momentum()-p));
        near(length(j-v*(-expected/speed)),0,1e-9,"quadratic drag analytic impulse");
        near(length(j-jb),0,1e-9,"Galilean invariance of drag");
        near(length(a.momentum()+water.momentum()-p),0,1e-8,"closed linear momentum");
        check(a.energy()+water.kineticEnergy()<=e+1e-9,"passive drag energy increased");
    }
    std::cout<<"DRAG cases=64 max_impulse_error_Ns="<<maxImpulse
             <<" max_momentum_error_Ns="<<maxMomentum<<" max_boost_error_Ns="<<maxBoost<<"\n";
}
bool capWitness(){
    LocalWater water;WaterFlow::Field reference{};manufactured(water,reference);
    WaterFlow flow;const auto r=flow.project(water,1,1e-8);
    std::cout<<"CAP iterations="<<r.iterations<<" accepted="<<r.accepted
             <<" divergence_before_s_inv="<<r.before<<" divergence_after_s_inv="<<r.after
             <<" requested_s_inv=1e-8\n";
    // Acceptance of a non-converged projection is a distinct limitation,
    // not a failure of the fully converged manufactured reference test.
    return !r.accepted||r.after<=1.01e-8;
}
void timing(){
    using Clock=std::chrono::steady_clock;
    std::vector<double> ns;
    double maxResidual=0;
    for(int repeat=0;repeat<3;++repeat){
        LocalWater water;WaterFlow::Field reference{};manufactured(water,reference);
        WaterFlow flow;
        check(flow.project(water,128,1e-8).accepted,"benchmark setup");
        for(int tick=0;tick<40;++tick){
            auto start=Clock::now();
            const bool accepted=flow.step(water);
            auto end=Clock::now();
            check(accepted,"timed flow step rejected");
            ns.push_back(std::chrono::duration<double,std::nano>(end-start).count());
            maxResidual=std::max(maxResidual,WaterFlow::rms(WaterFlow::divergence(water.velocity))/water.cellSize);
        }
    }
    auto raw=ns;std::sort(ns.begin(),ns.end());
    auto quantile=[&](double p){return ns[static_cast<size_t>(std::ceil(p*ns.size()))-1]/1e6;};
    std::cout<<"FLOW_BENCH samples="<<ns.size()<<" repeats=3 steps_per_repeat=40"
             <<" cells="<<LocalWater::Count<<" simulated_seconds_per_repeat="<<40*Step
             <<" p50_ms="<<quantile(.50)<<" p95_ms="<<quantile(.95)<<" p99_ms="<<quantile(.99)
             <<" max_divergence_s_inv="<<maxResidual<<"\nRAW_STEP_NS";
    for(double v:raw)std::cout<<" "<<v;
    std::cout<<"\n";
}
}
int main(int argc,char** argv){
    try{
        std::cout<<std::setprecision(12);
        const bool strict=argc==2&&std::string_view(argv[1])=="--strict-pressure-cap";
        if(strict){
            if(!capWitness()){
                std::cerr<<"INCOMPLETE: accepted pressure projection exceeded requested residual under iteration cap\n";
                return 2;
            }
            return 0;
        }
        projectionOracle();buoyancyOracle();dragOracle();capWitness();timing();
        std::cout<<"PASS independent reference checks="<<checks<<" (cap convergence separately gated)\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}

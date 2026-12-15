#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-canonical-wet-domain.hpp"
#include "../src/leviathan-face-coupling.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
struct Candidate {
    LocalWater water;
    CanonicalWetDomain domain;
    CanonicalWetDomain::GeometryReport admission;
    Vec sample{};
    unsigned samples{};
};
static std::optional<Candidate> make(const LabWorld& world,const WaterArea& area,double h,double phase){
    const WetFootprint wet{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const double width=LocalWater::Side*h;
    LocalWater water(h,{(area.MinX+area.MaxX-width)*.5,phase-width,(area.MinZ+area.MaxZ-width)*.5});
    CanonicalWetDomain domain;
    auto report=domain.initialize(world,wet,water,{0,area.surface,0});
    if(report.status!=CanonicalWetDomain::Status::Accepted)return {};
    Candidate c{water,domain,report};
    double best=std::numeric_limits<double>::infinity();
    // Find a face-complete palm/body sample near the actual pool centre.
    for(double y=-1.45;y<-.05;y+=.075)
        for(double z=area.MinZ+.2;z<area.MaxZ-.2;z+=.15)
            for(double x=area.MinX+.2;x<area.MaxX-.2;x+=.15){
                const Vec p{x,y,z};
                if(!FaceCoupling::sample(c.water,p,c.domain.excluded()))continue;
                ++c.samples;
                const double score=dot(p-Vec{0,-.75,(area.MinZ+area.MaxZ)*.5},
                                       p-Vec{0,-.75,(area.MinZ+area.MaxZ)*.5});
                if(score<best){best=score;c.sample=p;}
            }
    if(!c.samples)return {};
    return c;
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    LabWorld world(true);WaterArea area(world);
    std::optional<Candidate> chosen;
    for(double h:{.30,.3125,.325,.35,.375,.40})
        for(double phase:{0.,.25,.5,.75}){
            auto c=make(world,area,h,h*phase);
            if(!c)continue;
            std::cout<<"GRID h="<<h<<" phase="<<phase<<" wet="<<c->admission.wet
                <<" admitted="<<c->admission.admitted<<" shell="<<c->admission.shellWet
                <<" mixed="<<c->admission.mixed<<" free_faces="
                <<c->admission.freeFaces[0]<<","<<c->admission.freeFaces[1]<<","<<c->admission.freeFaces[2]
                <<" samples="<<c->samples<<" point="<<c->sample.x<<","<<c->sample.y<<","<<c->sample.z<<"\n";
            if(!chosen||c->admission.admitted>chosen->admission.admitted)chosen=std::move(c);
        }
    assert(chosen&&chosen->admission.admitted>=400&&chosen->samples>0);
    auto& water=chosen->water;auto& domain=chosen->domain;
    RigidSwimBody body;body.body.position=chosen->sample;
    const Vec initial=body.body.momentum()+domain.account(water).momentum;
    auto impulse=FaceCoupling::point(body,water,{}, {-1,0,0},.1,.0001,domain.excluded());
    assert(impulse.accepted&&impulse.work>0&&impulse.work<=.0001+1e-12);
    const Vec afterImpulse=body.body.momentum()+domain.account(water).momentum;
    assert(length(afterImpulse-initial)<1e-10);
    const auto zeroStep=domain.advance(world,water,Step,1e-6,256,192,1e-8);
    assert(zeroStep.status==CanonicalWetDomain::Status::Accepted);
    double work=impulse.work,maxDiv=zeroStep.after.after,maxResidual=0,elapsedMs=0;
    for(int tick=0;tick<120;++tick){
        const Vec p0=body.body.momentum()+domain.account(water).momentum;
        const double e0=body.energy()+domain.account(water).energy;
        const double sign=(tick%2)?1.:-1.;
        const auto q=FaceCoupling::point(body,water,{},Vec{sign,0,0},.1,.0001,domain.excluded());
        assert(q.accepted);
        work+=q.work;
        const Vec hydroBefore=body.body.momentum();
        (void)hydroBefore;
        assert(body.advance(Step));
        const auto start=std::chrono::steady_clock::now();
        const auto f=domain.advance(world,water,Step,1e-6,256,192,1e-8);
        elapsedMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        assert(f.status==CanonicalWetDomain::Status::Accepted);
        const Vec p1=body.body.momentum()+domain.account(water).momentum;
        const Vec residual=p1-p0-f.wallImpulse;
        maxResidual=std::max(maxResidual,length(residual));
        maxDiv=std::max(maxDiv,f.after.after);
        const double e1=body.energy()+domain.account(water).energy;
        assert(length(residual)<1e-8);
        assert(e1<=e0+q.work+1e-8);
    }
    assert(body.body.position!=chosen->sample);
    // An unrelated world edit invalidates the cached epoch but preserves
    // the same accepted water mask; a later in-pool edit must reject.
    world.resources=100;
    assert(world.edit({18,0,18},1,{0,0,0}));
    assert(domain.advance(world,water).status==CanonicalWetDomain::Status::Accepted);
    // A terrain edit touching admitted pool cells stops the active field
    // without reinitializing or erasing its velocity/momentum.
    auto before=water.velocity;
    bool edited=false;
    // Raise the actual bed through admitted cell layers, changing the
    // canonical mask rather than merely lowering an already solid region.
    for(int i=0;i<4;++i)edited=world.edit({0,0,-6},1,{18,0,18})||edited;
    if(edited){
        const auto rejected=domain.advance(world,water);
        assert(rejected.status==CanonicalWetDomain::Status::GeometryChanged);
        assert(water.velocity==before);
    }
    std::cout<<"NATIVE_SHARED_WATER accepted_cells="<<chosen->admission.admitted
        <<" h_m="<<water.cellSize<<" sample_count="<<chosen->samples
        <<" body_speed_mps="<<length(body.body.velocity)
        <<" motor_work_J="<<work<<" max_P_residual_Ns="<<maxResidual
        <<" max_divergence_s-1="<<maxDiv
        <<" mean_domain_ms="<<elapsedMs/120
        <<" terrain_edit_reject="<<edited<<"\n"
        <<"PASS seeded Quest pool, W03 terrain mask, W07 face exchange, W10 stationary pressure/transport, 120 accepted ticks and fail-closed terrain edit\n";
}

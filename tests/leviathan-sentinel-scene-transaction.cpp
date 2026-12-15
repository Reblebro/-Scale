// Independent acceptance of the cumulative LivingWaterScene, not a second engine.
#include "../src/leviathan-living-water.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string_view>
using namespace leviathan;
using namespace std::chrono_literals;
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void bodySame(const RigidSwimBody& a,const RigidSwimBody& b){
    require(a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum,"body state diverged");
    auto q=a.orientation,p=b.orientation;
    require(q.x==p.x&&q.y==p.y&&q.z==p.z&&q.w==p.w,"orientation diverged");
    require(a.body.mass==b.body.mass&&a.body.area==b.body.area&&a.body.volume==b.body.volume&&a.inertia==b.inertia,"body parameters changed");
}
void same(const LivingWaterScene& a,const LivingWaterScene& b){
    bodySame(a.human.rigid,b.human.rigid);bodySame(a.animal.rigid,b.animal.rigid);bodySame(a.hull.rigid,b.hull.rigid);
    require(a.water.velocity==b.water.velocity&&a.flow.pressureImpulse==b.flow.pressureImpulse,"water/pressure state diverged");
    require(a.animal.phase==b.animal.phase&&a.animal.angle==b.animal.angle,"actuator history diverged");
    require(a.last.humanWork==b.last.humanWork&&a.last.animalWork==b.last.animalWork&&a.last.pilotWork==b.last.pilotWork&&a.last.divergence==b.last.divergence,"committed telemetry changed");
}
LivingWaterInputs commands(bool source,bool active=false){
    LivingWaterInputs c;
    c.hands={TrackedPalm{{-.30,.25,-.25},{0,0,1},{-.30,.25,-.25}},TrackedPalm{{.30,.25,-.25},{0,0,1},{.30,.25,-.25}}};
    c.animal={source?1.:0.,0.};
    if(active){c.sweep={Vec{0,0,1.2},Vec{0,0,1.2}};c.pilot.surge=.1;}
    return c;
}
LivingWaterScene previousGeometry(const WaterArea& area){
    LivingWaterScene s(area);
    s.water=LocalWater(.75,{-4.5,-5.25,-10.5});
    s.human.rigid.body.position={0,-1.1,-6};
    s.animal.rigid.body.position={-2.5,-1.6,-6};
    s.hull.rigid.body.position={2.5,-1.7,-6};
    return s;
}
// Diagnostic only: reproduce the exact proposed tick on copies of committed state.
void explain(const LivingWaterScene& s,const LivingWaterInputs& input){
    auto w=s.water;auto f=s.flow;auto h=s.human;auto a=s.animal;auto v=s.hull;
    double work{},wet{};PilotReport pilot;
    const bool human=trackedPhysicalTick(h,w,s.area,input.hands,input.sweep,work,wet);
    const auto tail=a.step(w,input.animal,Step);
    const bool hull=v.applyForces(w,input.pilot,pilot,Step)&&v.rigid.advance(Step)&&v.valid();
    const auto field=f.advance(w,Step,.04,16,64);
    std::cout<<"REJECT tick="<<s.clock.ticks()<<" human="<<human<<" tail="<<tail.advanced<<" hull="<<hull
             <<" field="<<field.accepted<<" field_failure="<<static_cast<int>(field.failure)
             <<" divergence="<<field.after<<" residual="<<field.maxResidual<<"\n";
    for(auto p:{h.rigid.body.position,a.rigid.body.position,v.rigid.body.position})
        std::cout<<"PROPOSED_POSITION "<<p.x<<" "<<p.y<<" "<<p.z<<" footprint="<<s.area.inside(p)<<" sampled="<<bool(w.sample(p))<<"\n";
}
struct Replay {LivingWaterScene scene;double human{},hull{},momentum{},div{},work{};};
Replay replay(const WaterArea& area,int hz,bool source,bool disconnected,bool legacy=false){
    Replay r{legacy?previousGeometry(area):LivingWaterScene(area)};auto separate=r.scene;
    const int seconds=legacy?8:2;
    const Vec initial=r.scene.momentum();
    std::vector<double> times;
    // Separate bounded 2s Nexus geometry; old 8s experiment remains reproducible.
    for(int i=0;i<seconds*hz;++i){
        auto elapsed=std::chrono::nanoseconds(std::int64_t(i+1)*1'000'000'000/hz-std::int64_t(i)*1'000'000'000/hz);
        auto start=std::chrono::steady_clock::now();
        auto t=r.scene.advance(elapsed,[&](auto){return commands(source&&!disconnected);});
        times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        if(t.rejected)explain(r.scene,commands(source&&!disconnected));
        require(!t.rejected&&!t.discarded,"shared scene rejected normal tick");
        if(disconnected){
            auto control=separate.advance(elapsed,[](auto){return commands(true);});
            if(control.rejected)explain(separate,commands(true));
            require(!control.rejected&&!control.discarded,"independent control scene rejected");
        }
        const auto p=r.scene.momentum()-initial;
        r.momentum=std::max(r.momentum,std::hypot(p.x,p.z));
        auto h=r.scene.human.rigid.body.velocity,s=r.scene.hull.rigid.body.velocity;
        r.human=std::max(r.human,std::hypot(h.x,h.z));
        r.hull=std::max(r.hull,std::hypot(s.x,s.z));
        r.div=std::max(r.div,r.scene.last.divergence);
        r.work=std::max(r.work,r.scene.last.animalWork);
        require(r.scene.last.humanWork==0&&r.scene.last.pilotWork==0,"passive receiver actuated");
    }
    require(r.scene.clock.ticks()==static_cast<unsigned>(seconds*120)&&r.scene.clock.fractionUnits()==0,"exact tick accounting");
    require(r.momentum<1e-7&&r.div<=1e-8,"momentum or divergence bound");
    if(disconnected)require(separate.clock.ticks()==static_cast<unsigned>(seconds*120)&&separate.last.animalWork>0,"source control did not execute");
    std::sort(times.begin(),times.end());
    auto q=[&](double p){return times[static_cast<size_t>(std::ceil(p*times.size()))-1];};
    std::cout<<"SCENE hz="<<hz<<" seconds="<<seconds<<" source="<<source<<" disconnected="<<disconnected<<" ticks="<<r.scene.clock.ticks()
        <<" human_peak_mps="<<r.human<<" hull_peak_mps="<<r.hull<<" horizontal_P_Ns="<<r.momentum<<" divergence_s_inv="<<r.div
        <<" peak_last_tick_animal_work_J="<<r.work<<" frame_advance_samples="<<times.size()
        <<" frame_advance_p50_ms="<<q(.5)<<" frame_advance_p95_ms="<<q(.95)<<" frame_advance_p99_ms="<<q(.99)<<std::endl;
    return r;
}
void rollback(const WaterArea& area){
    auto scene=LivingWaterScene(area),reference=scene;
    auto accepted=reference.advance(8333334ns,[](auto){return commands(true,true);});
    require(accepted.stepped==1&&!accepted.rejected,"reference first tick failed");
    auto partial=scene.advance(25000001ns,[](auto id){
        auto c=commands(true,true);
        if(id==1)c.pilot.surge=std::numeric_limits<double>::quiet_NaN();
        return c;
    });
    require(partial.rejected&&partial.stepped==1&&partial.discarded==2,"late pilot failure lost accepted tick or counted rejected tick");
    same(scene,reference);
    require(scene.clock.ticks()==1&&scene.clock.discardedTicks()==2&&scene.clock.fractionUnits()==120&&scene.rejected==1,"partial frame time ledger");
    auto before=scene;
    auto invalid=scene.advance(8333334ns,[](auto){auto c=commands(true,true);c.sweep[0]={4,0,0};return c;});
    require(invalid.rejected&&invalid.stepped==0&&invalid.discarded==1,"invalid tracking sweep accepted");
    same(scene,before);
    require(scene.clock.ticks()==1&&scene.clock.discardedTicks()==3&&scene.clock.fractionUnits()==200,"invalid tracking time ledger");
    auto retry=scene.advance(8333334ns,[](auto){return commands(true,true);});
    auto expected=reference.advance(8333334ns,[](auto){return commands(true,true);});
    require(retry.stepped==1&&!retry.rejected&&expected.stepped==1,"valid recovery failed");
    same(scene,reference);
    require(scene.clock.ticks()==2&&scene.clock.discardedTicks()==3&&scene.clock.fractionUnits()==280,"recovery time ledger");
    auto pressure=LivingWaterScene(area);
    for(int z=0;z<12;++z)for(int y=0;y<12;++y)for(int x=0;x<12;++x)
        pressure.water.velocity[LocalWater::index(x,y,z)]={std::sin(2*Pi*x/12)+.4*std::sin(6*Pi*x/12),0,0};
    pressure.flow.pressureImpulse[0]=.125;
    auto snapshot=pressure;
    auto rejected=pressure.advance(25ms,[](auto){return commands(true,true);},1);
    require(rejected.rejected&&rejected.stepped==0&&rejected.discarded==3,"pressure limit failed to reject");
    same(pressure,snapshot);
    require(pressure.clock.ticks()==0&&pressure.clock.discardedTicks()==3&&pressure.rejected==1,"pressure rollback time ledger");
    auto recovered=pressure.advance(25ms,[](auto){return commands(true,true);});
    require(!recovered.rejected&&recovered.stepped==3&&pressure.clock.ticks()==3&&pressure.clock.discardedTicks()==3,"pressure recovery failed");
    std::cout<<"ROLLBACK late_pilot=pass invalid_sweep=pass pressure_cap=pass recovered=pass committed_ticks="<<scene.clock.ticks()<<" discarded_ticks="<<scene.clock.discardedTicks()<<" fractional_units="<<scene.clock.fractionUnits()<<std::endl;
}
void boundaryRollback(const WaterArea& area){
    auto s=previousGeometry(area);
    for(unsigned tick=0;tick<960;++tick){
        const auto before=s;
        // Exactly one 120 Hz tick per call using integer ns endpoints.
        // Ceil cumulative endpoints so first call advances a full tick.
        const auto ns=(std::int64_t(tick+1)*1'000'000'000+119)/120-(std::int64_t(tick)*1'000'000'000+119)/120;
        auto r=s.advance(std::chrono::nanoseconds(ns),[](auto){return commands(true);});
        if(r.rejected){
            require(r.stepped==0&&r.discarded==1&&s.clock.ticks()==before.clock.ticks(),"boundary advanced rejected tick");
            same(s,before);
            auto water=before.water;auto fish=before.animal;
            const auto tail=fish.step(water,commands(true).animal,Step);
            // Reconstruct the exact proposed tick, including upstream human loads.
            auto w=before.water;auto h=before.human;auto a=before.animal;auto v=before.hull;auto f=before.flow;
            auto input=commands(true);double work{},wet{};PilotReport pilot;
            require(trackedPhysicalTick(h,w,area,input.hands,input.sweep,work,wet),"boundary diagnostic human failed");
            require(a.step(w,input.animal,Step).advanced,"boundary diagnostic fish failed");
            require(v.applyForces(w,input.pilot,pilot,Step)&&v.rigid.advance(Step),"boundary diagnostic hull failed");
            const auto field=f.advance(w,Step,.04,16,64);
            require(tail.advanced&&field.accepted,"boundary was actually field failure");
            require(!area.inside(a.rigid.body.position)&&w.sample(a.rigid.body.position).has_value(),"expected fish crosses footprint while field available");
            std::cout<<"DOMAIN_ROLLBACK tick="<<s.clock.ticks()<<" proposed_fish_x="<<a.rigid.body.position.x<<" proposed_fish_z="<<a.rigid.body.position.z<<" field_divergence="<<field.after<<" discarded="<<s.clock.discardedTicks()<<std::endl;
            return;
        }
        require(r.stepped==1&&!r.discarded,"boundary test clock drift");
    }
    require(false,"expected bounded-domain refusal absent");
}
}
int main(int argc,char** argv){
    try{
        std::cout<<std::setprecision(12);
        scalevr::LabWorld world(true);WaterArea area(world);
        rollback(area);boundaryRollback(area);
        if(argc==2&&std::string_view(argv[1])=="--rollback-only")return 0;
        if(argc==2&&std::string_view(argv[1])=="--legacy-geometry"){replay(area,72,true,false,true);return 0;}
        auto off=replay(area,72,false,false),separate=replay(area,72,true,true),on=replay(area,72,true,false);
        same(off.scene,separate.scene);
        require(off.human<1e-9&&off.hull<1e-9&&separate.human<1e-9&&separate.hull<1e-9,"source controls moved");
        auto a=replay(area,90,true,false),b=replay(area,120,true,false);
        same(on.scene,a.scene);same(on.scene,b.scene);
        require(on.work>0&&on.human>1e-9&&on.hull>1e-9,"prior response threshold not met by new transaction");
        std::cout<<"PASS actual cumulative scene, causal controls, exact cadence and rollback"<<std::endl;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<std::endl;return 1;}
}

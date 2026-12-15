#include "../src/leviathan-canonical-human.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace std::chrono_literals;
static CanonicalHumanInput controls(){
    CanonicalHumanInput c;c.hands=CanonicalHumanReef::referenceHands();
    c.sweep={Vec{0,0,1.},Vec{0,0,1.}};c.animal={.8,.5};return c;
}
static bool close(Vec a,Vec b,double tol=1e-10){return length(a-b)<=tol;}
static CanonicalHumanReef replay(int hz){
    scalevr::LabWorld world(true);auto scene=CanonicalHumanReef::create(world);
    if(!scene){std::cerr<<"CANONICAL_HUMAN create failed hz="<<hz<<'\n';std::abort();}
    const Vec humanStart=scene->human.rigid.body.position;
    const Vec fishStart=scene->reef.animal.center();
    const auto input=controls();
    std::uint64_t ticks=0;
    for(int i=0;i<hz/2;++i){
        const auto ns=std::int64_t(i+1)*1000000000/hz-std::int64_t(i)*1000000000/hz;
        const auto r=scene->advance(world,std::chrono::nanoseconds(ns),input);
        if(r.rejected)std::cerr<<"CANONICAL_HUMAN reject hz="<<hz<<" frame="<<i
            <<" reason="<<int(scene->rejection)<<" reef="<<int(scene->reef.rejection)<<'\n';
        assert(!r.rejected&&r.discarded==0);ticks+=r.stepped;
    }
    assert(ticks==60&&scene->reef.clock.ticks()==60);
    assert(scene->last.admittedHands==2&&scene->last.blockedHands==0);
    assert(scene->totalHumanWork>0&&scene->reef.totalWork>0);
    assert(length(scene->human.rigid.body.position-humanStart)>1e-5);
    assert(length(scene->reef.animal.center()-fishStart)>1e-5);
    assert(scene->last.divergence<1e-8&&scene->maxMomentumResidual<1e-8);
    std::cout<<std::setprecision(12)<<"CANONICAL_HUMAN hz="<<hz
        <<" ticks="<<ticks<<" cell_m="<<scene->reef.water.cellSize
        <<" admitted_cells="<<scene->reef.admission.admitted
        <<" human_work_J="<<scene->totalHumanWork
        <<" animal_work_J="<<scene->reef.totalWork
        <<" human_travel_m="<<length(scene->human.rigid.body.position-humanStart)
        <<" fish_travel_m="<<length(scene->reef.animal.center()-fishStart)
        <<" divergence="<<scene->last.divergence
        <<" momentum_residual_Ns="<<scene->maxMomentumResidual<<'\n';
    return *scene;
}
static void blockedHand(){
    scalevr::LabWorld world(true);auto both=CanonicalHumanReef::create(world);
    auto blocked=CanonicalHumanReef::create(world);auto omitted=CanonicalHumanReef::create(world);
    assert(both&&blocked&&omitted);
    auto full=controls();auto one=controls();auto noLeft=controls();
    one.hands[0]->offset={0,1.3,0};one.sweep[0]={0,0,2.};
    noLeft.hands[0]->offset=one.hands[0]->offset;noLeft.sweep[0]={};
    assert(both->tick(world,full));assert(blocked->tick(world,one));assert(omitted->tick(world,noLeft));
    assert(blocked->last.blockedHands==1&&blocked->last.admittedHands==1);
    assert(blocked->last.humanWork>0&&blocked->last.humanWork<both->last.humanWork);
    assert(close(blocked->human.rigid.body.position,omitted->human.rigid.body.position));
    assert(close(blocked->reef.animal.center(),omitted->reef.animal.center()));
    for(int i=0;i<LocalWater::Count;++i)
        assert(close(blocked->reef.water.velocity[i],omitted->reef.water.velocity[i]));
    // The blocked hand still contributes to the visual arm pose, not to
    // fluid momentum. Its other-hand partner remains physically active.
    assert(blocked->human.joints[0].swing==omitted->human.joints[0].swing);
    std::cout<<"PASS one blocked palm removes only its fluid load; clear hand, fish and shared field remain active\n";
}
static void geometryRollback(){
    scalevr::LabWorld world(true);auto scene=CanonicalHumanReef::create(world);assert(scene);
    const auto body=scene->human.rigid;const auto fish=scene->reef.animal;
    const auto field=scene->reef.water.velocity;const auto tick=scene->reef.clock.ticks();
    const Vec p=scene->human.rigid.body.position+scene->reef.worldOffset();
    const int x=int(std::floor(p.x))+scalevr::TerrainRadius;
    const int z=int(std::floor(p.z))+scalevr::TerrainRadius;
    world.base[z*scalevr::GridStride+x]=scene->reef.footprint.surface+1.;
    const auto r=scene->advance(world,Step==0?0ns:8333334ns,controls());
    assert(r.rejected&&scene->rejection==CanonicalHumanReject::Geometry);
    assert(scene->reef.clock.ticks()==tick);
    assert(close(scene->human.rigid.body.position,body.body.position));
    assert(close(scene->reef.animal.center(),fish.center()));
    for(int i=0;i<LocalWater::Count;++i)assert(close(scene->reef.water.velocity[i],field[i]));
    std::cout<<"PASS canonical terrain edit rejects human, animal, field and shared tick atomically\n";
}
int main(){
    auto a=replay(72),b=replay(90),c=replay(120);
    assert(close(a.human.rigid.body.position,b.human.rigid.body.position,1e-9));
    assert(close(a.human.rigid.body.position,c.human.rigid.body.position,1e-9));
    assert(close(a.reef.animal.center(),b.reef.animal.center(),1e-9));
    assert(close(a.reef.animal.center(),c.reef.animal.center(),1e-9));
    for(int i=0;i<LocalWater::Count;++i){
        assert(close(a.reef.water.velocity[i],b.reef.water.velocity[i],1e-9));
        assert(close(a.reef.water.velocity[i],c.reef.water.velocity[i],1e-9));
    }
    blockedHand();geometryRollback();
    std::cout<<"PASS shared tracked-human + DynamicTail + canonical masked field; one clock; 72/90/120Hz; rollback; ASan-ready\n";
}

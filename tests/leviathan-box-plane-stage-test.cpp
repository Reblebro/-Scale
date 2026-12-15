#include "../src/leviathan-box-plane.hpp"
#include "../src/leviathan-piloted-sub.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&
        a.angularMomentum==b.angularMomentum&&a.orientation.x==b.orientation.x&&
        a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
struct StagedResult {
    PlaneAdvance contact;
    PilotReport pilot;
    bool fieldChanged{};
};
// Reference caller only. The shared W01 transaction will already own its
// staged copies; it can call applyForces and advanceBoxPlane directly.
static StagedResult stage(PilotedSub& hull,LocalWater& water,PilotCommand command,StaticPlane wall,double dt=Step){
    auto next=hull;auto field=water;PilotReport pilot;
    if(!next.applyForces(field,command,pilot,dt))return {};
    const bool changed=field.velocity!=water.velocity;
    const auto result=advanceBoxPlane(next.rigid,next.halfExtent,wall,dt);
    if(result.status!=PlaneAdvanceStatus::Accepted)return {result,{},changed};
    hull=next;water=field;
    return {result,pilot,changed};
}
int main(){
    const StaticPlane wall{{0,0,-1},1.85};
    // Compare the actual W11 standalone step with W05 staged advancement.
    // Far from a wall, default drag and arbitrary angular motion are kept.
    PilotedSub a,b;LocalWater wa,wb;
    a.rigid.angularMomentum=b.rigid.angularMomentum={20,40,-30};
    const StaticPlane distant{{0,0,-1},100};
    const PilotCommand command{.6,.2,0,.1,.1,.2};
    for(int i=0;i<120;++i){
        PilotReport ordinary;
        assert(a.step(wa,command,ordinary));
        const auto result=stage(b,wb,command,distant);
        assert(result.contact.status==PlaneAdvanceStatus::Accepted&&result.contact.advanced==Step);
        assert(result.contact.contacts==0&&same(a.rigid,b.rigid)&&wa.velocity==wb.velocity);
        assert(result.pilot.positiveWork==ordinary.positiveWork);
    }
    // Sustained linear wall reference, using W11's actual force stage.
    PilotedSub hull;LocalWater field;hull.rigid.body.drag=0;
    OceanClock clock;Vec reaction{};
    const auto initial=hull.rigid.body.momentum()+field.momentum();
    unsigned contacts=0;
    double peakPenetration=0,peakMomentumError=0;
    for(int frame=1;frame<=180;++frame){
        const auto now=std::int64_t(frame)*1000000000/90;
        const auto prior=std::int64_t(frame-1)*1000000000/90;
        auto r=clock.advance(std::chrono::nanoseconds(now-prior),[&](std::uint64_t tick,double dt){
            const auto result=stage(hull,field,{tick<180?1.:-1.},wall,dt);
            assert(result.contact.status==PlaneAdvanceStatus::Accepted&&result.contact.advanced==dt);
            contacts+=result.contact.contacts;reaction+=result.contact.anchorReaction;
            peakPenetration=std::max(peakPenetration,-result.contact.finalSeparation);
            peakMomentumError=std::max(peakMomentumError,
                length(hull.rigid.body.momentum()+field.momentum()+reaction-initial));
        });
        assert(r.discarded==0);
    }
    assert(clock.ticks()==240&&contacts>100&&hull.rigid.body.velocity.z>0&&hull.rigid.body.position.z>-.05);
    assert(peakPenetration<1e-10&&peakMomentumError<1e-7);
    // Rejected collision must NOT leak staged motor impulses into the field.
    PilotedSub overlap;LocalWater rejected;
    overlap.rigid.body.position={0,-12,-.1};
    auto original=overlap;auto saved=rejected;
    auto result=stage(overlap,rejected,{1},wall);
    assert(result.fieldChanged&&result.contact.status==PlaneAdvanceStatus::InitialOverlap);
    assert(same(overlap.rigid,original.rigid)&&rejected.velocity==saved.velocity);
    // A large angular sweep near the plane cannot use translation-only CCD.
    // The transaction rejects explicitly rather than teleporting or freezing.
    overlap.rigid.body.position={0,-12,-.05};
    overlap.rigid.angularMomentum={0,100,0};
    original=overlap;saved=rejected;
    result=stage(overlap,rejected,{1,0,0,0,.5,0},wall);
    assert(result.fieldChanged&&result.contact.status==PlaneAdvanceStatus::RotationRequired);
    assert(same(overlap.rigid,original.rigid)&&rejected.velocity==saved.velocity);
    // Even if an off-centre impact creates an unsupported angular remainder,
    // the primitive itself must leave the pre-advance body unchanged.
    RigidSwimBody corner;corner.body.position={};corner.body.velocity={20,0,0};
    corner.orientation={0,std::sin(Pi/8),0,std::cos(Pi/8)};
    const auto before=corner;
    const auto cornerResult=advanceBoxPlane(corner,{1,.5,2},{{1,0,0},3/std::sqrt(2.)+.1});
    assert(cornerResult.status==PlaneAdvanceStatus::RotationRequired&&same(corner,before));
    std::cout<<"PASS W11 force-only transaction, default-drag rotating clear path, actual wall/reverse, initial overlap and unsupported angular rollback\n";
    std::cout<<"ticks "<<clock.ticks()<<"; contacts "<<contacts<<"; penetration "<<peakPenetration
        <<" m; combined momentum residual "<<peakMomentumError<<" N s\n";
}

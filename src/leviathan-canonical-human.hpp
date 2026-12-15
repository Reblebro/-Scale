#pragma once
#include "leviathan-canonical-reef.hpp"

namespace leviathan {
// W06 shared-field player composition. The human, DynamicTail and fluid
// advance on CanonicalReef's one accepted clock and one outer transaction.
// This is a fully submerged, sealed, whole-wet-cell reference only.
struct CanonicalHumanInput {
    TrackedPalms hands{};
    std::array<Vec,2> sweep{}; // measured world-axis palm velocity, m/s
    TailIntent animal{};
};
enum class CanonicalHumanReject {
    None,Input,Geometry,HumanSupport,HumanLoad,Animal,Field,Accounting
};
struct CanonicalHumanReport {
    double humanWork{},animalWork{},divergence{},momentumResidual{};
    Vec humanExternalImpulse{};
    unsigned admittedHands{},blockedHands{};
};
class CanonicalHumanReef {
public:
    CanonicalReef reef;
    Swim3D human;
    CanonicalHumanReport last{};
    CanonicalHumanReject rejection=CanonicalHumanReject::None;
    double totalHumanWork{},maxMomentumResidual{};
    explicit CanonicalHumanReef(CanonicalReef r,Swim3D h):reef(std::move(r)),human(std::move(h)){}
    static Box united(Box a,const Box& b){
        for(int i=0;i<3;++i){a.lo[i]=std::min(a.lo[i],b.lo[i]);a.hi[i]=std::max(a.hi[i],b.hi[i]);}
        return a;
    }
    static bool overlaps(const Box& a,const Box& b,double margin=0.){
        for(int i=0;i<3;++i)if(a.hi[i]+margin<=b.lo[i]||b.hi[i]+margin<=a.lo[i])return false;
        return true;
    }
    static Box fishBounds(const DynamicTail& a){
        auto b=CanonicalReef::segmentSweep(a.torso,a.torso,ReefFish.length-a.tailLength);
        return united(b,CanonicalReef::segmentSweep(a.tail,a.tail,a.tailLength));
    }
    static TrackedPalms referenceHands(){
        return {TrackedPalm{{-.30,.25,-.25},{0,0,1},{-.30,.25,-.25}},
                TrackedPalm{{.30,.25,-.25},{0,0,1},{.30,.25,-.25}}};
    }
    bool sampleCorners(const Box& b,const LocalWater& w)const{
        for(unsigned c=0;c<8;++c){
            const Vec p{c&1?b.hi.x:b.lo.x,c&2?b.hi.y:b.lo.y,c&4?b.hi.z:b.lo.z};
            if(!FaceCoupling::sample(w,p,reef.domain.excluded()))return false;
        }
        return true;
    }
    bool humanSupported(const Swim3D& before,const Swim3D& after,const LocalWater& w,
                        const scalevr::LabWorld& world)const{
        Box swept=united(swimBounds(before.rigid.body.position),swimBounds(after.rigid.body.position));
        const Vec offset=reef.worldOffset();
        const auto clearance=scalevr::wetClearance(world,reef.footprint,{swept.lo+offset,swept.hi+offset});
        return clearance.clear()&&sampleCorners(swept,w);
    }
    bool palmSupported(const Swim3D& actor,const TrackedPalm& hand,Vec sweep,
                       const LocalWater& w,const scalevr::LabWorld& world)const{
        constexpr Vec radius{.05,.05,.05};
        const Vec finish=actor.rigid.body.position+hand.offset;
        const Vec start=finish-sweep*Step;
        Box swept{{std::min(start.x,finish.x)-radius.x,std::min(start.y,finish.y)-radius.y,
                   std::min(start.z,finish.z)-radius.z},
                  {std::max(start.x,finish.x)+radius.x,std::max(start.y,finish.y)+radius.y,
                   std::max(start.z,finish.z)+radius.z}};
        const auto clearance=scalevr::wetClearance(world,reef.footprint,
            {swept.lo+reef.worldOffset(),swept.hi+reef.worldOffset()});
        if(!clearance.clear())return false;
        for(double t:{0.,.5,1.})
            if(!FaceCoupling::sample(w,start+(finish-start)*t,reef.domain.excluded()))return false;
        return true;
    }
private:
    bool humanLoads(Swim3D& actor,LocalWater& w,const CanonicalHumanInput& input,
                    const scalevr::LabWorld& world,CanonicalHumanReport& report)const{
        auto& body=actor.rigid;
        if(!body.valid())return false;
        for(size_t i=0;i<2;++i){
            if(!input.hands[i]||!validPalm(*input.hands[i])||
               !finite(input.sweep[i])||length(input.sweep[i])>3.500000001)return false;
            auto hand=boundedPalm(*input.hands[i],{},i);
            if(!palmSupported(actor,hand,input.sweep[i],w,world)){
                ++report.blockedHands;continue; // filter fluid load only
            }
            ++report.admittedHands;
            const Vec offset=hand.offset;
            const double fraction=palmImmersion(body.body.position+offset,
                WaterArea::MinX,WaterArea::MaxX,WaterArea::MinZ,WaterArea::MaxZ);
            if(fraction<=0)continue;
            const auto sample=FaceCoupling::sample(w,body.body.position+offset,reef.domain.excluded());
            if(!sample)return false;
            double budget=length(input.sweep[i])>1e-7?Swim3D::Power*Step/2.:0.;
            auto component=[&](Vec axis,double area){
                const double speed=dot(body.pointVelocity(offset)+input.sweep[i]-sample->velocity,axis);
                const double requested=.5*w.density*1.1*area*speed*speed*fraction*Step;
                const auto exchange=FaceCoupling::point(body,w,offset,
                    axis*(speed>0?-1.:1.),requested,budget,reef.domain.excluded());
                if(!exchange.accepted)return false;
                budget=std::max(0.,budget-exchange.work);
                report.humanWork+=exchange.work;
                return std::isfinite(report.humanWork);
            };
            const Vec n=unit(hand.normal);
            Vec tangent=unit(cross(n,{0,1,0}));
            if(length(tangent)<.5)tangent=unit(cross(n,{1,0,0}));
            if(!component(n,.018)||!component(tangent,.018*.15)||
               !component(unit(cross(n,tangent)),.018*.15))return false;
        }
        // Mask-aware passive drag uses the same face exchange and cannot
        // create positive work or sample through the terrain barrier.
        const auto center=FaceCoupling::sample(w,body.body.position,reef.domain.excluded());
        if(!center)return false;
        const Vec relative=body.body.velocity-center->velocity;
        const double speed=length(relative);
        if(!std::isfinite(speed))return false;
        if(speed>1e-10){
            const double request=.5*w.density*body.body.drag*body.body.area*speed*speed*Step;
            const auto drag=FaceCoupling::point(body,w,{},relative*(-1./speed),request,0.,reef.domain.excluded());
            if(!drag.accepted||drag.work>1e-10)return false;
        }
        const auto displaced=immersion(body,w.density,[](Vec){return true;});
        if(displaced.fraction<1.-1e-10)return false;
        const double delta=Gravity*(w.density*body.body.volume*displaced.fraction/body.body.mass-1.)*Step;
        if(!std::isfinite(delta))return false;
        body.body.velocity.y+=delta;
        report.humanExternalImpulse={0,body.body.mass*delta,0};
        body.angularMomentum+=displaced.torque*Step;
        return body.advance(Step);
    }
    void commitReef(const CanonicalReef& candidate){
        // Keep reef.clock alive: it is currently executing the outer tick.
        reef.water=candidate.water;reef.animal=candidate.animal;reef.last=candidate.last;
        reef.rejection=candidate.rejection;reef.totalWork=candidate.totalWork;
        reef.maxMomentumResidual=candidate.maxMomentumResidual;reef.pressureLoss=candidate.pressureLoss;
        reef.anchorReaction=candidate.anchorReaction;reef.geometryGeneration=candidate.geometryGeneration;
        reef.loadGeneration=candidate.loadGeneration;
    }
public:
    bool tick(const scalevr::LabWorld& world,const CanonicalHumanInput& input,int pressureLimit=256){
        if(!std::isfinite(input.animal.effort)||input.animal.effort<0||input.animal.effort>1||
           !std::isfinite(input.animal.bend)||input.animal.bend< -1||input.animal.bend>1){
            rejection=CanonicalHumanReject::Input;return false;
        }
        if(!reef.geometryCurrent(world)){rejection=CanonicalHumanReject::Geometry;return false;}
        if(!humanSupported(human,human,reef.water,world)){
            rejection=CanonicalHumanReject::HumanSupport;return false;
        }
        auto candidate=reef;auto actor=human;CanonicalHumanReport report;
        const auto initial=candidate.domain.account(candidate.water);
        const Vec p0=initial.momentum+candidate.animal.momentum()+actor.rigid.body.momentum();
        const Vec anchor0=candidate.anchorReaction;
        if(!humanLoads(actor,candidate.water,input,world,report)){
            rejection=CanonicalHumanReject::HumanLoad;return false;
        }
        if(!humanSupported(human,actor,candidate.water,world)){
            rejection=CanonicalHumanReject::HumanSupport;return false;
        }
        const auto fishResult=candidate.step(world,input.animal,pressureLimit);
        if(fishResult!=ReefReject::None){
            rejection=fishResult==ReefReject::Field?CanonicalHumanReject::Field:CanonicalHumanReject::Animal;
            return false;
        }
        const auto final=candidate.domain.account(candidate.water);
        const Vec anchor=candidate.anchorReaction-anchor0;
        report.momentumResidual=length(final.momentum+candidate.animal.momentum()+
            actor.rigid.body.momentum()+anchor-p0-report.humanExternalImpulse);
        report.animalWork=candidate.last.work;report.divergence=candidate.last.divergence;
        if(!std::isfinite(report.humanWork)||report.humanWork<0||
           !std::isfinite(report.animalWork)||report.animalWork<0||
           !std::isfinite(report.divergence)||report.divergence<0||
           !finite(report.humanExternalImpulse)||!std::isfinite(report.momentumResidual)||
           report.momentumResidual>1e-8||!std::isfinite(totalHumanWork+report.humanWork)){
            rejection=CanonicalHumanReject::Accounting;return false;
        }
        for(size_t i=0;i<2;++i){
            const auto hand=boundedPalm(*input.hands[i],{},i);
            const auto q=human.rigid.orientation;
            actor.joints[i]=fitArm(actor.dimensions,i,inverseRotate(q,hand.offset),inverseRotate(q,hand.normal));
        }
        commitReef(candidate);human=actor;last=report;totalHumanWork+=report.humanWork;
        maxMomentumResidual=std::max(maxMomentumResidual,report.momentumResidual);
        rejection=CanonicalHumanReject::None;return true;
    }
    OceanClock::Result advance(const scalevr::LabWorld& world,std::chrono::nanoseconds elapsed,
                               const CanonicalHumanInput& input,int pressureLimit=256){
        return reef.clock.advance(elapsed,[&](std::uint64_t,double){
            return tick(world,input,pressureLimit)?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
        });
    }
    static std::optional<CanonicalHumanReef> create(const scalevr::LabWorld& world){
        auto seed=CanonicalReef::create(world);if(!seed)return {};
        const auto wet=seed->footprint;const Vec worldOffset=seed->worldOffset();
        const Vec fishWorld=seed->worldCenter();
        const Box localFish=fishBounds(seed->animal);
        for(double h:{.18,.20,.22,.24,.16}){
            for(double dx:{.85,-.85,1.,-1.,.7,-.7,.95,-.95}){
                for(double dz:{0.,.35,-.35,.6,-.6}){
                    const Vec horizontal{fishWorld.x+dx,0,fishWorld.z+dz};
                    const auto band=scalevr::wetPlacementBand(world,wet,horizontal,{SwimLower,SwimUpper},.02);
                    if(!band.valid||!band.available)continue;
                    const Vec humanWorld{horizontal.x,(band.minY+band.maxY)*.5,horizontal.z};
                    const Vec humanLocal=humanWorld-worldOffset;
                    const Vec fishLocal{seed->animal.center().x,humanLocal.y,seed->animal.center().z};
                    DynamicTail fish(ReefFish,fishLocal);
                    const Box fb=fishBounds(fish),hb=swimBounds(humanLocal);
                    if(overlaps(fb,hb,.05))continue;
                    Box combined=united(fb,hb);
                    const auto hands=referenceHands();
                    bool valid=true;
                    for(size_t i=0;i<2;++i){
                        const Vec p=humanLocal+hands[i]->offset;
                        const Vec radius{.05,.05,.05};
                        combined=united(combined,{p-radius,p+radius});
                    }
                    const double maximumSpan=10.35*h;
                    for(int a=0;a<3;++a)if(combined.hi[a]-combined.lo[a]>maximumSpan){valid=false;break;}
                    if(!valid)continue;
                    LocalWater water(h,combined.lo-Vec{1.1*h,1.1*h,1.1*h});
                    CanonicalReef reef(wet,water,fishLocal);reef.animal=fish;
                    reef.admission=reef.domain.initialize(world,wet,water,worldOffset);
                    if(reef.admission.status!=CanonicalWetDomain::Status::Accepted||
                       !reef.admission.solid||reef.admission.admitted==reef.admission.wet||
                       !reef.supported(reef.animal,reef.animal,water,world))continue;
                    reef.geometryGeneration=world.saveGeneration;reef.loadGeneration=world.loadGeneration;
                    Swim3D human;human.rigid.body.position=humanLocal;
                    CanonicalHumanReef scene(std::move(reef),std::move(human));
                    if(!scene.humanSupported(scene.human,scene.human,scene.reef.water,world))continue;
                    bool palms=true;
                    for(size_t i=0;i<2;++i)if(!scene.palmSupported(scene.human,*hands[i],{},scene.reef.water,world)){palms=false;break;}
                    if(!palms)continue;
                    return scene;
                }
            }
        }
        return {};
    }
};
}

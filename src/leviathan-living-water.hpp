#pragma once
#include "leviathan-quest-swim.hpp"
#include "leviathan-point-tail.hpp"
#include "leviathan-dynamic-tail.hpp"
#include "leviathan-piloted-sub.hpp"
#include "leviathan-flow.hpp"
#include "leviathan-rotating-plane.hpp"
#include <utility>
#include "leviathan-true-anchor.hpp"

namespace leviathan {
// Bounded renderer-independent integration runway. All three actors use
// the same field and actual production kernels. Not a free surface or a
// collision/streaming world. The clock is the sole accepted tick owner.
enum class PassengerAction {None,Attach,Detach};
struct LivingWaterInputs {
    TrackedPalms hands{};
    std::array<Vec,2> sweep{};
    TailIntent animal{};
    PilotCommand pilot{};
    PassengerAction passenger=PassengerAction::None;
};
// Optional mechanical guide/contact proxy only. This is not a solid fluid
// boundary: pressure/transport remain unmasked and no plane traction is claimed.
struct LivingWaterHullContact {
    StaticPlane plane;
    RotatingPlaneOptions options{};
};
struct LivingWaterReport {
    double humanWork{},animalWork{},pilotWork{},divergence{};
    RotatingPlaneReport hullContact{};
    DynamicTailReport articulatedAnimal{};
    double passengerGap{},passengerImpulse{},passengerLoss{};
};
// Integrated actuator work is counted once per accepted physics tick, not
// once per presentation frame. It is not a closed-system energy ledger.
struct LivingWaterLedger {
    std::uint64_t committed{};
    double humanWork{},animalWork{},pilotWork{},peakDivergence{};
    Vec anchorImpulse{},anchorAngularImpulse{};
    double contactEnergyChange{},rotationEnergyChange{},peakHullPenetration{};
    std::uint64_t contactImpulses{};
};
enum class LivingWaterReject {None,State,Input,Human,Animal,Hull,Field,Domain,Telemetry,Provider,HullContact,Geometry,Passenger};
class LivingWaterScene {
public:
    WaterArea area;
    LocalWater water{1.5,{-9,-15,-15}};
    WaterFlow flow;
    Swim3D human;
    PointTail animal{ReefFish,{0,-1.3,-6.6}};
    // Explicit reference-tank mode, never switch a moving actor by teleport.
    std::optional<DynamicTail> dynamicAnimal;
    PilotedSub hull;
    OceanClock clock;
    LivingWaterReport last{};
    LivingWaterLedger ledger{};
    std::optional<LivingWaterHullContact> hullContact;
    LivingWaterReject lastReject=LivingWaterReject::None;
    unsigned rejected{};
    std::optional<Vec> passengerAnchor;
    static constexpr Vec PassengerPort{-1.6,.3,0};
    explicit LivingWaterScene(const WaterArea& a):area(a){
        human.rigid.body.position={-2.5,-1.1,-5};
        // Receiver behind the tail, not ahead of the direction of deposited momentum.
        hull.rigid.body.position={0,-1.4,-4};
    }
    bool selectDynamicAnimal(bool enabled){
        if(clock.ticks()!=0||ledger.committed!=0)return false;
        if(enabled)dynamicAnimal.emplace(animal.species,animal.rigid.body.position);
        else dynamicAnimal.reset();
        return true;
    }
    Vec momentum()const{
        return water.momentum()+human.rigid.body.momentum()+
            (dynamicAnimal?dynamicAnimal->momentum():animal.rigid.body.momentum())+hull.rigid.body.momentum();
    }
private:
    // All trial states, including pressure and actuator state, publish
    // together. Failed field acceptance must not advance any actor or tick.
    template<class Guard>
    LivingWaterReject step(const LivingWaterInputs& input,int pressureLimit,Guard& guard){
        // Validate the shared patch before any actor performs interpolation.
        // In particular, an invalid origin must not reach a grid index cast.
        if(!std::isfinite(area.surface)||!PilotedSub::validWater(water)||!WaterFlow::valid(water)||
           !human.rigid.valid()||!animal.rigid.valid()||!hull.valid())
            return LivingWaterReject::State;
        if(!std::isfinite(input.animal.effort)||!std::isfinite(input.animal.bend)||
           !PilotedSub::validInput(input.pilot))return LivingWaterReject::Input;
        auto admit=[&](const Swim3D& h,const PointTail& a,const PilotedSub& s,const std::optional<DynamicTail>& d){
            try{
                if(dynamicAnimal){
                    // Never pass the frozen PointTail placeholder to an old
                    // guard and silently certify an articulated actor.
                    if constexpr(requires{guard(std::as_const(human),std::as_const(*dynamicAnimal),std::as_const(hull),h,*d,s);}){
                        return d&&guard(std::as_const(human),std::as_const(*dynamicAnimal),std::as_const(hull),h,*d,s);
                    }else return false;
                }
                if constexpr(requires{guard(std::as_const(human),std::as_const(animal),std::as_const(hull),h,a,s);}){
                    return guard(std::as_const(human),std::as_const(animal),std::as_const(hull),h,a,s);
                }else return false;
            }catch(...){return false;}
        };
        if(!admit(human,animal,hull,dynamicAnimal))return LivingWaterReject::Geometry;
        auto w=water;auto f=flow;auto h=human;auto a=animal;auto s=hull;auto articulated=dynamicAnimal;
        LivingWaterReport report;
        auto anchor=passengerAnchor;
        if(input.passenger==PassengerAction::Detach){
            if(!anchor)return LivingWaterReject::Passenger;
            anchor.reset(); // current velocity is retained; no release kick
        }else if(input.passenger==PassengerAction::Attach){
            if(anchor||hullContact)return LivingWaterReject::Passenger;
            const Vec offset=h.rigid.body.position-s.rigid.body.position;
            const Vec local=inverseRotate(s.rigid.orientation,offset);
            const Vec relative=h.rigid.body.velocity-s.rigid.pointVelocity(offset);
            if(!finite(local)||!finite(relative)||length(local-PassengerPort)>.3||length(relative)>.25)
                return LivingWaterReject::Passenger;
            anchor=local; // keep the actual position, not the nominal port
        }else if(input.passenger!=PassengerAction::None)return LivingWaterReject::Input;
        if(anchor&&hullContact)return LivingWaterReject::Passenger;
        double wet{};
        if(anchor){
            // The exterior passenger still experiences passive water loads.
            // Attached synthetic strokes do not add propulsion.
            const auto loads=applyTrackedWaterLoads(h.rigid,w,area,{},{});
            if(!h.rigid.valid()||!std::isfinite(loads.wetFraction)||
                !finite(loads.hydrostaticImpulse)||!finite(loads.hydrostaticTorqueImpulse))
                return LivingWaterReject::Human;
        }else if(!trackedPhysicalTick(h,w,area,input.hands,input.sweep,report.humanWork,wet))return LivingWaterReject::Human;
        if(articulated){
            // Same collocated field exchange as the other reference actors.
            // Validate both segments' conservative ellipsoid envelopes,
            // including the distal fin, before and after the trial tick.
            auto supported=[&](){
                auto check=[&](const RigidSwimBody& b,double len){
                    const double major=len*.5;
                    const double radius=std::max(major,std::sqrt(3*b.body.volume/(4*Pi*major)));
                    if(!std::isfinite(radius)||radius<=0)return false;
                    for(unsigned corner=0;corner<8;++corner){
                        const Vec q=b.body.position+Vec{(corner&1)?radius:-radius,(corner&2)?radius:-radius,(corner&4)?radius:-radius};
                        if(!area.inside(q)||!w.sample(q))return false;
                    }
                    return true;
                };
                return check(articulated->torso,articulated->species.length-articulated->tailLength)&&
                    check(articulated->tail,articulated->tailLength);
            };
            if(!supported())return LivingWaterReject::Domain;
            report.articulatedAnimal=articulated->step(w,input.animal,Step);
            if(!report.articulatedAnimal.accepted)return LivingWaterReject::Animal;
            if(!supported())return LivingWaterReject::Domain;
            report.animalWork=report.articulatedAnimal.motorWork+report.articulatedAnimal.thrustWork;
        }else{
            const auto tail=a.step(w,input.animal,Step);
            if(!tail.advanced)return LivingWaterReject::Animal;
            report.animalWork=tail.positiveWork;
        }
        PilotReport pilot;
        if(!s.applyForces(w,input.pilot,pilot,Step))return LivingWaterReject::Hull;
        if(anchor){
            const auto joint=solveTrueAnchor(s.rigid,h.rigid,{*anchor,{},0.,0.,100.},.002,1e-8,Step);
            if(!joint.accepted||!s.rigid.advance(Step)||!h.rigid.advance(Step))
                return LivingWaterReject::Passenger;
            report.passengerGap=length(h.rigid.body.position-s.rigid.body.position-scalevr::rotate(s.rigid.orientation,*anchor));
            report.passengerImpulse=joint.impulseUsed;
            report.passengerLoss=-joint.kineticChange;
            if(!std::isfinite(report.passengerGap)||report.passengerGap>.002||
               !std::isfinite(report.passengerImpulse)||!std::isfinite(report.passengerLoss))
                return LivingWaterReject::Passenger;
        }else if(hullContact){
            report.hullContact=advanceRotatingBoxPlane(s.rigid,s.halfExtent,hullContact->plane,
                Step,hullContact->options);
            if(report.hullContact.status!=RotatingPlaneStatus::Accepted||
               report.hullContact.advanced!=Step)return LivingWaterReject::HullContact;
        }else if(!s.rigid.advance(Step))return LivingWaterReject::Hull;
        if(!s.valid())return LivingWaterReject::Hull;
        if(!admit(h,a,s,articulated))return LivingWaterReject::Geometry;
        report.pilotWork=pilot.positiveWork;
        const auto field=f.advance(w,Step,.04,16,pressureLimit);
        if(!field.accepted||field.advancedSeconds!=Step||!h.rigid.valid()||
           !a.rigid.valid()||!s.valid())return LivingWaterReject::Field;
        // This small reference domain has no cross-boundary handoff. Refuse
        // unsupported positions rather than silently sampling absent water.
        for(Vec p:{h.rigid.body.position,articulated?articulated->center():a.rigid.body.position,s.rigid.body.position})
            if(!area.inside(p)||!w.sample(p))return LivingWaterReject::Domain;
        report.divergence=field.after;
        auto total=ledger;
        ++total.committed;
        total.humanWork+=report.humanWork;total.animalWork+=report.animalWork;total.pilotWork+=report.pilotWork;
        total.peakDivergence=std::max(total.peakDivergence,report.divergence);
        const auto& contact=report.hullContact;
        total.anchorImpulse+=contact.anchorReaction;total.anchorAngularImpulse+=contact.anchorAngularReaction;
        total.contactEnergyChange+=contact.contactEnergyChange;
        total.rotationEnergyChange+=contact.rotationEnergyChange;
        total.peakHullPenetration=std::max(total.peakHullPenetration,contact.maxPenetration);
        total.contactImpulses+=contact.impulses;
        if(!std::isfinite(report.humanWork)||report.humanWork<0||
           !std::isfinite(report.animalWork)||report.animalWork<0||
           !std::isfinite(report.pilotWork)||report.pilotWork<0||
           !std::isfinite(report.divergence)||report.divergence<0||
           !std::isfinite(total.humanWork)||!std::isfinite(total.animalWork)||!std::isfinite(total.pilotWork)||
           !finite(total.anchorImpulse)||!finite(total.anchorAngularImpulse)||
           !std::isfinite(total.contactEnergyChange)||!std::isfinite(total.rotationEnergyChange)||
           !std::isfinite(total.peakHullPenetration))
            return LivingWaterReject::Telemetry;
        water=w;flow=f;human=h;animal=a;hull=s;dynamicAnimal=articulated;last=report;ledger=total;passengerAnchor=anchor;
        return LivingWaterReject::None;
    }
public:
    template<class Input>
    OceanClock::Result advance(std::chrono::nanoseconds elapsed,Input&& input,int pressureLimit=64){
        auto unrestricted=[](const auto&...){return true;};
        return advanceGuarded(elapsed,std::forward<Input>(input),unrestricted,pressureLimit);
    }
    template<class Input,class Guard>
    OceanClock::Result advanceGuarded(std::chrono::nanoseconds elapsed,Input&& input,Guard&& guard,int pressureLimit=64){
        return clock.advance(elapsed,[&](std::uint64_t tick,double){
            // A failed input provider must still pass through the clock's
            // normal rejected-tick accounting. Do not retry stale controls.
            LivingWaterInputs next;
            try{next=input(tick);}catch(...){
                lastReject=LivingWaterReject::Provider;++rejected;
                return OceanClock::TickDecision::Reject;
            }
            const auto reason=step(next,pressureLimit,guard);
            if(reason!=LivingWaterReject::None){lastReject=reason;++rejected;return OceanClock::TickDecision::Reject;}
            return OceanClock::TickDecision::Commit;
        });
    }
};
}

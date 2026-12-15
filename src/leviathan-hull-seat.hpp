#pragma once
#include "leviathan-piloted-sub.hpp"
#include "vr-rig.hpp"
#include "leviathan-contact-impulse.hpp"

namespace leviathan {
// A kinematic seat/reference-frame fixture, not a mass-coupled passenger.
// The caller owns whether the human is advanced as a swimmer or carried.
// Human supplies wet, swimmer.rigid and clearSamples(); native Quest uses
// TrackedSwimmer. No POSIX world/persistence dependency in this adapter.
// Coordinates: hull and swimmer in water-local metres; rig in world metres.
// Keep physical head/hand orientation independent of hull roll/pitch/yaw.
struct SeatTransitionReport {
    Vec passengerImpulse{},passengerSpinImpulse{};
};
struct PilotInputGate {
    bool armed=false;
    void reset(){armed=false;}
    PilotCommand update(PilotCommand input,bool focused,bool tracked,bool seated){
        if(!focused||!tracked||!seated||!PilotedSub::validInput(input)){reset();return {};}
        if(!armed){
            // Require neutral after boarding or an interruption; this
            // observation itself never generates thrust.
            armed=std::max({std::abs(input.surge),std::abs(input.sway),std::abs(input.heave),
                std::abs(input.pitch),std::abs(input.yaw),std::abs(input.roll)})<=.05;
            return {};
        }
        auto limit=[](double v){return std::clamp(v,-1.,1.);};
        return {limit(input.surge),limit(input.sway),limit(input.heave),
            limit(input.pitch),limit(input.yaw),limit(input.roll)};
    }
};
struct HullSeat {
    bool seated=false;
    Vec localAnchor{},lastAnchor{};
    PilotInputGate input;
    // Boarding does not teleport the passenger to the seat. The current
    // reachable point becomes its anchor; require a slow relative approach.
    static bool rigValid(const scalevr::TrackingRig& rig){
        return finite(rig.origin)&&std::isfinite(rig.yaw)&&rig.scale==1.;
    }
    template<class Human>
    bool board(const PilotedSub& hull,Human& human,scalevr::TrackingRig& rig,
               Vec seatLocal,bool focused,bool tracked,SeatTransitionReport& report){
        report={};
        auto& b=human.swimmer.rigid;
        if(seated||!focused||!tracked||!human.wet||!hull.valid()||!contactBodyValid(hull.rigid)||
           !b.valid()||!rigValid(rig)||!finite(seatLocal))return false;
        const Vec offset=b.body.position-hull.rigid.body.position;
        const Vec local=inverseRotate(hull.rigid.orientation,offset);
        const Vec v=hull.rigid.pointVelocity(offset);
        if(!finite(local)||!finite(v)||length(local-seatLocal)>.30||
           length(v-b.body.velocity)>.25)return false;
        const Vec impulse=(v-b.body.velocity)*b.body.mass;
        if(!finite(impulse))return false;
        // Constraint impulse is explicitly external to this proxy. The
        // hull does not yet include passenger mass or its reaction torque.
        report={impulse,b.angularMomentum*(-1.)};
        b.body.velocity=v;b.angularMomentum={};
        localAnchor=local;lastAnchor=b.body.position;seated=true;
        human.clearSamples();rig.turnInput.clear();input.reset();
        return true;
    }
    // Call once after a committed hull tick, not per eye. Move the tracking
    // origin only by the carried anchor's displacement, preserving actual
    // room-scale head motion and the player's yaw.
    template<class Human>
    bool carry(const PilotedSub& hull,Human& human,scalevr::TrackingRig& rig,
               SeatTransitionReport& report){
        report={};
        auto& b=human.swimmer.rigid;
        if(!seated||!hull.valid()||!contactBodyValid(hull.rigid)||!b.valid()||!rigValid(rig))return false;
        const Vec r=scalevr::rotate(hull.rigid.orientation,localAnchor);
        const Vec anchor=hull.rigid.body.position+r;
        const Vec v=hull.rigid.pointVelocity(r);
        const Vec origin=rig.origin+(anchor-lastAnchor);
        const Vec impulse=(v-b.body.velocity)*b.body.mass;
        if(!finite(anchor)||!finite(v)||!finite(origin)||!finite(impulse))return false;
        report={impulse,b.angularMomentum*(-1.)};
        rig.origin=origin;b.body.position=anchor;b.body.velocity=v;b.angularMomentum={};
        lastAnchor=anchor;
        return true;
    }
    // Exit at the actual carried point with the hull point velocity.
    // A caller-provided authoritative clearance check must allow the exit.
    // No artificial launch impulse, hull roll or stale stroke sample.
    template<class Human,class Clear>
    bool leave(const PilotedSub& hull,Human& human,scalevr::TrackingRig& rig,
               bool focused,bool tracked,Clear&& clear,SeatTransitionReport& report){
        report={};
        if(!seated||!focused||!tracked||!hull.valid()||!contactBodyValid(hull.rigid)||!rigValid(rig))return false;
        const Vec anchor=hull.rigid.body.position+scalevr::rotate(hull.rigid.orientation,localAnchor);
        if(!finite(anchor)||!clear(anchor))return false;
        if(!carry(hull,human,rig,report))return false;
        human.clearSamples();rig.turnInput.clear();input.reset();seated=false;
        return true;
    }
};
}

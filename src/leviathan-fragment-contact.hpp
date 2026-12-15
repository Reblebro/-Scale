#pragma once
#include "leviathan-cube-displacement.hpp"
#include "leviathan-contact-impulse.hpp"

namespace leviathan::structure {
// Reference consumer for the accepted W01 rigid advance and W05 contact
// solver. Explicit envelope: homogeneous upright unit cube, vertical motion,
// stationary flat ground, perfectly inelastic normal response. No horizontal
// friction, arbitrary orientation, dynamic pair or fluid contact claimed.
// The caller owns the clock and must establish canonical collision readiness.
struct VerticalContactReport {
    bool accepted{},contact{};
    Vec gravityImpulse{},anchorReaction{};
    double motionSeconds{},restSeconds{},contactKineticLoss{},gravityKickWork{};
};
template<class Ready>
VerticalContactReport advanceVerticalFragment(Fragment& fragment,const World& world,double dt,Ready&& ready){
    if(!std::isfinite(dt)||dt<=0||dt>Step||fragment.matter!=FullVolume||
       !fragmentDisplacement(fragment,0.)||fragment.rigid.angularMomentum!=Vec{}||
       !contactBodyValid(fragment.rigid))return {};
    const auto law=materialLaw(fragment.material);
    if(!law||!movableMaterial(fragment.material)||fragment.rigid.body.mass!=law->density)return {};
    auto next=fragment.rigid;
    const auto old=next.body;
    if(old.velocity.x!=0||old.velocity.z!=0||old.velocity.y>1e-12)return {};
    constexpr double size=1./.48,height=.48; // World::playerBox => unit cube
    const Vec feet=old.position-Vec{0,.5,0};
    // Gravity is applied exactly once. This is the shared semi-implicit
    // translation convention, not an additional independent integrator.
    const Vec gravityImpulse{0,-old.mass*Gravity*dt,0};
    next.body.velocity+=gravityImpulse/old.mass;
    const double wanted=next.body.velocity.y*dt;
    if(!finite(next.body.velocity)||!std::isfinite(wanted)||wanted>=0)return {};
    Box swept=World::playerBox(feet,size,height);swept.lo.y+=wanted;
    if(swept.lo.y<=0||swept.hi.y>=world.heightLimit()||swept.lo.x<=-2048||
       swept.hi.x>=2048||swept.lo.z<=-2048||swept.hi.z>=2048||
       !ready(swept)||world.overlaps(feet,size,height))return {};
    const double allowed=world.sweep(feet,size,1,wanted,height);
    if(!std::isfinite(allowed)||allowed>0||allowed<wanted)return {};
    VerticalContactReport report;
    report.gravityImpulse=gravityImpulse;
    report.gravityKickWork=next.energy()-fragment.rigid.energy();
    // World sweep includes a conservative 1e-7m skin. For this restricted
    // vertical floor fixture, that swept envelope is the contact boundary.
    // Do not classify an unrelated positive gap as penetration or snap pose.
    report.contact=allowed>wanted;
    report.motionSeconds=report.contact?allowed/next.body.velocity.y:dt;
    if(!std::isfinite(report.motionSeconds)||report.motionSeconds<0||
       report.motionSeconds>dt)return {};
    if(!next.advance(report.motionSeconds))return {};
    if(report.contact){
        const Vec point=next.body.position-Vec{0,.5,0};
        const auto contact=solveContact(next,nullptr,{point,{0,-1,0},0.,law->friction,0.,.2});
        if(!contact.accepted||std::abs(next.body.velocity.y)>1e-10||
           next.angularMomentum!=Vec{})return {};
        report.anchorReaction=contact.anchorReaction;
        report.contactKineticLoss=-contact.kineticChange;
        // Stationary remainder of the tick: no second gravity kick or pose
        // advance. Rest reaction is included in the full-tick impulse.
        report.restSeconds=dt-report.motionSeconds;
    }
    if(!contactBodyValid(next)||!std::isfinite(report.gravityKickWork)||
       !finite(report.anchorReaction)||!std::isfinite(report.contactKineticLoss)||
       world.overlaps(next.body.position-Vec{0,.5,0},size,height))return {};
    fragment.rigid=next;report.accepted=true;return report;
}
}

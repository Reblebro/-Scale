#pragma once
#include "leviathan-tail-intent.hpp"
#include "vr-residency.hpp"
namespace leviathan::behavior {
// Advisory interest only. W01/W02 own actor identity and physical residency.
// influence: extra caller-supplied radius, not a measured wake distance.
inline std::optional<scalevr::PhysicalInterest> actorInterest(
    const PointTail& animal,const Profile& profile,double horizon,double influence){
    if(!animal.rigid.valid()||!validProfile(profile)||
       !std::isfinite(animal.species.length)||animal.species.length<=0.||
       !std::isfinite(horizon)||horizon<0.||horizon>2.||
       !std::isfinite(influence)||influence<0.)return {};
    const double radius=std::max(profile.envelopeRadius,.5*animal.species.length)+influence;
    const Vec from=animal.rigid.body.position,to=from+animal.rigid.body.velocity*horizon;
    if(!std::isfinite(radius)||!finite(to))return {};
    auto request=scalevr::sweptInterest(from,to,radius,scalevr::PhysicalReason::Actor);
    if(!finite(request.swept.lo)||!finite(request.swept.hi))return {};
    return request;
}
}

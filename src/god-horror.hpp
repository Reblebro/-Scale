#pragma once
#include "math.hpp"

#include <algorithm>
#include <cmath>

// Original anatomy and motion language for "\"god.\"".
// The creature is a ruined human shape: one side of the skull has dropped,
// the jaw hangs slightly off its hinge, and the body stays far too still
// between short, uneven catches. These helpers are shared by the geometry
// builder, gameplay animation and portable tests.
namespace godhorror {
// Baked resting tilt of the skull (roll in the view plane). The baked mesh
// and the independently rotating eyes use this same transform.
inline constexpr double CranialCant=.118;
inline Vec cranialCant(Vec p){
    const double c=std::cos(CranialCant),s=std::sin(CranialCant);
    return {c*p.x-s*p.y,s*p.x+c*p.y,p.z};
}
// The mandible hangs off-centre and slightly slack even when at rest.
inline constexpr Vec RawJawHinge{.004,-.042,-.069};
inline Vec jawHinge(){return cranialCant(RawJawHinge);}
inline constexpr double RestGape=.032;
inline constexpr double RestShift=.008;

// A mostly quiet seven-second clock with three uneven, short catches. Each
// catch rises in about 75 ms, then decays. Output is bounded to [0,1].
inline double catchPulse(double t){
    if(!std::isfinite(t))return 0.;
    constexpr double cycle=7.3;
    const double c=t-std::floor(t/cycle)*cycle;
    const auto hit=[&](double at,double amount,double decay){
        const double d=c-at;
        if(d<0. || d>1.5)return 0.;
        const double rise=std::clamp(d/.075,0.,1.);
        const double attack=rise*rise*(3.-2.*rise);
        return amount*attack*std::exp(-std::max(0.,d-.075)*decay);
    };
    return hit(.85,.95,7.5)+hit(3.55,.52,9.)+hit(5.72,.78,7.5);
}
// The moment the creature fixes on the player: a short, tense lock that rises
// quickly and relaxes over roughly a second. Output is bounded to [0,1].
inline double lockPulse(double stareTime){
    if(!std::isfinite(stareTime) || stareTime<0.)return 0.;
    const double rise=std::clamp(stareTime/.14,0.,1.);
    return rise*std::exp(-std::max(0.,stareTime-.22)*2.4);
}
// 1 means "too still": the creature has stopped and is watching. Movement
// releases the body from the held posture.
inline double stillness(bool observed,double pace){
    const double calm=std::clamp(1.-pace,0.,1.);
    return std::clamp(calm*(observed?1.:.8),0.,1.);
}
// Slow downward chin tuck, tiny uneven drift, and a sudden catch. Returns
// radians added to the head pitch. The neck tuck reads clearly at 8-20 m.
inline double headNod(double t,bool observed,double pace){
    if(!std::isfinite(t))return 0.;
    const double s=stillness(observed,pace);
    return s*(-.052+.026*std::sin(t*.31+.7)+.012*std::sin(t*.13)+
        (.095+(observed?.025:0.))*catchPulse(t));
}
// Slack mouth breathing and small clenches, in radians. The caller negates
// this value to open the jaw in the existing hinged-head convention.
inline double jawGape(double t,bool observed,double pace){
    if(!std::isfinite(t))return 0.;
    const double s=stillness(observed,pace);
    const double breath=.5+.5*std::sin(t*.86+1.9);
    return s*((observed?.012:.022)*(.3+.7*breath)+
        (.016+(observed?.010:0.))*catchPulse(t+.22));
}
// A short, sudden head-yaw catch when the creature has the player in view.
inline double gazeCatch(double t,bool observed){
    if(!observed || !std::isfinite(t))return 0.;
    return .060*catchPulse(t+1.35);
}
// Secondary roll-like shoulder/neck drift expressed as a small pitch offset.
inline double headTilt(double t,bool observed,double pace){
    if(!std::isfinite(t))return 0.;
    const double s=stillness(observed,pace);
    return s*(.022*std::sin(t*.23+.9)+.045*catchPulse(t+.4));
}
// Shallow, ragged breath signal for idle contact poses.
inline double breath(double t){
    if(!std::isfinite(t))return 0.;
    return std::sin(t*1.03+.4*std::sin(t*.21));
}
}

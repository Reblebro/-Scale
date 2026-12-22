#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace goblin_social {
enum class Kind { None, Welcome, Deal, Decline };
struct Pose {double nod{},turn{},hand{};};
struct Gesture {
    double started{};
    Kind kind=Kind::None;
    void begin(Kind cue,double clock){kind=cue;started=clock;}
    void cancel(){kind=Kind::None;}

    Pose sample(double clock,int role,bool available=true) const{
        if(!available||kind==Kind::None||!std::isfinite(clock)||!std::isfinite(started))return {};
        const double age=clock-started;
        const double duration=kind==Kind::Welcome?(role==0?.68:role==1?.89:1.02):
            kind==Kind::Deal?.61:.62;
        if(age<=0.||age>=duration)return {};
        const double t=age/duration;
        const auto smooth=[](double x){x=std::clamp(x,0.,1.);return x*x*(3.-2.*x);};
        const double shape=smooth(t/.24)*smooth((1.-t)/.38);
        const double beat=std::sin(3.141592653589793*t);
        if(kind==Kind::Decline)
            return {-.045*shape,.19*shape*std::sin(t*12.566370614359172),0.};
        if(kind==Kind::Deal)
            return {.18*beat*beat,(role==2?.11:0.)*shape,role==1?0.:.36*shape};
        if(role==0)return {.165*beat*beat,0.,.40*shape};
        // The forager keeps both hands on equipment. Two smaller nods and
        // a visible head tilt make the response distinct without disarming it.
        if(role==1)return {.10*std::pow(std::sin(t*6.283185307179586),2),.115*shape,0.};
        return {.08*beat*beat,-.095*shape,.94*shape};
    }
};
inline std::string_view welcome(int role,int trust){
    constexpr std::array<std::string_view,3> New{{
        "Sentinel: Hands where I can see them.",
        "Forager: Something from the tall woods?",
        "Merchant: Set your wares down here."
    }};
    constexpr std::array<std::string_view,3> Known{{
        "Sentinel: I know those footsteps.",
        "Forager: Back from the tall woods?",
        "Merchant: Good to see a familiar face."
    }};
    return (trust>=3?Known:New)[std::clamp(role,0,2)];
}
}

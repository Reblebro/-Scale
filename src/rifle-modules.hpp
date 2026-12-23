#pragma once
// Fictional Pulse Rifle presentation and energy-module inventory.
// No new collision, targeting, damage or real-world firearm simulation.
#include "lifebloom-progression.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
namespace rifle_modules {
enum class Module { Optic, Resonance, Hydro };
struct Plan {std::string_view name,description;int price;};
inline constexpr std::array Plans{
    Plan{"Micro-Focus Optic","Closer view while aiming at tiny scale.",12},
    Plan{"Resonance Compensator","Faster visual pulse recovery.",16},
    Plan{"Hydro-Capacitor","Quicker submerged energy cycle.",18}
};
inline constexpr int Count=int(Plans.size());
enum class Result { Purchased,Enabled,Disabled,CampOnly,Credits,Unknown };
class Locker {
    unsigned owned_{},enabled_{};
    static unsigned bit(Module m){const int n=int(m);return n>=0&&n<Count?1u<<unsigned(n):0u;}
public:
    bool owned(Module m)const{return (owned_&bit(m))!=0;}
    bool enabled(Module m)const{return (enabled_&bit(m))!=0;}
    bool canChange(Module m,bool atCamp,const lifebloom::Progression& purse)const{
        return bit(m)&&atCamp&&(owned(m)||purse.balance()>=Plans[std::size_t(m)].price);
    }
    Result change(Module m,bool atCamp,lifebloom::Progression& purse){
        const unsigned b=bit(m);if(!b)return Result::Unknown;
        if(!atCamp)return Result::CampOnly;
        if(owned_&b){enabled_^=b;return enabled_&b?Result::Enabled:Result::Disabled;}
        if(!purse.spend(Plans[std::size_t(m)].price))return Result::Credits;
        owned_|=b;enabled_|=b;return Result::Purchased;
    }
    // Smooth purely visual projection multiplier. Camera aim/ray stays exact.
    double projection(double size,double aim)const{
        if(!enabled(Module::Optic)||!(size>0.)||!std::isfinite(size)||!std::isfinite(aim))return 1.;
        const double t=std::clamp(aim,0.,1.),tiny=std::clamp((1.-size)/.75,0.,1.);
        return 1.+.28*t*t*(3.-2.*t)*tiny;
    }
    double visualRecovery()const{return enabled(Module::Resonance)?5.5:4.;}
    double pulseCycle(double defaultSeconds,bool submerged)const{
        return defaultSeconds*(enabled(Module::Hydro)&&submerged?.78:1.);
    }
    void write(std::ostream& out)const{if(owned_)out<<"rifle_modules 1 "<<owned_<<" "<<enabled_<<'\n';}
    bool read(std::istream& in){
        unsigned v{},own{},on{};
        if(!(in>>v>>own>>on)||v!=1||own==0||own>=1u<<Count||(on&~own))return false;
        in>>std::ws;if(!in.eof()||in.bad())return false;
        owned_=own;enabled_=on;return true;
    }
};
}

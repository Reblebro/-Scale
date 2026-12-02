#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dread {
// Behavioral signal only. Damage, health and lifetime belong to the entity owner.
struct PressureResponse {
    double pressure{}, previousRage{}, rest{};
    std::uint32_t retreats{};
    void tick(double dt,double rage){
        if(!std::isfinite(dt) || dt<0 || !std::isfinite(rage))return;
        rage=std::clamp(rage,0.,1.);
        pressure=std::clamp(pressure*std::exp(-dt*.22)+3.*std::max(0.,rage-previousRage),0.,1.);
        previousRage=rage;
        rest=std::max(0.,rest-dt);
    }
    bool ready(bool aware,double range) const {
        return aware && range>=4 && range<=24 && pressure>=.62 && rest<=0;
    }
    void attempted(bool committed){
        rest=committed?12.+double(retreats%5)*1.7:2.5;
        if(committed){++retreats;pressure=0;}
    }
    double revealDelay() const {return 2.8+double(retreats%5)*.55;}
    double concealLimit() const {return revealDelay()+3.2;}
};
}

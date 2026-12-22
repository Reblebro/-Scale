#pragma once
#include "daylight.hpp"
#include <cstdint>

namespace fieldweather {
// Render-only climate driven by the existing play clock and seed. The
// integer harmonics share the renderer's 1200-second phase closure. Wind
// integration cannot reverse or jump at a front, even after save/reload.
inline constexpr double Period=1200.;
struct State {
    bool active{};
    double overcast{},moisture{},wind=1.,shift{};
    Vec direction{1,0,0};
};
inline State at(std::uint64_t seed,double time){
    const auto bias=[](std::uint64_t key){return 2.*Pi*double(mix(std::uint32_t(key^(key>>32)))&65535u)/65536.;};
    const double key=bias(seed^0x714db7a128dd90c3ULL),key2=bias(seed^0xbca831112eadc77fULL);
    const double phase=2.*Pi*std::remainder(time,Period)/Period;
    const double front=.50+.28*std::sin(phase*2.+key)+.18*std::sin(phase*3.-key2);
    const double overcast=solarcycle::smooth(.26,.80,front);
    const double main=2.*phase+key, gust=5.*phase+key2;
    const double shift=Period/(2.*Pi)*(.115*std::sin(main)+.026*std::sin(gust));
    const double wind=1.+.23*std::cos(main)+.13*std::cos(gust);
    const double bearing=key2+.33*std::sin(phase+key);
    return {true,overcast,.30+.64*solarcycle::smooth(.18,.80,front),wind,shift,
            {std::cos(bearing),0,std::sin(bearing)}};
}
inline double mist(const State& state,double day,Vec sun){
    if(!state.active)return 0.;
    const double morning=solarcycle::smooth(-.07,.16,sun.y)*(1.-solarcycle::smooth(.27,.49,sun.y));
    // Evening can still have mist, but dawn's Easterly elevation is
    // distinguished by the caller's solar direction and local humidity.
    return state.moisture*(.046+.31*morning*(.54+.46*solarcycle::smooth(-.20,.50,sun.x))+.036*day);
}
}

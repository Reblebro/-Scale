#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace gamepad {
// SDL2 gyroscope angular velocities are radians per second.
// A dead zone suppresses stationary sensor bias; exponential smoothing reduces
// hand tremor without letting stale movement accumulate across modes.
class GyroMotion {
    double pitchRate=0,yawRate=0;
public:
    struct Delta {double yaw=0,pitch=0;};
    void reset(){pitchRate=yawRate=0;}
    Delta step(const std::array<float,3>& rates,double dt,double sensitivity,bool enabled){
        if(!enabled || !std::isfinite(dt) || dt<=0 || dt>.15 ||
           !std::isfinite(sensitivity) || sensitivity<=0 ||
           !std::all_of(rates.begin(),rates.end(),[](float v){return std::isfinite(v);})){
            reset();return {};
        }
        const auto clean=[](double v){
            return std::abs(v)<.035?0.0:std::clamp(v,-7.0,7.0);
        };
        const double x=clean(rates[0]),y=clean(rates[1]);
        if(x==0 && y==0){reset();return {};}
        const double alpha=1-std::exp(-dt*24.0);
        pitchRate+=(x-pitchRate)*alpha;
        yawRate+=(y-yawRate)*alpha;
        // Y axis steers horizontal view, X axis vertical view.
        // Callers apply these deltas only within an explicit aim/inspect mode.
        return {-yawRate*dt*sensitivity,-pitchRate*dt*sensitivity};
    }
};
}

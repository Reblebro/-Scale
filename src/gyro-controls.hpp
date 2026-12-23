#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

namespace gamepad {
using GyroRates=std::array<float,3>;
inline bool finiteGyro(const GyroRates& v){
    return std::all_of(v.begin(),v.end(),[](float x){return std::isfinite(x);});
}
// Sensor timestamps, not render-frame duration, own angular integration.
// New SDL2 versions provide hardware microseconds; older ones use wrapping
// SDL event milliseconds. A discontinuity establishes a new baseline.
class GyroStream {
public:
    struct Sample {GyroRates rates{};double seconds=0;};
private:
    std::array<Sample,256> batch{};
    std::size_t count=0;
    std::uint64_t previousUs=0;
    std::uint32_t previousMs=0;
    bool anchored=false,overflow=false;
public:
    void beginFrame(){count=0;overflow=false;}
    void reset(){beginFrame();anchored=false;previousUs=0;previousMs=0;}
    bool push(const GyroRates& rates,std::uint32_t ms,std::uint64_t us=0){
        if(!finiteGyro(rates)){reset();return false;}
        double dt=0;
        if(anchored){
            if(us && previousUs){
                if(us==previousUs)return true;
                if(us<previousUs){
                    // A slightly late hardware packet must not move the
                    // integration anchor backwards and count motion twice.
                    if(previousUs-us<=150000u)return true;
                    // A large hardware clock reset starts a new batch. Do
                    // not steer using samples from before the discontinuity.
                    beginFrame();
                }else dt=double(us-previousUs)*1e-6;
            }else{
                const auto elapsed=std::uint32_t(ms-previousMs);
                // Serial arithmetic accepts wrap and rejects old events,
                // instead of treating their negative delta as a long gap.
                if(elapsed==0 || elapsed>=0x80000000u)return true;
                dt=double(elapsed)*.001;
            }
        }
        previousUs=us;previousMs=ms;anchored=true;
        if(dt>.15){beginFrame();return true;}
        if(dt<=0)return true;
        if(count==batch.size()){overflow=true;return true;}
        batch[count++]={rates,dt};
        return true;
    }
    std::span<const Sample> samples() const{
        return {batch.data(),overflow?std::size_t(0):count};
    }
};
class GyroMotion {
    std::array<double,3> bias{},sum{};
    double stationarySeconds=0;
    static constexpr double deadZone=.025;
public:
    struct Delta {double yaw=0,pitch=0,roll=0;};
    void reset(){bias={};sum={};stationarySeconds=0;}
    // Learn only when aim/inspection is inactive and the entire sensor is
    // close to stationary. Never learn deliberate aiming as stationary bias.
    void observe(const GyroRates& rates,double dt){
        if(!finiteGyro(rates) || !std::isfinite(dt) || dt<=0 || dt>.15 ||
           std::any_of(rates.begin(),rates.end(),[](float v){return std::abs(v)>.08f;})){
            sum={};stationarySeconds=0;return;
        }
        for(std::size_t i=0;i<3;++i)sum[i]+=double(rates[i])*dt;
        stationarySeconds+=dt;
        if(stationarySeconds>=.6){
            for(std::size_t i=0;i<3;++i)bias[i]=std::clamp(sum[i]/stationarySeconds,-.08,.08);
            sum={};stationarySeconds=0;
        }
    }
    Delta step(const GyroRates& rates,double dt,double sensitivity,bool enabled,
               bool invertYaw=false,bool invertPitch=false,double threshold=deadZone,bool invertRoll=false){
        if(!enabled || !finiteGyro(rates) || !std::isfinite(dt) || dt<=0 || dt>.15 ||
           !std::isfinite(sensitivity) || sensitivity<=0)return {};
        // SDL2 angular velocity is radians/second. The local X and Y axes
        // produce pitch and yaw; inversion is applied once at this boundary.
        // No render-rate-dependent filter or angular momentum after stopping.
        const auto clean=[threshold](double v){
            return std::abs(v)<std::clamp(threshold,.005,.18)?0.0:std::clamp(v,-7.0,7.0);
        };
        const double x=clean(double(rates[0])-bias[0]),y=clean(double(rates[1])-bias[1]);
        return {(invertYaw?1.0:-1.0)*y*dt*sensitivity,
                (invertPitch?1.0:-1.0)*x*dt*sensitivity,
                (invertRoll?1.0:-1.0)*clean(double(rates[2])-bias[2])*dt*sensitivity};
    }
};
}

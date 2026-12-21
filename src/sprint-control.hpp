#pragma once
#include <algorithm>
#include <cmath>

namespace input {
// A press latches sprint on. Another press never toggles it off.
// Neutral movement cancels it after 140 ms, enough to reject stick jitter.
class SprintLatch {
    bool previous=false,active=false,requireRelease=false;
    double still=0;
public:
    bool update(bool button,double magnitude,bool gameplay,double dt){
        if(!gameplay){reset();return false;}
        // A key carried through a pause or focus loss is not a new press.
        if(requireRelease){
            if(!button)requireRelease=false;
            return false;
        }
        if(button && !previous){active=true;still=0;}
        previous=button;
        if(!active)return false;
        const bool moving=std::isfinite(magnitude)&&magnitude>=.12;
        const double elapsed=std::isfinite(dt)?std::clamp(dt,0.,.10):0.;
        still=moving?0:still+elapsed;
        if(still>=.14){active=false;still=0;}
        return active && moving;
    }
    bool latched()const{return active;}
    void reset(){previous=active=false;requireRelease=true;still=0;}
};
}

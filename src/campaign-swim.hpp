#pragma once
#include "campaign-current.hpp"

// Kinematic campaign movement, not the Leviathan tank's fluid solver.
// The campaign owns terrain queries and collision; this owns only transient input response.
namespace campaign_swim {
struct State {
    Vec velocity{}; // body lengths per second at previousSize
    bool active{};
    double previousSize{};
    void reset(){*this={};}
};

template<class Wet,class Sweep,class Flow=campaign_water::Still>
bool advance(State& state,Vec& feet,double size,double height,double dt,Vec wish,
             double rise,bool brisk,double stepHeight,const Wet& wet,const Sweep& sweep,const Flow& flow={},double finPower=1.){
    if(!campaign_water::finite(feet)||!std::isfinite(size)||size<=0.||
       !std::isfinite(height)||height<=0.||!std::isfinite(size*height)){
        state.reset();
        return false;
    }
    if(!std::isfinite(dt)||dt<=0.)return state.active;
    // A stalled frame must not apply an arbitrarily large single swim step.
    dt=std::min(dt,1./30.);
    if(!campaign_water::finite(state.velocity))state.velocity={};
    if(!std::isfinite(rise))rise=0.;
    if(!std::isfinite(finPower))finPower=1.;
    if(!std::isfinite(stepHeight)||stepHeight<0.)stepHeight=0.;
    const auto wetted=[&](Vec at,double fraction){return wet(at+Vec{0,size*height*fraction,0});};
    // A held dive briefly uses the crouched hull before entering water.
    // Enter deeply enough that changing back to the standing swim hull on
    // the next step cannot bounce back out in the same pocket (.91*.71 >= 1.5*.43).
    constexpr double enter=.71,remain=.43;
    if(!wetted(feet,state.active?remain:enter)){state.reset();return false;}
    state.active=true;
    wish.y=0;
    if(!std::isfinite(wish.x))wish.x=0.;
    if(!std::isfinite(wish.z))wish.z=0.;
    const double largest=std::max(std::abs(wish.x),std::abs(wish.z));
    if(largest>1.)wish=wish/largest;
    const double magnitude=std::hypot(wish.x,wish.z);
    if(magnitude>1.)wish=wish/magnitude;
    // Keep world-current motion roughly size independent at swimming sizes,
    // but cap body-relative drift for the tiny scale tiers and their colliders.
    const Vec drift=campaign_water::bounded(flow(feet+Vec{0,size*height*remain,0}));
    const double strokeSpeed=(brisk?3.4:2.35)*std::clamp(finPower,1.,1.25);
    if(state.previousSize>0.&&state.previousSize!=size){
        const double scale=state.previousSize/size;
        // Growing must not multiply inherited world-space velocity. Shrinking
        // keeps direction but caps inherited speed so a tiny swimmer cannot
        // cross multiple body lengths before thrust has time to respond.
        const double lateral=std::hypot(state.velocity.x,state.velocity.z);
        if(lateral>0.){
            const double limit=strokeSpeed+campaign_water::MaxSpeed/std::max(size,.36);
            const double rescaled=std::min(lateral*scale,limit);
            state.velocity.x=(state.velocity.x/lateral)*rescaled;
            state.velocity.z=(state.velocity.z/lateral)*rescaled;
        }
        if(state.velocity.y!=0.)state.velocity.y=std::clamp(state.velocity.y*scale,-1.75,1.75);
    }
    state.previousSize=size;
    const Vec target=wish*strokeSpeed+Vec{0,std::clamp(rise,-1.,1.)*1.75,0}+
        drift/std::max(size,.36);
    constexpr double response=7.;
    const double blend=-std::expm1(-response*dt);
    Vec delta=(target*dt+(state.velocity-target)*(blend/response))*size;
    state.velocity=state.velocity+(target-state.velocity)*blend;
    const double epsilon=std::max(3e-10,size*2e-6);
    for(int axis:{0,2}){
        const double wanted=delta[axis];
        if(std::abs(wanted)<=epsilon)continue;
        double actual=sweep(feet,size,axis,wanted);
        const bool stroke=wish[axis]*wanted>epsilon;
        // A current or coasting velocity is not a deliberate bank exit.
        // Keep the torso in water rather than sliding the swimmer into air.
        if(!stroke&&actual!=0.){
            Vec next=feet;
            next[axis]+=actual;
            if(!wetted(next,remain)){
                double low=0.,high=1.;
                for(int i=0;i<12;++i){
                    const double t=(low+high)*.5;
                    next[axis]=feet[axis]+actual*t;
                    if(wetted(next,remain))low=t;
                    else high=t;
                }
                actual*=low;
            }
        }
        // Climb out of a low bank only when moving onto real ground. Don't
        // turn a wall or underwater obstruction into an automatic swim step.
        if(std::abs(wanted-actual)>epsilon && rise>=0 && stroke){
            Vec upper=feet;
            const double up=sweep(upper,size,1,stepHeight);
            if(up>epsilon){
                upper.y+=up;
                const double across=sweep(upper,size,axis,wanted);
                if(std::abs(across)>std::abs(actual)+epsilon){
                    upper[axis]+=across;
                    const double probe=up+size*.10;
                    const double down=sweep(upper,size,1,-probe);
                    upper.y+=down;
                    if(down>-probe+epsilon && !wetted(upper,remain)){
                        feet=upper;
                        state.reset();
                        return true; // the next grounded step owns the land motion
                    }
                }
            }
        }
        feet[axis]+=actual;
        if(std::abs(actual-wanted)>epsilon)state.velocity[axis]=0;
    }
    if(!wetted(feet,remain)){
        state.reset();return true; // one owner of displacement per step
    }
    double actual=sweep(feet,size,1,delta.y);
    if(actual>0 && !wetted(feet+Vec{0,actual,0},remain)){
        double low=0,high=actual;
        for(int i=0;i<12;++i){
            const double middle=(low+high)*.5;
            if(wetted(feet+Vec{0,middle,0},remain))low=middle;else high=middle;
        }
        actual=low;
    }
    feet.y+=actual;
    if(!wetted(feet,remain)){
        state.reset();return true; // left a water block through its underside
    }
    if(std::abs(actual-delta.y)>epsilon)state.velocity.y=0;
    return true;
}
}

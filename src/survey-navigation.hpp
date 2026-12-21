#pragma once
#include "math.hpp"
#include <algorithm>
#include <cmath>

namespace survey_nav {
enum class Turn { Ahead, Left, Right, Around, Here };
struct Steering { Turn turn; int degrees; };

inline Steering steer(Vec delta,double yaw){
    if(std::hypot(delta.x,delta.z)<=.30)return {Turn::Here,0};
    const double angle=std::remainder(std::atan2(delta.x,-delta.z)-yaw,2.*Pi);
    const auto degrees=int(std::lround(std::abs(angle)*180./Pi));
    if(degrees<=10)return {Turn::Ahead,degrees};
    if(degrees>=170)return {Turn::Around,degrees};
    return {angle<0?Turn::Left:Turn::Right,degrees};
}
struct Marker { double x,z; bool inside; };
struct Chart {
    double centerX{},centerZ{},half{8.};
    static Chart around(Vec player,double farthestTile){
        Chart c;
        c.half=std::clamp(farthestTile+6.,8.,64.);
        // Keep the start-centred overview until it would cut off the player.
        if(std::max(std::abs(player.x),std::abs(player.z))>=60.*32.){
            c.centerX=player.x/32.;
            c.centerZ=player.z/32.;
        }
        return c;
    }
    Marker locate(Vec p,double margin=0.) const{
        const double x=.5+(p.x/32.-centerX)/(2.*half);
        const double z=.5+(p.z/32.-centerZ)/(2.*half);
        const double m=std::clamp(margin,0.,.49);
        return {std::clamp(x,m,1.-m),std::clamp(z,m,1.-m),
                x>=m&&x<=1.-m&&z>=m&&z<=1.-m};
    }
    Marker route(Vec from,Vec destination,double margin) const{
        const auto target=locate(destination,margin);
        if(target.inside)return target;
        // Project the actual bearing from the player onto the frame; clipping
        // each axis independently would point all distant diagonals at corners.
        const auto origin=locate(from,margin);
        const double dx=(destination.x-from.x)/(64.*half);
        const double dz=(destination.z-from.z)/(64.*half);
        double scale=1.;
        if(dx>0.)scale=std::min(scale,(1.-margin-origin.x)/dx);
        if(dx<0.)scale=std::min(scale,(margin-origin.x)/dx);
        if(dz>0.)scale=std::min(scale,(1.-margin-origin.z)/dz);
        if(dz<0.)scale=std::min(scale,(margin-origin.z)/dz);
        return {std::clamp(origin.x+scale*dx,margin,1.-margin),
                std::clamp(origin.z+scale*dz,margin,1.-margin),false};
    }
};
}

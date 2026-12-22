#pragma once
#include "math.hpp"
#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <optional>

namespace survey_nav {
enum class Turn { Ahead, Left, Right, Around, Here };
struct Steering { Turn turn; int degrees; };

inline Steering steer(Vec delta,double yaw){
    if(!std::isfinite(delta.x)||!std::isfinite(delta.z)||!std::isfinite(yaw)||
       std::hypot(delta.x,delta.z)<=.30)return {Turn::Here,0};
    const double facing=std::remainder(yaw,2.*Pi);
    const double angle=std::remainder(std::atan2(delta.x,-delta.z)-facing,2.*Pi);
    const auto degrees=int(std::lround(std::abs(angle)*180./Pi));
    if(degrees<=10)return {Turn::Ahead,degrees};
    if(degrees>=170)return {Turn::Around,degrees};
    return {angle<0?Turn::Left:Turn::Right,degrees};
}
struct Marker { double x,z; bool inside; };
enum class Scale: unsigned { Overview, Area, Close };
inline Scale scaleStep(Scale s,int direction){
    return static_cast<Scale>(std::clamp(int(s)+std::clamp(direction,-1,1),0,2));
}
inline Scale nextScale(Scale s){return static_cast<Scale>((unsigned(s)+1u)%3u);}
struct Chart {
    double centerX{},centerZ{},half{8.};
    static Chart around(Vec player,double farthestTile){
        Chart c;
        const bool valid=std::isfinite(player.x)&&std::isfinite(player.z);
        const double playerTiles=valid?std::max(std::abs(player.x),std::abs(player.z))/32.:0.;
        const double bound=std::isfinite(farthestTile)?farthestTile:0.;
        c.half=std::clamp(std::max(bound,playerTiles)+6.,8.,64.);
        // Gradual panning preserves spatial context as the player walks out
        // of the starter overview. The player stays fully centered far away.
        if(valid){
            const double t=std::clamp((playerTiles-40.)/56.,0.,1.);
            const double pan=t*t*(3.-2.*t);
            c.centerX=player.x/32.*pan;
            c.centerZ=player.z/32.*pan;
        }
        return c;
    }
    Chart narrowed(Vec player,Scale view) const{
        if(view==Scale::Overview||!std::isfinite(player.x)||!std::isfinite(player.z))return *this;
        return {player.x/32.,player.z/32.,view==Scale::Area?4.:2.};
    }
    double widthMeters() const {return 64.*half;}
    double rulerMeters() const {
        const double span=widthMeters();
        return span<200.?16.:span<400.?32.:span<1000.?64.:span<2000.?128.:256.;
    }
    static double safeMargin(double margin){
        return std::isfinite(margin)?std::clamp(margin,0.,.49):0.;
    }
    Marker locate(Vec p,double margin=0.) const{
        if(!std::isfinite(p.x)||!std::isfinite(p.z))return {.5,.5,false};
        const double x=.5+(p.x/32.-centerX)/(2.*half);
        const double z=.5+(p.z/32.-centerZ)/(2.*half);
        const double m=safeMargin(margin);
        return {std::clamp(x,m,1.-m),std::clamp(z,m,1.-m),
                x>=m&&x<=1.-m&&z>=m&&z<=1.-m};
    }
    std::optional<Vec> groundAt(double x,double z) const{
        if(!std::isfinite(x)||!std::isfinite(z)||x<0.||z<0.||x>1.||z>1.)
            return {};
        return Vec{32.*(centerX+(x-.5)*2.*half),0.,
                   32.*(centerZ+(z-.5)*2.*half)};
    }
    Marker route(Vec from,Vec destination,double margin) const{
        margin=safeMargin(margin);
        if(!std::isfinite(from.x)||!std::isfinite(from.z)||
           !std::isfinite(destination.x)||!std::isfinite(destination.z))
            return {.5,.5,false};
        const auto target=locate(destination,margin);
        if(target.inside)return target;
        // Project the actual bearing from the player onto the frame; clipping
        // each axis independently would point all distant diagonals at corners.
        const auto origin=locate(from,margin);
        const double units=64.*half;
        const double dx=destination.x/units-from.x/units;
        const double dz=destination.z/units-from.z/units;
        double scale=1.;
        if(dx>0.)scale=std::min(scale,(1.-margin-origin.x)/dx);
        if(dx<0.)scale=std::min(scale,(margin-origin.x)/dx);
        if(dz>0.)scale=std::min(scale,(1.-margin-origin.z)/dz);
        if(dz<0.)scale=std::min(scale,(margin-origin.z)/dz);
        return {std::clamp(origin.x+scale*dx,margin,1.-margin),
                std::clamp(origin.z+scale*dz,margin,1.-margin),false};
    }
};
struct Waypoint {
    std::optional<Vec> point;
    static constexpr double Limit=1'000'000.;
    bool set(Vec p){
        if(!std::isfinite(p.x)||!std::isfinite(p.z)||std::abs(p.x)>Limit||std::abs(p.z)>Limit)return false;
        point=Vec{p.x,0.,p.z};
        return true;
    }
    void write(std::ostream& out) const{
        if(point)out<<"survey_waypoint 1 "<<point->x<<" "<<point->z<<'\n';
    }
    bool read(std::istream& in){
        int version{};
        Vec next{};
        if(!(in>>version>>next.x>>next.z)||version!=1)return false;
        in>>std::ws;
        return in.eof()&&!in.bad()&&set(next);
    }
};
}

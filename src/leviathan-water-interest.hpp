#pragma once
#include "leviathan-physics.hpp"
#include <span>
namespace leviathan {
// Requests already include full swept body extent and wake influence.
struct WaterInterestBounds {Vec lo,hi;};
enum class WaterInterestStatus {Ready,Shift,Invalid,TooLarge,NoOverlap};
struct WaterInterestPlan {
    WaterInterestStatus status=WaterInterestStatus::Invalid;
    std::array<int,3> cells{};
};
// Keep every requested bound inside the trilinear sample interval, with
// an optional cell halo. No camera input and no modification of fluid/body state.
inline WaterInterestPlan planWaterInterest(const LocalWater& water,
        std::span<const WaterInterestBounds> requests,double haloCells=1.){
    if(requests.empty()||!finite(water.origin)||!std::isfinite(water.cellSize)||
       water.cellSize<=0||!std::isfinite(haloCells)||haloCells<0||
       2*haloCells>=LocalWater::Side-1)return {};
    Vec lo=requests.front().lo,hi=requests.front().hi;
    for(const auto& b:requests){
        if(!finite(b.lo)||!finite(b.hi))return {};
        for(int a=0;a<3;++a){
            if(b.lo[a]>b.hi[a])return {};
            lo[a]=std::min(lo[a],b.lo[a]);hi[a]=std::max(hi[a],b.hi[a]);
        }
    }
    WaterInterestPlan out;out.status=WaterInterestStatus::Ready;
    const double left=.5+haloCells,right=LocalWater::Side-.5-haloCells;
    for(int a=0;a<3;++a){
        const double low=(lo[a]-water.origin[a])/water.cellSize;
        const double high=(hi[a]-water.origin[a])/water.cellSize;
        if(!std::isfinite(low)||!std::isfinite(high))return {};
        if(high-low>right-left)return {WaterInterestStatus::TooLarge,{}};
        const double minShift=std::ceil(high-right),maxShift=std::floor(low-left);
        if(minShift>maxShift)return {WaterInterestStatus::TooLarge,{}};
        const double minimum=std::max(minShift,double(1-LocalWater::Side));
        const double maximum=std::min(maxShift,double(LocalWater::Side-1));
        if(minimum>maximum)return {WaterInterestStatus::NoOverlap,{}};
        const int shift=static_cast<int>(std::clamp(0.,minimum,maximum));
        const double origin=water.origin[a]+shift*water.cellSize;
        const double minWorld=origin+left*water.cellSize,maxWorld=origin+right*water.cellSize;
        if(!std::isfinite(minWorld)||!std::isfinite(maxWorld)||
           lo[a]<minWorld||hi[a]>maxWorld||minWorld>=maxWorld)return {};
        out.cells[a]=shift;
        if(shift)out.status=WaterInterestStatus::Shift;
    }
    return out;
}
}

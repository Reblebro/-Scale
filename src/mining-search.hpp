#pragma once
// Bounded, allocation-free target selection for one-chip and connected mining.
// All callers validate local candidate positions before indexing StrokeFlags.
#include "world.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace miningsearch {

// For squared Euclidean distance, the nearest cell center is separable by
// axis. An exact tie chooses the lower coordinate, which preserves the old
// stable z/y/x scan order without examining all 125 candidates.
inline Cell nearestInFive(Cell anchor,Vec center){
    const auto closest=[](double coordinate,int base){
        return std::clamp(int(std::ceil(coordinate-base))-1,-2,2);
    };
    return anchor+Cell{closest(center.x,anchor.x),
                       closest(center.y,anchor.y),
                       closest(center.z,anchor.z)};
}

// A full connected stroke never leaves the 13^3 neighborhood of its anchor.
// Bits: 1=eligibility evaluated, 2=eligible, 4=visited by flood fill.
// Preserve all bits when recording another property of the same position.
class StrokeFlags {
    static constexpr int Radius=6,Side=2*Radius+1;
    std::array<std::uint8_t,Side*Side*Side> bits_{};
    static std::size_t index(Cell p,Cell anchor){
        const int x=p.x-anchor.x+Radius;
        const int y=p.y-anchor.y+Radius;
        const int z=p.z-anchor.z+Radius;
        return std::size_t((z*Side+y)*Side+x);
    }
public:
    template<class Predicate>
    bool eligible(Cell p,Cell anchor,Predicate&& predicate){
        auto& state=bits_[index(p,anchor)];
        if(!(state&1u))state|=std::uint8_t(predicate(p)?3u:1u);
        return (state&2u)!=0;
    }
    bool markSeen(Cell p,Cell anchor){
        auto& state=bits_[index(p,anchor)];
        if(state&4u)return false;
        state|=4u;
        return true;
    }
};
} // namespace miningsearch

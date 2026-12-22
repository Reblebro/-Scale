#pragma once

#include "math.hpp"

namespace goblingrounding {

// Preserve the old shallow-slope correction first. A newly placed voxel can
// also trap the guard under a ceiling, where a vertical sweep always returns
// zero. In that case look for nearby supported feet in the loaded terrain.
template <class Ready, class Overlaps, class Supported>
bool unstick(Vec& feet, double cell, Ready ready, Overlaps overlaps, Supported supported) {
    if (!ready(feet) || !overlaps(feet)) return false;
    for (double y : {.12, .25, .45, .75, 1.1}) {
        const auto candidate = feet+Vec{0,y*cell,0};
        if (!overlaps(candidate)) {
            feet=candidate;
            return true;
        }
    }
    constexpr Vec offsets[]={{1,0,0},{0,0,1},{-1,0,0},{0,0,-1},
                             {1,0,1},{-1,0,1},{-1,0,-1},{1,0,-1}};
    for (double radius : {.75, 1.5}) {
        for (const Vec offset : offsets) {
            const auto candidate=feet+offset*(radius*cell);
            if (ready(candidate) && !overlaps(candidate) && supported(candidate)) {
                feet=candidate;
                return true;
            }
        }
    }
    return false;
}

inline bool reachedFloor(double requested, double swept, double cell) {
    // Compare in body-relative units: a fine-tier 120Hz gravity step can be
    // smaller than the old absolute tolerance even when the sweep returns 0.
    return swept-requested>1e-7*cell;
}
}

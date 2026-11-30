// c++ -std=c++20 -Wall -Wextra -Werror -fsyntax-only -Isrc tests/goblin-city-masonry-syntax.cpp
// Compile all three real-world facet paths, without requiring an OpenGL context.
#include "goblin-city-surface.hpp"

void verifyGoblinCityMasonrySource(Geometry& geometry,const World& world,Cell anchor){
    goblincityart::originalMasonry(geometry,0);
    goblincityart::originalMasonry(geometry,1);
    goblincityart::originalMasonry(geometry,2);
    goblincityart::physicalMasonry(geometry,world,anchor,0);
    goblincityart::physicalMasonry(geometry,world,anchor,1);
    goblincityart::physicalMasonry(geometry,world,anchor,2);
    goblincityart::keepTrim(geometry);
}

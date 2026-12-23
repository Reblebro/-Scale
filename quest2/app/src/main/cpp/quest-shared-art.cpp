// Standalone Quest uses the same authored CPU mesh generation and no SDL/GL
// desktop renderer or audio mixer. Desktop also compiles these very definitions.
#include "render.hpp"
#include "geometry-art.inl"
#define SCALE_WITNESS_ART_ONLY
#include "atmosphere.cpp"

#pragma once
// The PICA's fragment lighting, as part of a fragment program: the same math as
// runtime/src/video/lighting.cpp, with only what a draw's setup uses.
#include "backend.h"

#include <array>
#include <cstdint>
#include <string>

namespace pica::gpu {

// what the program depends on (see lights.cpp); all zero without lighting
using Lights = std::array<uint32_t, 5>;
Lights latch_lights();
bool lights_sample(const Lights &l, int unit); // a texture for shadows or relief
bool lights_look_up(const Lights &l);          // any of the tables
// Whether the primary color comes out white wherever a surface faces, by the registers: Yo-kai Watch 2 has all of its scenery so
bool lights_are_white(const Lights &l);

// `row_of(table)`: where a lookup table is in the picture of all tables, as a texture coordinate
void latch_light_uniforms(const Lights &l, backend::Uniforms *u, float (*row_of)(int table));
// tables' names for row_of: 0-23, as in lighting_lut

// adds the statements that set `lit0` and `lit1`, the primary and secondary colors, from `quat`, `view` and
// the textures t0 to t2; and the names of the uniforms they use, each after a space
void light_source(const Lights &l, std::string *body, std::string *uniforms);

} // namespace pica::gpu

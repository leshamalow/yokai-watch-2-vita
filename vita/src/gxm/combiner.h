#pragma once
// The PICA's color combiner (TEV), fog and alpha test as a fragment program, with the lighting it may use. The 3DS has six fixed stages
// set up through registers; each setup the game uses becomes a small program of its own.
#include <array>
#include <cstdint>
#include <string>

#include "backend.h"
#include "lights.h"

namespace pica::gpu {

struct Combiner {
    std::array<uint32_t, 12> stage{}; // color then alpha of each: 3 sources, 3 operands, operation, scale
    uint32_t config = 0;              // see combiner.cpp
    Lights lights{};                  // all zero when no stage reads the lighting's colors
    auto operator<=>(const Combiner &) const = default;

    bool samples(int unit) const;
    bool fog() const { return config >> 26 & 1; }
    bool tables() const { return lights[0] || fog(); } // reads the picture of lookup tables
    bool filters_tables() const { return fog() && !lights_look_up(lights); } // the fog's alone, whose steps the GPU can go between itself
};
// from the registers; `units`: texture units that have a texture
Combiner latch_combiner(uint32_t units);
void latch_uniforms(const Combiner &c, backend::Uniforms *u, float (*row_of)(int table)); // row_of: see lights.h; 24 is the fog's
// `style`: for the test on alpha alone, no color; its alpha is known to be 1
enum Style : uint8_t { WHOLE = 0, ONLY_TEST = 1, COVERS = 2 };
std::string fragment_source(const Combiner &c, bool hlsl, uint8_t style = WHOLE);
// How the console's compiler is to be spoken to: colors in 16 bits, or all in 32 bits. It goes on to the latter, for all programs, when one
// isn't understood. It doesn't know tex2D<half4>, which would tell it to read textures in 16 bits too
extern int dialect;
constexpr int DIALECTS = 2;
// the least alpha that can come out of it, if it is at least `primary` for the vertices and `textures` for what is read from each unit
float least_alpha(const Combiner &c, const backend::Uniforms &u, float primary, const float textures[3]);

} // namespace pica::gpu

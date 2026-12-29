#pragma once
// The game's vertex programs on the Vita's GPU. The 3DS runs them from memory the game fills in; each one
// is translated to Cg the first time it is used. What can't be (jumps that depend on a vertex, mostly)
// stays with the interpreter in runtime/src/video/shader.cpp.
#include "video/internal.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace pica::gpu {

// a draw, before any vertex is looked at: what pica.cpp makes of the registers
struct ShapeDraw {
    struct Attribute {
        const uint8_t *data; // of vertex 0; null: the same value for all vertices
        uint32_t stride, type, count; // type: signed and unsigned bytes, 16 bits, floats
    } attributes[12];
    uint32_t attribute_count;
    const Vec4 *constant;    // values of those without data
    const uint8_t *indices;  // null: vertices `first` and on
    bool wide;               // 16-bit indices
    uint32_t first, count;
};

// what a translation depends on
struct ShapeKey {
    uint32_t program = 0, entry = 0, booleans = 0; // program: a hash of its code
    uint32_t loops[4] = {};
    std::array<uint8_t, 12> attributes{};          // 0: constant; else 1 + type and count - 1 as the registers have them
    uint8_t attribute_count = 0;
    uint32_t inputs[3] = {}, outputs[9] = {};      // register maps
    uint8_t options = 0;                           // DEPTH_CLAMP, BOUNDS
    auto operator<=>(const ShapeKey &) const = default;
};
enum : uint8_t { DEPTH_CLAMP = 1, BOUNDS = 2 }; // depths can leave 0 to 1; only a part of the target is drawn to

// The program's uniforms are backend::ShapeUniforms: c, the game's 96; f0 to f11, constant attributes; view, the
// scale and offset of x, then of y; range, those of the depth; bounds: left, right, bottom, top

struct Range {
    float low = 0, high = 0;
};
// The part of a program that a vertex's alpha and its first texture coordinates come from: enough to tell how far they reach for a whole
// model from how far its attributes do, without going through its vertices each time
struct Reach {
    struct Step {
        uint8_t op, to, mask; // to: o0 to o15, then r0 to r15; mask: of its components, x in the lowest bit
        struct {
            uint8_t reg, selector; // v0 to v15, r0 to r15, c0 to c95
            bool negative;
        } from[3];
    };
    std::vector<Step> steps;
    uint8_t outputs[4][2] = {};    // alpha, s and t (or a place's x, y, z and w): register and component
    int8_t attribute_of[16] = {};  // each input register's, or -1
    uint32_t attributes = 0;       // those that matter, one bit each
    bool known = false;
    bool straight = false;         // nothing but sums and products with uniforms: what is between two vertices comes to between what they do
};
struct Reached {
    Range alpha, s, t, fourth;
};
// `attributes`: from the least to the most each component is, for those that matter
Reached how_far(const Reach &reach, const Vec4 *uniforms, const Range attributes[12][4]);

// the Cg (or HLSL) source; empty if it can't be translated, and `why`
std::string shape_source(const ShapeKey &key, const ShaderSetup &program, bool hlsl, const char **why, Reach *reach = nullptr, Reach *place = nullptr); // place: of its position

} // namespace pica::gpu

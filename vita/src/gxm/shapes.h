#pragma once
// The game's vertex programs on the Vita's GPU. The 3DS runs them from memory the game fills in; each one
// is translated to Cg the first time it is used. What can't be (jumps that depend on a vertex, mostly)
// stays with the interpreter in runtime/src/video/shader.cpp.
#include "video/internal.h"

#include <array>
#include <cstdint>
#include <string>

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

// the Cg (or HLSL) source; empty if it can't be translated, and `why`
std::string shape_source(const ShapeKey &key, const ShaderSetup &program, bool hlsl, const char **why);

} // namespace pica::gpu

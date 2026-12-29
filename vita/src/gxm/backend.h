#pragma once
// What the renderer (renderer.cpp) asks of a GPU. Two versions: sceGxm on the console
// (backend_gxm.cpp), Direct3D 11 on a PC to test the rest (vita/tests/backend_d3d11.cpp).
//
// One thread at a time. An image that is drawn to or from since begin() may not be written, read or
// destroyed before end(); from then on these wait for the GPU themselves.
#include <cstdint>
#include <string>

namespace backend {

bool init();
// Cg on the console, HLSL on a PC: the differences a fragment program has to know about
extern const bool HLSL;
bool etc1(); // the GPU reads ETC1 textures itself
int take_failures(); // draws the GPU's library has refused, in part or altogether, since the last call

enum class Kind {
    Target,  // RGBA rows; the GPU can draw into it
    Texture, // RGBA in the GPU's own order (textures.h); width and height powers of two
    Etc1,    // the same for ETC1 blocks
    Table,   // rows of pairs of 16-bit floats, the first in the low half; never filtered
};
struct Image;
Image *create(Kind kind, int width, int height); // null: out of memory
void destroy(Image *image);
void is_of_screen(Image *image, int screen); // for the log: whose work it is to draw it
size_t room_left();                          // bytes, for images
int width(const Image *image);
int height(const Image *image);
// for the processor to write to; R in the lowest byte. `stride`: pixels from one row to the next (targets)
uint32_t *pixels(Image *image, int *stride);
uint32_t *unused_pixels(Image *image, int *stride); // the same, for a part of it nothing has used: at any time
void written(Image *image); // to be called when that is done
void read(Image *target, uint32_t *rows); // copies a target out: width * height pixels

// a depth buffer: 24 bits of depth, and stencil above
struct Depth;
Depth *create_depth(int width, int height);
void destroy(Depth *depth);
void write(Depth *depth, const uint32_t *rows); // width * height, row 0 at the top
void read(Depth *depth, uint32_t *rows);

struct Vertex {
    float position[4]; // clip space; y up; row 0 of a target is at the top
    float color[4];
    float tex0[3], tex1[2], tex2[2];
    float quat[4], view[3]; // for lighting
};
enum Wrap : uint8_t { CLAMP, REPEAT, MIRROR };
struct Sampler {
    Image *image = nullptr; // null: the program doesn't use this unit
    bool linear = false;
    Wrap s = CLAMP, t = CLAMP;
};
struct Uniforms { // each of four floats, by the names uniform_name() gives
    float k[6][4], buffer0[4], border[3][4], misc[4];
    float ambient[4], lut[7][4], light[8][7][4]; // lights.cpp
    float fog[4]; // its color, and its table's row
    float size[3][4]; // of the textures that have a border
};
constexpr int UNIFORMS = sizeof(Uniforms) / 16;
inline std::string uniform_name(int n) { // in the order above
    auto numbered = [](const char *name, int i) { return name + std::to_string(i); };
    if (n < 6) return numbered("k", n);
    if (n == 6) return "buffer0";
    if (n < 10) return numbered("border", n - 7);
    if (n == 10) return "misc";
    if (n == 11) return "ambient";
    if (n < 19) return numbered("lut", n - 12);
    if (n < 75) return numbered("l", (n - 19) / 7) + numbered("_", (n - 19) % 7);
    return n == 75 ? "fog" : numbered("size", n - 76);
}
constexpr int SAMPLERS = 4; // tex0 to tex2, luts
// for vertex programs: the direction that (0, 0, 1) is turned to
#define NORMAL_FROM_QUAT \
    "    float4 nq = oQuat / max(length(oQuat), 0.000001f);\n" \
    "    oNormal = float3(2.0f * (nq.x * nq.z + nq.y * nq.w), 2.0f * (nq.y * nq.z - nq.x * nq.w), 1.0f - 2.0f * (nq.x * nq.x + nq.y * nq.y));\n"
struct StencilTest { // `reference` compared with what is there; what each result does to it: the PICA's numbers, 0: nothing
    bool on = false;
    uint8_t compare = 1, reference = 0, mask = 0xFF, write_mask = 0;
    uint8_t fails = 0, too_deep = 0, passes = 0;
    bool operator==(const StencilTest &) const = default;
};
struct DepthTest { // the PICA's comparison numbers; 1: always
    uint8_t compare = 1;
    bool write = false;
    StencilTest stencil = {};
};
struct Output { // the PICA's own numbers (BLEND_FUNC register)
    bool blend = false;
    uint32_t blend_func = 0;
    uint8_t mask = 0xF; // R, G, B, A from the lowest bit
    bool operator==(const Output &) const = default;
    auto operator<=>(const Output &) const = default;
};

// a vertex program and how its inputs are laid out
struct Shape;
struct Attribute { // named a0, a1...
    uint8_t number, stream, offset;
    uint8_t type, count; // as the PICA has them: signed and unsigned bytes, 16 bits, floats; 1 to 4 of them, not scaled
};
// False: its program is still being compiled, on another thread, and shape() would have to wait
bool shape_ready(const std::string &source);
Shape *shape(const std::string &source, const Attribute *attributes, int count, const uint8_t *strides, int streams); // null if it can't
struct ShapeUniforms { // by these names: c, f0 to f11, view, range, bounds (shapes.h)
    float c[96][4], f[12][4], view[4], range[4], bounds[4];
};
struct ShapeInput {
    const uint8_t *streams[12]; // copied
    uint32_t vertices;
    const uint16_t *indices; // of triangles, copied
    uint32_t count;
};
// the same, kept for later draws with this shape's streams
struct Mesh;
Mesh *mesh(const ShapeInput &input, const Shape *shape); // null: no room left, until
void forget_meshes();                                    // all of them; between scenes
enum class Cull : uint8_t { None, KeepClockwise, KeepCounterclockwise }; // as seen on the picture

struct Program;
bool program_ready(const std::string &source); // as shape_ready
bool same_depths(); // a triangle drawn again in the same picture is found exactly where it was, by the comparison "equal"
// null if it can't be made; kept forever. `shape`: the vertex program it goes with, null for draw()'s own
Program *program(const std::string &source, const Output &output, Shape *shape = nullptr);

// what the target and the depth buffer (or null) hold is kept, unless `clear` gives a depth (0 to 1) to
// start from
void begin(Image *target, Depth *depth = nullptr, const float *clear = nullptr, uint8_t clear_stencil = 0);
void draw(Program *program, const Sampler samplers[SAMPLERS], const Uniforms &uniforms, const Vertex *vertices, uint32_t count,
          DepthTest test = {}, Cull cull = Cull::None);
void draw(Program *program, const Sampler samplers[SAMPLERS], const Uniforms &uniforms, Shape *shape, const ShapeUniforms &shape_uniforms,
          const ShapeInput &input, DepthTest test, Cull cull);
void draw(Program *program, const Sampler samplers[SAMPLERS], const Uniforms &uniforms, Shape *shape, const ShapeUniforms &shape_uniforms,
          const Mesh *mesh, DepthTest test, Cull cull);
void end();

} // namespace backend

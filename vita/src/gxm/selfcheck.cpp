// Draws chosen at random, by the GPU and by the software rasterizer, compared: the same on the console,
// where it tells whether sceGxm does what this code expects, and on a PC, where it checks this code.
#include "renderer.h"

#include "log.h"
#include "memory.h"
#include "video/gpu/gpu.h"
#include "video/internal.h"
#include "video/pica.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace pica {
uint8_t *phys(uint32_t paddr, uint32_t size);
extern uint32_t vs_version, vs_length; // pica.cpp
}

namespace pica::gpu {
namespace {
uint32_t seed = 1;
uint32_t random(uint32_t n) {
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % n;
}
template <size_t N> uint32_t one_of(const uint32_t (&v)[N]) { return v[random(N)]; }

uint32_t to_f24(float f) {
    uint32_t bits;
    std::memcpy(&bits, &f, 4);
    if (f == 0) return 0;
    return (bits >> 31) << 23 | (((bits >> 23 & 0xFF) - 64) & 0x7F) << 16 | (bits >> 7 & 0xFFFF);
}

constexpr uint32_t PICTURE = 0x18000000, PICTURE_SIZE = 64, TEXTURES = 0x18100000, DEPTHS = 0x18080000;

// one or two lights with their tables, set up at random
void lights() {
    regs[LIGHTING_OFF] = 0, regs[LIGHTING_NUM_LIGHTS] = random(2), regs[LIGHTING_PERMUTATION] = 0x31;
    uint32_t config = one_of({0, 1, 2, 3, 4, 5, 6, 7, 8});
    regs[LIGHTING_CONFIG0] = config << 4 | random(2) << 2 | random(2) << 3 | random(2) << 27;
    regs[LIGHTING_CONFIG1] = (random(4) ? 0xFFu : 0u) << 24 | random(128) << 16 | (random(3) ? 0xFFu : 0u) << 8 | 0xFF;
    regs[LIGHTING_AMBIENT] = random(60) << 20 | random(60) << 10 | random(60);
    regs[LIGHTING_LUT_ABS] = random(2) ? 0 : 0x2222222, regs[LIGHTING_LUT_SCALE] = 0;
    for (int shift = 0; shift < 28; shift += 4) regs[LIGHTING_LUT_INPUT] |= random(5) << shift;
    for (uint32_t n : {1u, 3u}) {
        uint32_t *r = &regs[LIGHT0 + 0x10 * n];
        for (int c = 0; c < 4; c++) r[c] = random(c == 3 ? 50 : 200) << 20 | random(c == 3 ? 50 : 200) << 10 | random(c == 3 ? 50 : 200);
        r[4] = one_of({0x3800, 0xB400, 0x3C00}) | one_of({0x3400, 0xB800, 0x3C00}) << 16, r[5] = one_of({0x3C00, 0x3A00});
        r[6] = random(0x800) | random(0x800) << 16, r[7] = 0x700, r[9] = random(16);
        r[10] = 0x3D000, r[11] = 0x3D000; // 0.25 and 0.25
    }
    for (auto &table : lighting_lut) { // smooth: a curve of some power
        uint32_t slope = 4 + random(12), start = random(1000);
        for (uint32_t i = 0; i < 256; i++) table[i] = std::min(start + ((i + 128) & 255) * slope, 4095u) | (slope / 2) << 12;
    }
    lighting_lut_version++;
}

void stage(uint32_t base, uint32_t sources, uint32_t operands, uint32_t operations, uint32_t scale) {
    regs[base] = sources, regs[base + 1] = operands, regs[base + 2] = operations;
    regs[base + 3] = random(0x10000) << 16 | random(0x10000), regs[base + 4] = scale;
}

constexpr uint32_t VERTICES = 0x180C0000, COMMANDS = 0x180D0000;

// the vertex program of check_shapes: a matrix, a color scaled by a constant found through an index, and
// texture coordinates that depend on a comparison
void load_program() {
    auto two = [](uint32_t op, uint32_t to, uint32_t a, uint32_t index, uint32_t b, uint32_t descriptor) {
        return op << 26 | to << 21 | index << 19 | a << 12 | b << 7 | descriptor;
    };
    constexpr uint32_t R = 0x10, C = 0x20, DP4 = 0x02, ADD = 0x00, MUL = 0x08, MOVA = 0x12, MOV = 0x13;
    const uint32_t code[13] = {
        two(DP4, R, C + 0, 0, 0, 1), two(DP4, R, C + 1, 0, 0, 2), two(DP4, R, C + 2, 0, 0, 3), two(DP4, R, C + 3, 0, 0, 4),
        two(MOVA, 0, 3, 0, 0, 1),
        two(MUL, 1, C + 4, 1, 1, 0),                                             // o1 = c[4 + a0.x] * v1
        0x2Eu << 26 | 2 << 24 | 2 << 21 | (C + 6) << 12 | 0 << 7 | 0,            // c6 < v0 ?
        two(MUL, R + 1, C + 8, 0, 2, 0),
        0x28u << 26 | 1 << 25 | 2 << 22 | 10 << 10 | 1,                          // if x
        two(MOV, 2, R + 1, 0, 0, 0),
        two(ADD, 2, C + 7, 0, R + 1, 0),                                         // else
        two(MOV, 0, R, 0, 0, 0), 0x22u << 26};
    std::copy(code, code + 13, vs.code);
    constexpr uint32_t XYZW = 0x1B << 5 | 0x1B << 14 | 0x1B << 23;
    const uint32_t masks[5] = {15, 8, 4, 2, 1};
    for (int i = 0; i < 5; i++) vs.swizzle[i] = XYZW | masks[i];
    vs.b = 0, vs_version++, vs_length = std::max(vs_length, 13u);
}

// The vertex programs' way in: draws from the game's memory, through a command list, by both
bool check_shapes(int draws) {
    static ShaderSetup saved;
    saved = vs;
    load_program();
    int wrong = 0;
    for (int n = 0; n < draws; n++) {
        seed = uint32_t(n) * 15485863u + 3u;
        std::fill(regs, regs + REG_COUNT, 0u);
        constexpr uint32_t SIZE = PICTURE_SIZE, BYTES = SIZE * SIZE * 4;
        regs[COLOR_ADDR] = PICTURE >> 3, regs[FB_DIM] = SIZE | (SIZE - 1) << 12, regs[COLOR_WRITE_ALLOW] = 0xF, regs[DEPTH_COLOR_MASK] = 0xF00;
        regs[LIGHTING_OFF] = 1, regs[DEPTHMAP_ENABLE] = 1, regs[LOGIC_OP] = 3, regs[CULL_MODE] = uint32_t(n) % 3;
        regs[VIEWPORT_WIDTH] = regs[VIEWPORT_HEIGHT] = to_f24(SIZE / 2);
        if (n % 4 == 1) regs[VIEWPORT_WIDTH] = regs[VIEWPORT_HEIGHT] = to_f24(20), regs[VIEWPORT_XY] = 8 | 12 << 16; // cuts at its edges
        regs[TEX_CONFIG] = 1, regs[TEX0_DIM] = 64 | 64 << 16, regs[TEX0_ADDR] = TEXTURES >> 3, regs[TEX0_PARAM] = 6 | 2 << 8 | 2 << 12;
        for (uint32_t b : {0x0C0u, 0x0C8u, 0x0D0u, 0x0D8u, 0x0F0u, 0x0F8u}) stage(b, 0x000F000F, 0, 0, 0);
        stage(0x0C0, 0x00300030, 0, 0x00010001, 0); // color x texture
        if (n % 5 == 2) {
            regs[TEV_BUFFER_CONFIG] = 5, regs[FOG_COLOR] = 0x3090F0, regs[DEPTH_SCALE] = to_f24(-1.0f);
            for (uint32_t i = 0; i < 128; i++) fog_lut[i] = (i * 16) << 13 | 16;
        }
        if (n % 2) {
            regs[DEPTH_ADDR] = DEPTHS >> 3, regs[DEPTH_FORMAT] = 3, regs[DEPTH_STENCIL_READ_ALLOW] = regs[DEPTH_STENCIL_WRITE_ALLOW] = 0xF;
            regs[DEPTH_COLOR_MASK] |= 1 | 4 << 4 | 1 << 12, regs[DEPTH_SCALE] = to_f24(n % 8 == 3 ? -1.6f : -1.0f); // at times past 1
        }
        uint8_t *picture = phys(PICTURE, BYTES), *texels = phys(TEXTURES, BYTES), *depth = phys(DEPTHS, BYTES), *data = phys(VERTICES, 4096), *list = phys(COMMANDS, 256);
        if (!picture || !texels || !depth || !data || !list) return false;

        // three arrays or one, of floats, 16 or 8 bits; and a fourth input that is the same for all
        uint32_t position = random(2) ? 3 : 2, color = random(2) ? 1 : 3, texture = one_of({0, 2, 3}), parts = random(2) ? 3 : 1;
        const uint32_t type[3] = {position, color, texture}, size[4] = {1, 1, 2, 4}, count[3] = {3, color == 1 && random(2) ? 3u : 4u, 2};
        regs[ATTR_BASE] = VERTICES >> 3, regs[ATTR_FORMAT_HI] = 8u << 16 | 3u << 28, regs[VS_INPUT_CONFIG] = 3, regs[VS_INPUT_MAP_LO] = 0x3210;
        for (uint32_t i = 0; i < 3; i++) regs[ATTR_FORMAT_LO] |= (type[i] | (count[i] - 1) << 2) << (4 * i);
        uint32_t offset[3], stride[3], at = 0;
        for (uint32_t i = 0; i < 3; i++) {
            at = (at + size[type[i]] - 1) & ~(size[type[i]] - 1);
            offset[i] = at, at += size[type[i]] * count[i];
            if (parts == 3) stride[i] = (size[type[i]] * count[i] + 1) & ~1u, offset[i] = 1024 * i, at = 0; // not always a multiple of 4
        }
        if (parts == 1) stride[0] = stride[1] = stride[2] = (at + 3) & ~3u;
        for (uint32_t i = 0; i < parts; i++) {
            uint32_t *r = &regs[ATTR_LOADER + 3 * i];
            r[0] = parts == 3 ? offset[i] : 0, r[1] = parts == 3 ? i : 0x210, r[2] = stride[i] << 16 | (parts == 3 ? 1u : 3u) << 28;
        }
        const float unit[4] = {100, 200, 1000, 1}; // what stands for 1 in each type
        for (uint32_t v = 0; v < 9; v++) {
            const float value[3][4] = {{float(v % 3) - 1, float(v / 3) - 1, float(v % 2)}, {float(random(200)) / 200, float(random(200)) / 200, float(random(200)) / 200, 1},
                                       {float(v % 3) * 0.5f, float(v / 3) * 0.4f}};
            for (uint32_t i = 0; i < 3; i++)
                for (uint32_t c = 0; c < count[i]; c++) {
                    float f = value[i][c] * unit[type[i]];
                    uint8_t *to = data + offset[i] + v * stride[i] + c * size[type[i]];
                    if (type[i] == 3) std::memcpy(to, &f, 4);
                    else if (type[i] == 2) store16(to, uint32_t(int(f)));
                    else *to = uint8_t(int(f));
                }
        }
        // the matrix: a little larger than the viewport, tilted; at times partly behind the eye
        float p = 1 / unit[position], tilt = n % 5 == 0 ? 1.4f : 0.3f;
        const Vec4 matrix[4] = {{{1.2f * p, 0.2f * p, 0, 0}}, {{-0.2f * p, 1.1f * p, 0, 0}}, {{-0.5f * tilt * p, 0, -0.05f * p, -0.4f}}, {{tilt * p, 0, 0, 1}}};
        std::copy(matrix, matrix + 4, vs.f);
        float shade = 1 / unit[color], t = 1 / unit[texture];
        vs.f[4] = {{0, 0, 0, 0}}, vs.f[5] = {{shade, shade, shade, count[1] == 3 ? 1.0f : shade}}, vs.f[6] = {{0.4f * unit[position], 0, 0, 0}};
        vs.f[7] = {{0.25f, 0.1f, 0, 0}}, vs.f[8] = {{t, t, t, t}};
        regs[VS_OUTPUT_MASK] = 7, regs[VS_OUTPUT_COUNT] = 3;
        regs[VS_OUTPUT_MAP] = 0x03020100, regs[VS_OUTPUT_MAP + 1] = 0x0B0A0908, regs[VS_OUTPUT_MAP + 2] = 0x1F1F0D0C;

        // a grid of triangles, a strip or a fan; 8 or 16-bit indices, or none
        static constexpr uint8_t GRID[24] = {0, 1, 3, 3, 1, 4, 1, 2, 4, 4, 2, 5, 3, 4, 6, 6, 4, 7, 4, 5, 7, 7, 5, 8}, STRIP[6] = {0, 3, 1, 4, 2, 5}, FAN[6] = {4, 0, 1, 2, 5, 8};
        uint32_t topology = uint32_t(n) % 4 % 3, indexed = random(4), used = topology ? 6 : 24;
        const uint8_t *order = topology == 0 ? GRID : topology == 1 ? STRIP : FAN;
        bool wide = random(2);
        for (uint32_t i = 0; i < used; i++) wide ? store16(data + 3072 + 2 * i, order[i]) : void(data[3072 + i] = order[i]);
        regs[PRIMITIVE_CONFIG] = topology << 8, regs[INDEX_BUFFER] = 3072 | uint32_t(wide) << 31, regs[VERTEX_COUNT] = indexed ? used : 6, regs[VERTEX_OFFSET] = indexed ? 0 : 3;
        std::vector<uint32_t> words;
        auto write = [&](uint32_t reg, uint32_t value) { words.push_back(value), words.push_back(reg | 0xF0000); };
        uint32_t one = to_f24(1);
        write(FIXED_ATTR_INDEX, 3), write(FIXED_ATTR_DATA, one << 8), write(FIXED_ATTR_DATA + 1, 0), write(FIXED_ATTR_DATA + 2, one); // (1, 0, 0, 1)
        write(PRIMITIVE_RESTART, 1), write(indexed ? DRAW_INDEXED : DRAW_ARRAYS, 1);
        std::memcpy(list, words.data(), words.size() * 4);

        for (uint32_t i = 0; i < BYTES; i++) texels[i] = uint8_t(128 + (i >> 7)), picture[i] = 0x50, depth[i] = i % 4 == 2 ? 0x90 : 0;
        std::vector<uint32_t> setup(regs, regs + REG_COUNT);
        std::vector<uint8_t> before(picture, picture + BYTES), depth_before(depth, depth + BYTES);
        invalidate(mem::VRAM_BASE, 0x110000);
        start(Mode::On);
        run_command_list(mem::VRAM_BASE + (COMMANDS - PICTURE), uint32_t(words.size() * 4));
        Report r = take_report(true);
        before_cpu_read(mem::VRAM_BASE, BYTES);
        std::vector<uint8_t> ours(picture, picture + BYTES);
        std::copy(before.begin(), before.end(), picture), std::copy(depth_before.begin(), depth_before.end(), depth);
        std::copy(setup.begin(), setup.end(), regs);
        start(Mode::Off);
        run_command_list(mem::VRAM_BASE + (COMMANDS - PICTURE), uint32_t(words.size() * 4));
        start(Mode::On);
        int bad = 0, worst = 0, drawn = 0;
        for (uint32_t i = 0; i < SIZE * SIZE; i++) {
            int d = 0;
            for (uint32_t c = 1; c < 4; c++) d = std::max(d, std::abs(int(ours[4 * i + c]) - int(picture[4 * i + c])));
            bad += d > 14, worst = std::max(worst, d), drawn += picture[4 * i + 3] != 0x50;
        }
        if (bad * 100 < int(SIZE * SIZE) * 6 && r.shapes == 1) continue;
        wrong++;
        LOG("self-check, shape %d: %s, %d%% of pixels off, %d at worst, %d%% drawn: types %u %u %u, %u arrays of strides %u %u %u, topology %u, %s, cull %u, viewport %x, depth %x",
            n, r.shapes ? "differs" : "not by the GPU", bad * 100 / int(SIZE * SIZE), worst, drawn * 100 / int(SIZE * SIZE), type[0], type[1], type[2], parts, stride[0], stride[1],
            stride[2], topology, !indexed ? "no indices" : wide ? "16-bit indices" : "8-bit indices", regs[CULL_MODE], regs[VIEWPORT_XY], regs[DEPTH_SCALE]);
    }
    vs = saved, vs_version++;
    LOG("self-check: %d of %d shapes agree", draws - wrong, draws);
    return wrong * 5 <= draws;
}

// Two draws after one another with different tests, over a stencil buffer of 8 by 8 squares: colors, depths and
// the stencil itself compared
bool check_stencil(int draws) {
    int wrong = 0;
    constexpr uint32_t SIZE = PICTURE_SIZE, BYTES = SIZE * SIZE * 4;
    uint8_t *picture = phys(PICTURE, BYTES), *depth = phys(DEPTHS, BYTES);
    if (!picture || !depth) return false;
    for (int n = 0; n < draws; n++) {
        seed = uint32_t(n) * 32452843u + 5u;
        std::fill(regs, regs + REG_COUNT, 0u);
        regs[COLOR_ADDR] = PICTURE >> 3, regs[FB_DIM] = SIZE | (SIZE - 1) << 12, regs[COLOR_WRITE_ALLOW] = 0xF, regs[DEPTH_COLOR_MASK] = 0xF00;
        regs[LIGHTING_OFF] = 1, regs[DEPTHMAP_ENABLE] = 1, regs[LOGIC_OP] = 3, regs[VIEWPORT_WIDTH] = regs[VIEWPORT_HEIGHT] = to_f24(SIZE / 2);
        regs[DEPTH_ADDR] = DEPTHS >> 3, regs[DEPTH_FORMAT] = 3, regs[DEPTH_STENCIL_READ_ALLOW] = regs[DEPTH_STENCIL_WRITE_ALLOW] = 0xF;
        regs[DEPTH_SCALE] = to_f24(-1.0f);
        for (uint32_t b : {0x0C0u, 0x0C8u, 0x0D0u, 0x0D8u, 0x0F0u, 0x0F8u}) stage(b, 0x000F000F, 0, 0, 0);
        stage(0x0C0, 0, 0, 0, 0);                                        // the vertices' color
        if (n % 3 == 2) regs[ALPHA_TEST] = 1 | 6 << 4 | 128 << 8;        // what this leaves out doesn't touch the stencil
        for (uint32_t i = 0; i < SIZE * SIZE; i++) {
            uint32_t block = i >> 6, z = 0x300000 + block * 0x18000; // as in the other checks, by 8 by 8 tiles
            picture[4 * i] = picture[4 * i + 1] = picture[4 * i + 2] = picture[4 * i + 3] = 0x50;
            depth[4 * i] = uint8_t(z), depth[4 * i + 1] = uint8_t(z >> 8), depth[4 * i + 2] = uint8_t(z >> 16);
            depth[4 * i + 3] = uint8_t(block % 5 == 0 ? 0 : block % 5 == 1 ? 1 : block % 5 == 2 ? 0x80 : block % 5 == 3 ? 0xFF : block);
        }
        bool filled = n % 4 == 3; // all the same, by a fill, which the GPU does itself when it starts to draw
        uint32_t fill = one_of({1, 0, 0x80}) << 24 | 0x600000;
        for (uint32_t i = 0; i < SIZE * SIZE && filled; i++) std::memcpy(depth + 4 * i, &fill, 4);
        std::vector<uint8_t> before(picture, picture + BYTES), depth_before(depth, depth + BYTES);
        invalidate(mem::VRAM_BASE, 0x110000);
        if (filled) start(Mode::On), memory_fill(mem::VRAM_BASE + (DEPTHS - PICTURE), mem::VRAM_BASE + (DEPTHS - PICTURE) + BYTES, fill, 2 << 8);
        uint32_t tests[2], changes[2], masks[2], colors[2];
        for (int i = 0; i < 2; i++) {
            tests[i] = 1 | (n < 8 ? uint32_t(n) : random(8)) << 4 | one_of({0xFF, 0xFF, 0x0F, 0x81}) << 8 | one_of({0, 1, 0x80, 0xFF, 7}) << 16 | one_of({0xFF, 0xFF, 0x7F, 0x03}) << 24;
            changes[i] = random(8) | random(8) << 4 | random(8) << 8;
            masks[i] = (random(3) ? 0xF00u : 0u) | 1 | one_of({1, 4, 6}) << 4 | random(2) << 12;
            colors[i] = random(4);
        }
        auto draw = [&](Mode m) {
            for (int i = 0; i < 2; i++) {
                start(m);
                regs[STENCIL_TEST] = tests[i], regs[STENCIL_OP] = changes[i], regs[DEPTH_COLOR_MASK] = masks[i], regs[COLOR_WRITE_ALLOW] = colors[i] ? 0xF : 0;
                Vertex v[4] = {};
                for (int k = 0; k < 4; k++) {
                    float *a = v[k].a, reach = i ? 0.75f : 1.0f; // the second a little smaller
                    a[POS] = k & 1 ? reach : -reach, a[POS + 1] = k & 2 ? reach : -reach, a[POS + 2] = -0.2f - 0.2f * float(k), a[POS + 3] = 1;
                    a[COLOR] = i ? 0.9f : 0.2f, a[COLOR + 1] = 0.1f + 0.2f * float(k), a[COLOR + 2] = 0.6f, a[COLOR + 3] = 0.3f + 0.2f * float(k);
                }
                pica::begin_draw();
                pica::draw_triangle(v[0], v[1], v[2]), pica::draw_triangle(v[2], v[1], v[3]);
                pica::end_draw();
                flush_draws();
            }
        };
        gpu::begin_list();
        draw(Mode::On);
        Report r = take_report(true);
        before_cpu_read(mem::VRAM_BASE, BYTES), before_cpu_read(mem::VRAM_BASE + (DEPTHS - PICTURE), BYTES);
        std::vector<uint8_t> ours(picture, picture + BYTES), depth_ours(depth, depth + BYTES);
        std::copy(before.begin(), before.end(), picture), std::copy(depth_before.begin(), depth_before.end(), depth);
        draw(Mode::Off);
        start(Mode::On);
        int bad = 0, bad_stencil = 0, bad_depth = 0, changed = 0;
        for (uint32_t i = 0; i < SIZE * SIZE; i++) {
            int d = 0;
            for (uint32_t c = 0; c < 4; c++) d = std::max(d, std::abs(int(ours[4 * i + c]) - int(picture[4 * i + c])));
            bad += d > 14, bad_stencil += depth_ours[4 * i + 3] != depth[4 * i + 3], bad_depth += std::abs(int(depth_ours[4 * i + 2]) - int(depth[4 * i + 2])) > 1;
            changed += depth[4 * i + 3] != depth_before[4 * i + 3];
        }
        if (std::max({bad, bad_stencil, bad_depth}) * 100 < int(SIZE * SIZE) * 6 && r.gpu_draws == 2) continue;
        wrong++;
        LOG("self-check, stencil %d%s: %d of 2 draws by the GPU; %d%% of colors, %d%% of stencils and %d%% of depths off, %d%% changed; tests %08x %03x %04x, %08x %03x %04x, alpha %x", n, filled ? ", filled" : "", r.gpu_draws,
            bad * 100 / int(SIZE * SIZE), bad_stencil * 100 / int(SIZE * SIZE), bad_depth * 100 / int(SIZE * SIZE), changed * 100 / int(SIZE * SIZE), tests[0], changes[0], masks[0],
            tests[1], changes[1], masks[1], regs[ALPHA_TEST]);
    }
    LOG("self-check: %d of %d stencils agree", draws - wrong, draws);
    return wrong * 10 <= draws;
}

} // namespace

Check self_check(int draws) {
    if (!start(Mode::On)) return {};
    struct Counting { // the reports of the others would take the counts away
        Counting() { checking = true; }
        ~Counting() { checking = false; }
    } counting;
    std::vector<uint32_t> saved(regs, regs + REG_COUNT), saved_fog(fog_lut, fog_lut + 128), saved_tables(&lighting_lut[0][0], &lighting_lut[0][0] + 24 * 256);
    static constexpr uint32_t PASS[3] = {0x000F000F, 0, 0};
    static constexpr uint32_t STAGES[6] = {0x0C0, 0x0C8, 0x0D0, 0x0D8, 0x0F0, 0x0F8};
    static constexpr uint32_t BLENDS[8] = {0x76760000, 0x01010000, 0x11160000, 0x17170000, 0x04040000, 0x16160002, 0x00000404, 0x71160000};
    static constexpr uint32_t SIDES[4] = {8, 16, 32, 64};
    int wrong = 0, wrong_lit = 0, lit = 0, solid = 0, wrong_solid = 0;
    for (int n = 0; n < draws; n++) {
        seed = uint32_t(n) * 7919u + 17u; // each can be drawn again alone
        std::fill(regs, regs + REG_COUNT, 0u);
        uint32_t format = n < 16 ? 0 : one_of({FB_RGBA8, FB_RGB8, FB_RGB565, FB_RGB5A1, FB_RGBA4});
        regs[COLOR_ADDR] = PICTURE >> 3, regs[FB_DIM] = PICTURE_SIZE | (PICTURE_SIZE - 1) << 12;
        regs[COLOR_FORMAT] = format << 16, regs[COLOR_WRITE_ALLOW] = 0xF, regs[DEPTH_COLOR_MASK] = 0xF00, regs[LIGHTING_OFF] = 1;
        regs[VIEWPORT_WIDTH] = regs[VIEWPORT_HEIGHT] = to_f24(PICTURE_SIZE / 2), regs[DEPTHMAP_ENABLE] = 1;
        regs[LOGIC_OP] = 3;
        // the first 28 go through the texture formats, two shapes each; then everything at once
        uint32_t w = one_of(SIDES), h = n % 2 ? one_of(SIDES) : w, texture = n < 28 ? uint32_t(n) / 2 : random(14);
        if (n < 28 && n % 2) w = SIDES[n / 2 % 4], h = SIDES[(n / 2 + 1 + n / 8) % 4];
        regs[TEX_CONFIG] = 1, regs[TEX0_DIM] = h | w << 16, regs[TEX0_ADDR] = TEXTURES >> 3, regs[TEX0_FORMAT] = texture;
        bool linear = n >= 28 && random(2);
        uint32_t s = n < 28 ? 0 : one_of({0, 1, 2, 3}), t = n < 28 ? 0 : one_of({0, 1, 2, 3});
        regs[TEX0_PARAM] = (linear ? 6u : 0u) | t << 8 | s << 12, regs[TEX0_BORDER] = random(0x10000) << 16 | random(0x10000);
        for (uint32_t b : STAGES) stage(b, PASS[0], PASS[1], PASS[2], 0);
        if (n < 28) {
            stage(STAGES[0], 0x00030003, 0, 0, 0);
        } else {
            uint32_t programs = seed;
            seed = uint32_t(n) % 12 * 31u + 5u; // few programs: each takes the console a tenth of a second the first time
            uint32_t count = 1 + random(3);
            for (uint32_t i = 0; i < count; i++) {
                static constexpr uint32_t SOURCES[5] = {0, 3, 0xD, 0xE, 0xF};
                uint32_t src = 0, op = 0;
                for (int k = 0; k < 3; k++) {
                    src |= SOURCES[random(i ? 5 : 4)] << (4 * k) | SOURCES[random(i ? 5 : 4)] << (16 + 4 * k);
                    op |= one_of({0, 1, 2, 3, 4, 5, 8, 9, 12, 13}) << (4 * k) | random(8) << (12 + 4 * k);
                }
                stage(STAGES[i], src, op, one_of({0, 1, 2, 3, 4, 5, 6, 8, 9}) | one_of({0, 1, 2, 3, 4, 5, 8, 9}) << 16, random(3) | random(3) << 16);
            }
            regs[TEV_BUFFER_CONFIG] = random(256) << 8;
            regs[ALPHA_TEST] = random(3) ? 0 : 1 | (2 + random(6)) << 4 | 128 << 8;
            seed = programs;
        }
        bool lighted = n >= 40 && n % 2;
        if (lighted) { // the colors of the lighting, in place of whatever the first stages had
            seed = uint32_t(n) % 16 * 53u + 7u;
            for (uint32_t b : STAGES) stage(b, PASS[0], PASS[1], PASS[2], 0);
            stage(STAGES[0], 0x00030231, 0, random(2) ? 1 : 0x8, 0); // lit color x texture (+ highlights)
            lights();
            seed = uint32_t(n) * 104729u, lit++;
        }
        uint32_t depth_format = one_of({0, 2, 3}), depth_bytes = PICTURE_SIZE * PICTURE_SIZE * (depth_format == 0 ? 2 : depth_format == 3 ? 4 : 3);
        if (n >= 40 && n % 3) {
            regs[DEPTH_ADDR] = DEPTHS >> 3, regs[DEPTH_FORMAT] = depth_format;
            regs[DEPTH_STENCIL_READ_ALLOW] = regs[DEPTH_STENCIL_WRITE_ALLOW] = 0xF;
            regs[DEPTH_COLOR_MASK] |= 1 | (1 + random(7)) << 4 | random(2) << 12;
            regs[DEPTH_SCALE] = to_f24(-1.0f), regs[DEPTH_OFFSET] = 0;
        }
        regs[TEV_BUFFER_COLOR] = random(0x10000) << 16 | random(0x10000);
        bool foggy = n >= 40 && n % 5 < 2;
        if (foggy) { // a curve, thicker from one end of the depths or the other
            regs[TEV_BUFFER_CONFIG] = (regs[TEV_BUFFER_CONFIG] & ~7u) | 5 | random(2) << 16, regs[FOG_COLOR] = random(0x10000) << 8 | random(256);
            regs[DEPTH_SCALE] = to_f24(-1.0f);
            uint32_t start = random(700), slope = 2 + random(9);
            for (uint32_t i = 0; i < 128; i++) fog_lut[i] = std::min(start + i * slope, 2047u) << 13 | (start + i * slope < 2047 ? slope : 0);
        }
        if (n >= 28 && random(3)) regs[COLOR_OP] = 0x100, regs[BLEND_FUNC] = BLENDS[random(8)];
        if (n >= 28 && !random(4)) regs[SCISSOR_MODE] = 3, regs[SCISSOR_MIN] = 5 | 11 << 16, regs[SCISSOR_MAX] = 50 | 44 << 16;
        if (n >= 28 && !random(4)) regs[DEPTH_COLOR_MASK] = (1 + random(15)) << 8;

        // smooth pictures: the two renderers may place an edge one pixel apart, which noise would magnify
        uint32_t bytes = PICTURE_SIZE * PICTURE_SIZE * fb_bpp(format);
        uint8_t *picture = phys(PICTURE, bytes), *texels = phys(TEXTURES, 64 * 64 * 4);
        if (!picture || !texels) return {};
        for (uint32_t i = 0; i < bytes; i++) picture[i] = uint8_t(0x40 + (i / fb_bpp(format) >> 6) * 2);
        for (uint32_t i = 0; i < 64 * 64 * 4; i++) texels[i] = uint8_t(random(256));
        if (n >= 28)
            for (uint32_t i = 0; i < 64 * 64 * 4; i++) texels[i] = uint8_t((i >> 6) * 37);
        uint8_t *depth = phys(DEPTHS, 64 * 64 * 4);
        if (!depth) return {};
        for (uint32_t i = 0; i < PICTURE_SIZE * PICTURE_SIZE; i++) { // a slope, which the draw's own depth crosses
            uint32_t v = 0x300000 + (i >> 6) * 0x18000, bpp = depth_bytes / (PICTURE_SIZE * PICTURE_SIZE);
            if (bpp == 2) v >>= 8;
            for (uint32_t k = 0; k < bpp; k++) depth[i * bpp + k] = uint8_t(v >> (8 * k));
        }
        std::vector<uint8_t> depth_before(depth, depth + depth_bytes);
        invalidate(mem::VRAM_BASE + (DEPTHS - PICTURE), 64 * 64 * 4);
        invalidate(mem::VRAM_BASE, bytes), invalidate(mem::VRAM_BASE + (TEXTURES - PICTURE), 64 * 64 * 4);
        std::vector<uint8_t> before(picture, picture + bytes);

        float corner[4][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}, scale = n < 28 ? 1.0f : 0.5f + float(random(5)) * 0.5f;
        Vertex v[4] = {};
        for (int i = 0; i < 4; i++) {
            float *a = v[i].a, pw = n >= 28 && n % 3 == 0 ? 1.0f + float(i) * 0.4f : 1.0f; // some in perspective
            a[POS] = corner[i][0] * pw, a[POS + 1] = corner[i][1] * pw, a[POS + 2] = -0.5f * pw, a[POS + 3] = pw;
            for (int k = 0; k < 4; k++) a[COLOR + k] = float(random(256)) / 255.0f;
            float turn = float(i) * 0.25f - 0.4f; // the surface is rounded, and seen from in front
            a[QUAT] = 0.3f * turn, a[QUAT + 1] = turn, a[QUAT + 2] = 0.1f, a[QUAT + 3] = 0.9f;
            for (int k = 0; k < 4 && n % 3 == 1 && i % 2; k++) a[QUAT + k] = -a[QUAT + k]; // the same direction, written the other way
            a[VIEW] = corner[i][0], a[VIEW + 1] = corner[i][1], a[VIEW + 2] = 3.0f;
            if (regs[DEPTH_ADDR] || foggy) a[POS + 2] = (-0.2f - 0.2f * float(i)) * pw;
            a[TEX0] = float(corner[i][0] + 1) * 0.5f * scale - (n < 28 ? 0 : 0.2f), a[TEX0 + 1] = float(corner[i][1] + 1) * 0.5f * scale;
        }
        auto draw = [&] {
            pica::begin_draw();
            pica::draw_triangle(v[0], v[1], v[2]), pica::draw_triangle(v[2], v[1], v[3]);
            pica::end_draw();
            flush_draws();
        };
        gpu::begin_list();
        start(Mode::On);
        draw();
        Report r = take_report(true);
        before_cpu_read(mem::VRAM_BASE, bytes);
        if (regs[DEPTH_ADDR]) before_cpu_read(mem::VRAM_BASE + (DEPTHS - PICTURE), depth_bytes);
        std::vector<uint8_t> ours(picture, picture + bytes), depth_ours(depth, depth + depth_bytes);
        std::copy(before.begin(), before.end(), picture), std::copy(depth_before.begin(), depth_before.end(), depth);
        start(Mode::Off);
        draw();
        start(Mode::On);

        int bad = 0, worst = 0;
        long long sum = 0;
        for (uint32_t i = 0; i < PICTURE_SIZE * PICTURE_SIZE; i++) {
            Rgba x = fb_decode(format, &ours[i * fb_bpp(format)]), y = fb_decode(format, &picture[i * fb_bpp(format)]);
            int d = std::max({std::abs(x.r - y.r), std::abs(x.g - y.g), std::abs(x.b - y.b), std::abs(x.a - y.a)});
            bad += d > (format == FB_RGBA8 || format == FB_RGB8 ? 14 : 34), worst = std::max(worst, d), sum += d;
        }
        int bad_depth = 0;
        if (regs[DEPTH_ADDR]) {
            uint32_t bpp = depth_bytes / (PICTURE_SIZE * PICTURE_SIZE);
            for (uint32_t i = 0; i < PICTURE_SIZE * PICTURE_SIZE; i++) {
                int x = depth_ours[i * bpp + bpp - (bpp == 4 ? 2 : 1)], y = depth[i * bpp + bpp - (bpp == 4 ? 2 : 1)]; // the highest 8 bits
                bad_depth += std::abs(x - y) > 1;
            }
        }
        bool fine = std::max(bad, bad_depth) * 100 < int(PICTURE_SIZE * PICTURE_SIZE) * 6 && r.gpu_draws == 1;
        if (!fine && lighted) wrong_lit++;
        if (lighted || foggy || regs[DEPTH_ADDR]) solid++, wrong_solid += !fine;
        if (!fine) {
            wrong++;
            LOG("self-check %d: %s, %d%% of pixels off, by %.1f on average, %d at worst: target %u, texture %u %ux%u %s wrap %u %u, blend %08x, alpha %x, "
                "mask %x, stage %08x %08x %08x; depth %x of format %u, %d%% off; %s %08x %08x inputs %08x, fog %u",
                n, r.gpu_draws ? "differs" : "not drawn by the GPU", bad * 100 / int(PICTURE_SIZE * PICTURE_SIZE), double(sum) / (PICTURE_SIZE * PICTURE_SIZE), worst,
                format, texture, w, h, linear ? "linear" : "nearest", s, t, regs[COLOR_OP] ? regs[BLEND_FUNC] : 0, regs[ALPHA_TEST],
                regs[DEPTH_COLOR_MASK] >> 8 & 15, regs[STAGES[0]], regs[STAGES[0] + 1], regs[STAGES[0] + 2], regs[DEPTH_ADDR] ? regs[DEPTH_COLOR_MASK] & 0x1071 : 0,
                regs[DEPTH_FORMAT], bad_depth * 100 / int(PICTURE_SIZE * PICTURE_SIZE), lighted ? "lights" : "no light", regs[LIGHTING_CONFIG0], regs[LIGHTING_CONFIG1],
                regs[LIGHTING_LUT_INPUT], foggy ? 1 + (regs[TEV_BUFFER_CONFIG] >> 16 & 1) : 0u);
        }
    }
    bool shapes = check_shapes(std::max(draws / 4, 20)), stencil = check_stencil(std::max(draws / 4, 20));
    std::copy(saved.begin(), saved.end(), regs), std::copy(saved_fog.begin(), saved_fog.end(), fog_lut);
    std::copy(saved_tables.begin(), saved_tables.end(), &lighting_lut[0][0]), lighting_lut_version++;
    if (uint8_t *p = phys(PICTURE, 0x110000)) std::memset(p, 0, 0x110000);
    invalidate(mem::VRAM_BASE, 0x110000);
    take_report(true);
    LOG("self-check: %d of %d draws agree (%d of the %d with lights, depth or fog)", draws - wrong, draws, solid - wrong_solid, solid);
    return {(wrong - wrong_solid) * 5 <= draws - solid, wrong_solid * 5 <= solid, shapes, stencil};
}

} // namespace pica::gpu

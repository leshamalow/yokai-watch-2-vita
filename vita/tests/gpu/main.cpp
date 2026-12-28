// A test card for the Vita's GPU: an application of its own, with no game in it. Draws eight panels
// with vita/src/gxm, reads them back and compares them with what they should be, then measures how
// fast the GPU is at what the game needs. The results are the eight squares under the panels (green:
// right, red: wrong, grey: not available on this console) and ux0:data/clockwork/gpu_test.txt.
//
// Start-up that fails leaves a dark red screen; the text file says why. A button press quits.
#include "gxm/device.h"

#include "log.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

extern "C" {
int _newlib_heap_size_user = 32 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
unsigned int _pthread_stack_default_user = 256 * 1024;
}

namespace {
using namespace gxm;

const char *VERTEX = R"(
void main(float3 aPosition, float4 aColor, float2 aTexcoord, uniform float4 transform[4],
          out float4 oPosition : POSITION, out float4 oColor : COLOR0, out float2 oTexcoord : TEXCOORD0) {
    float4 p = float4(aPosition, 1.0f);
    oPosition = float4(dot(transform[0], p), dot(transform[1], p), dot(transform[2], p), dot(transform[3], p));
    oColor = aColor;
    oTexcoord = aTexcoord;
})";
const char *COLORED = R"(
float4 main(float4 color : COLOR0) : COLOR { return color; })";
const char *TEXTURED = R"(
float4 main(float4 color : COLOR0, float2 at : TEXCOORD0, uniform sampler2D picture) : COLOR { return tex2D(picture, at) * color; })";

struct Vertex {
    float x, y, z;
    uint32_t color; // R in the lowest byte
    float u, v;
};
constexpr uint32_t rgba(int r, int g, int b, int a = 255) { return uint32_t(r) | uint32_t(g) << 8 | uint32_t(b) << 16 | uint32_t(a) << 24; }
constexpr uint32_t WHITE = rgba(255, 255, 255);

SceGxmVertexProgram *vertex_prog;
SceGxmFragmentProgram *colored, *colored_blend, *textured, *textured_blend;
const SceGxmProgramParameter *transform;

// vertices are written once per frame into one of a few regions, in turn
constexpr uint32_t MAX_VERTICES = 16384, REGIONS = 4, MAX_INDICES = 32768;
Vertex *vertices;
uint16_t *indices;
uint32_t vertex_at = 0, region = 0;

int target_w = WIDTH, target_h = HEIGHT;
bool depth_test = false;

void use(SceGxmFragmentProgram *program, const SceGxmTexture *texture = nullptr) {
    sceGxmSetVertexProgram(context(), vertex_prog);
    sceGxmSetFragmentProgram(context(), program);
    if (texture) sceGxmSetFragmentTexture(context(), 0, texture);
    auto func = depth_test ? SCE_GXM_DEPTH_FUNC_LESS_EQUAL : SCE_GXM_DEPTH_FUNC_ALWAYS;
    auto write = depth_test ? SCE_GXM_DEPTH_WRITE_ENABLED : SCE_GXM_DEPTH_WRITE_DISABLED;
    sceGxmSetFrontDepthFunc(context(), func), sceGxmSetBackDepthFunc(context(), func);
    sceGxmSetFrontDepthWriteEnable(context(), write), sceGxmSetBackDepthWriteEnable(context(), write);
    sceGxmSetCullMode(context(), SCE_GXM_CULL_NONE);
}

void draw(const Vertex *v, const uint16_t *index, uint32_t index_count, const float *matrix) { // four rows of four
    void *uniforms;
    if (sceGxmReserveVertexDefaultUniformBuffer(context(), &uniforms) < 0) return;
    sceGxmSetUniformDataF(uniforms, transform, 0, 16, matrix);
    sceGxmSetVertexStream(context(), 0, v);
    sceGxmDraw(context(), SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, index, index_count);
}

// pixels of the current target, y down, to the GPU's -1..1, y up
void draw_pixels(const Vertex *v, uint32_t count, bool quads) {
    Vertex *to = vertices + region * MAX_VERTICES + vertex_at;
    if (vertex_at + count > MAX_VERTICES) return;
    std::memcpy(to, v, count * sizeof *v);
    vertex_at += count;
    const float m[16] = {2.0f / float(target_w), 0, 0, -1, 0, -2.0f / float(target_h), 0, 1, 0, 0, 1, 0, 0, 0, 0, 1};
    draw(to, indices + (quads ? 0 : MAX_INDICES), quads ? count / 4 * 6 : count, m);
}

void quad(float x, float y, float w, float h, uint32_t c, float z = 0.5f, float u = 1, float v = 1) {
    Vertex q[4] = {{x, y, z, c, 0, 0}, {x + w, y, z, c, u, 0}, {x, y + h, z, c, 0, v}, {x + w, y + h, z, c, u, v}};
    draw_pixels(q, 4, true);
}

void next_region() { region = (region + 1) % REGIONS, vertex_at = 0; }

// ---- checks ----

const char *const NAMES[8] = {"colors blended across a triangle", "plain colors", "texture", "transparency",
                              "depth", "texture in the GPU's own order", "ETC1 texture", "drawing into a texture"};
enum Result { UNKNOWN, RIGHT, WRONG, UNAVAILABLE };
Result results[8] = {};

struct Panel {
    int x, y;
};
constexpr int PW = 200, PH = 160;
constexpr Panel PANELS[8] = {{40, 30}, {266, 30}, {492, 30}, {718, 30}, {40, 220}, {266, 220}, {492, 220}, {718, 220}};

struct Rgb {
    int r, g, b;
};
Rgb pixel(int x, int y) {
    uint32_t c = last_frame()[y * WIDTH + x];
    return {int(c & 255), int(c >> 8 & 255), int(c >> 16 & 255)};
}
bool expect(int panel, int dx, int dy, Rgb want, int tolerance) {
    Rgb p = pixel(PANELS[panel].x + dx, PANELS[panel].y + dy);
    bool good = std::abs(p.r - want.r) <= tolerance && std::abs(p.g - want.g) <= tolerance && std::abs(p.b - want.b) <= tolerance;
    if (!good)
        LOG("  %s: at %d,%d: %d %d %d instead of %d %d %d", NAMES[panel], dx, dy, p.r, p.g, p.b, want.r, want.g, want.b);
    return good;
}

// where item i of a texture in the GPU's order ends up, with x or y as the lowest bit
int morton(int x, int y, bool x_first) {
    int r = 0;
    for (int b = 0; b < 4; b++) r |= ((x >> b) & 1) << (2 * b + (x_first ? 0 : 1)) | ((y >> b) & 1) << (2 * b + (x_first ? 1 : 0));
    return r;
}

// each item of the texture has a color that says its place in memory: finds out the order
bool check_order(int panel, int side, int step, int offset) {
    int x_first = 0, y_first = 0, rows = 0, steady = 0;
    char line[96];
    for (int y = 0; y < side; y++) {
        int n = 0;
        for (int x = 0; x < side; x++) {
            Rgb p = pixel(PANELS[panel].x + (2 * x + 1) * PW / (2 * side), PANELS[panel].y + (2 * y + 1) * PH / (2 * side));
            int i = (p.r - offset + step / 2) / step;
            x_first += i == morton(x, y, true), y_first += i == morton(x, y, false), rows += i == y * side + x;
            steady += panel == 5 ? std::abs(p.g - (255 - i * step)) <= 3 : std::abs(p.g - 138) <= 3 && p.b <= 6;
            n += std::snprintf(line + n, sizeof line - size_t(n), "%4d", i);
        }
        LOG("  %s, row %d:%s", NAMES[panel], y, line);
    }
    int all = side * side;
    LOG("  %s: order %s, colors right in %d of %d", NAMES[panel],
        x_first == all ? "x first" : y_first == all ? "y first" : rows == all ? "by rows" : "unknown", steady, all);
    return (x_first == all || y_first == all) && steady == all;
}

void set(int panel, bool right) {
    results[panel] = right ? RIGHT : WRONG;
    LOG("panel %d, %s: %s", panel + 1, NAMES[panel], right ? "ok" : "WRONG");
}

void check_panels(bool etc1) {
    bool a = expect(0, 6, 156, {244, 5, 6}, 14);
    a &= expect(0, 193, 156, {7, 244, 6}, 14);
    a &= expect(0, 100, 6, {5, 5, 245}, 14);
    a &= expect(0, 100, 107, {85, 85, 85}, 6);
    set(0, a);
    set(1, expect(1, 50, 40, {255, 0, 0}, 0) & expect(1, 150, 40, {0, 255, 0}, 0) & expect(1, 50, 120, {0, 0, 255}, 0) &
               expect(1, 150, 120, {255, 255, 255}, 0));
    set(2, expect(2, 50, 40, {255, 255, 0}, 1) & expect(2, 150, 40, {0, 255, 255}, 1) & expect(2, 50, 120, {255, 0, 255}, 1) &
               expect(2, 150, 120, {255, 128, 0}, 1));
    set(3, expect(3, 10, 10, {0, 128, 0}, 1) & expect(3, 100, 80, {128, 192, 128}, 3));
    set(4, expect(4, 100, 80, {255, 0, 0}, 0) & expect(4, 10, 10, {0, 0, 255}, 0));
    set(5, check_order(5, 8, 4, 0));
    if (etc1) set(6, check_order(6, 4, 17, 2) & expect(6, 6, 5, {8, 144, 8}, 1) & expect(6, 31, 5, {2, 138, 2}, 1));
    else results[6] = UNAVAILABLE, LOG("panel 7, %s: not available", NAMES[6]);
    // a red corner, then a green mesh over blue
    set(7, expect(7, 8, 8, {255, 0, 0}, 1) & expect(7, 190, 150, {0, 0, 160}, 1) & expect(7, 100, 80, {0, 200, 0}, 1));
}

// ---- the panels ----

SceGxmTexture by_rows, swizzled, etc1_texture;
bool have_etc1 = false;
Target small; // the size of the 3DS's top screen
Vertex *mesh;
uint16_t *mesh_indices;
constexpr int GRID = 67; // 67 x 67 x 2 = 8978 triangles, 4624 vertices: about a 3D scene of the game

bool make_texture(const char *what, SceGxmTexture *t, int r) {
    if (r < 0) {
        LOG("gxm: %s: %#x", what, unsigned(r));
        return false;
    }
    sceGxmTextureSetMinFilter(t, SCE_GXM_TEXTURE_FILTER_POINT), sceGxmTextureSetMagFilter(t, SCE_GXM_TEXTURE_FILTER_POINT);
    sceGxmTextureSetUAddrMode(t, SCE_GXM_TEXTURE_ADDR_CLAMP), sceGxmTextureSetVAddrMode(t, SCE_GXM_TEXTURE_ADDR_CLAMP);
    return true;
}

bool prepare() {
    Program v = program("vertex", VERTEX, true), c = program("colored", COLORED, false), t = program("textured", TEXTURED, false);
    if (!v || !c || !t) return false;
    SceGxmVertexAttribute a[3];
    if (!attribute(v, "aPosition", 0, SCE_GXM_ATTRIBUTE_FORMAT_F32, 3, &a[0]) ||
        !attribute(v, "aColor", 12, SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4, &a[1]) ||
        !attribute(v, "aTexcoord", 16, SCE_GXM_ATTRIBUTE_FORMAT_F32, 2, &a[2]) ||
        !(transform = sceGxmProgramFindParameterByName(v.code, "transform"))) {
        LOG("the vertex program lacks an input");
        return false;
    }
    vertex_prog = vertex_program(v, a, 3, sizeof(Vertex));
    SceGxmBlendInfo over{};
    over.colorMask = SCE_GXM_COLOR_MASK_ALL;
    over.colorFunc = over.alphaFunc = SCE_GXM_BLEND_FUNC_ADD;
    over.colorSrc = SCE_GXM_BLEND_FACTOR_SRC_ALPHA, over.colorDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    over.alphaSrc = SCE_GXM_BLEND_FACTOR_ONE, over.alphaDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colored = fragment_program(c, v, nullptr), colored_blend = fragment_program(c, v, &over);
    textured = fragment_program(t, v, nullptr), textured_blend = fragment_program(t, v, &over);
    if (!vertex_prog || !colored || !colored_blend || !textured || !textured_blend) return false;

    vertices = static_cast<Vertex *>(alloc(Memory::Main, MAX_VERTICES * REGIONS * sizeof(Vertex)));
    indices = static_cast<uint16_t *>(alloc(Memory::Main, MAX_INDICES * 2 * sizeof(uint16_t)));
    mesh = static_cast<Vertex *>(alloc(Memory::Main, (GRID + 1) * (GRID + 1) * sizeof(Vertex)));
    mesh_indices = static_cast<uint16_t *>(alloc(Memory::Main, GRID * GRID * 6 * sizeof(uint16_t)));
    auto *texels = static_cast<uint32_t *>(alloc(Memory::Main, 16384));
    if (!vertices || !indices || !mesh || !mesh_indices || !texels || !make_target(&small, 400, 240)) return false;
    for (uint32_t i = 0; i + 6 <= MAX_INDICES; i += 6) { // two triangles for four vertices
        const int corner[6] = {0, 1, 2, 2, 1, 3};
        for (uint32_t k = 0; k < 6; k++) indices[i + k] = uint16_t(i / 6 * 4 + uint32_t(corner[k]));
    }
    for (uint32_t i = 0; i < MAX_INDICES; i++) indices[MAX_INDICES + i] = uint16_t(i); // plain triangles

    for (int y = 0; y <= GRID; y++)
        for (int x = 0; x <= GRID; x++)
            mesh[y * (GRID + 1) + x] = {float(x) / GRID - 0.5f, float(y) / GRID - 0.5f, 0.5f, rgba(0, 200, 0), 0, 0};
    uint16_t *m = mesh_indices;
    for (int y = 0; y < GRID; y++)
        for (int x = 0; x < GRID; x++) {
            int i = y * (GRID + 1) + x;
            for (int k : {i, i + 1, i + GRID + 1, i + GRID + 1, i + 1, i + GRID + 2}) *m++ = uint16_t(k);
        }

    for (int i = 0; i < 64; i++) // four colored quarters, by rows
        texels[i] = i % 8 < 4 ? (i < 32 ? rgba(255, 255, 0) : rgba(255, 0, 255)) : (i < 32 ? rgba(0, 255, 255) : rgba(255, 128, 0));
    uint32_t *order = texels + 1024;
    for (int i = 0; i < 64; i++) order[i] = rgba(i * 4, 255 - i * 4, 0);
    // 16 blocks of 4x4 texels: both halves have R = i, G = 8, B = 0 (4 bits each), and every texel the
    // correction +2 but the top left one, +8. The GPU takes a block as two little-endian words, colors
    // first; the 3DS has the same two words the other way round
    uint32_t *blocks = texels + 2048;
    for (uint32_t i = 0; i < 16; i++) blocks[2 * i] = i * 17 << 24 | 0x88 << 16, blocks[2 * i + 1] = 1;
    if (!make_texture("texture by rows", &by_rows, sceGxmTextureInitLinear(&by_rows, texels, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8, 8, 8, 0)) ||
        !make_texture("swizzled texture", &swizzled, sceGxmTextureInitSwizzled(&swizzled, order, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8, 8, 8, 0)))
        return false;
    have_etc1 = extended_formats() &&
                make_texture("ETC1 texture", &etc1_texture,
                             sceGxmTextureInitSwizzled(&etc1_texture, blocks, SCE_GXM_TEXTURE_FORMAT_ETC1_1BGR, 16, 16, 0));
    return true;
}

// the mesh as the game would draw one: into a picture of the 3DS's size, with depth
void draw_mesh(float angle) {
    float c = std::cos(angle), s = std::sin(angle);
    const float m[16] = {c * 0.9f, -s * 0.9f, 0, 0, s * 1.5f, c * 1.5f, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    draw(mesh, mesh_indices, GRID * GRID * 6, m);
}

void draw_small(float angle) {
    target_w = small.width, target_h = small.height;
    begin(small);
    depth_test = false;
    use(colored);
    quad(0, 0, 400, 240, rgba(0, 0, 160));
    depth_test = true;
    use(colored);
    draw_mesh(angle);
    depth_test = false;
    use(colored);
    quad(0, 0, 40, 24, rgba(255, 0, 0));
    end();
    target_w = WIDTH, target_h = HEIGHT;
}

void draw_card(int frame) {
    draw_small(0.35f * std::sin(float(frame) * 0.03f));
    if (!begin_frame()) return;
    depth_test = false;
    use(colored);
    quad(0, 0, WIDTH, HEIGHT, rgba(24, 24, 40));
    const Panel *p = PANELS;
    Vertex triangle[3] = {{float(p[0].x), float(p[0].y + PH), 0.5f, rgba(255, 0, 0), 0, 0},
                          {float(p[0].x + PW), float(p[0].y + PH), 0.5f, rgba(0, 255, 0), 0, 0},
                          {float(p[0].x + PW / 2), float(p[0].y), 0.5f, rgba(0, 0, 255), 0, 0}};
    draw_pixels(triangle, 3, false);
    const uint32_t plain[4] = {rgba(255, 0, 0), rgba(0, 255, 0), rgba(0, 0, 255), WHITE};
    for (int i = 0; i < 4; i++)
        quad(float(p[1].x + i % 2 * PW / 2), float(p[1].y + i / 2 * PH / 2), PW / 2, PH / 2, plain[i]);
    quad(float(p[3].x), float(p[3].y), PW, PH, rgba(0, 128, 0));
    for (int i = 0; i < 8; i++) {
        const uint32_t colors[4] = {rgba(70, 70, 90), rgba(40, 220, 60), rgba(230, 30, 30), rgba(150, 150, 150)};
        quad(float(p[i % 4].x + (i / 4) * 105), 410, 95, 60, colors[results[i]]);
    }
    quad(float(frame * 4 % (WIDTH + 80) - 80), 500, 80, 20, rgba(255, 200, 40)); // moves by itself: 4 pixels a frame
    use(colored_blend);
    quad(float(p[3].x + 50), float(p[3].y + 40), PW / 2, PH / 2, rgba(255, 255, 255, 128));
    depth_test = true;
    use(colored);
    quad(float(p[4].x + 50), float(p[4].y + 40), PW / 2, PH / 2, rgba(255, 0, 0), 0.2f); // in front, drawn first
    quad(float(p[4].x), float(p[4].y), PW, PH, rgba(0, 0, 255), 0.6f);
    depth_test = false;
    struct {
        const SceGxmTexture *texture;
        int panel;
    } pictures[] = {{&by_rows, 2}, {&swizzled, 5}, {have_etc1 ? &etc1_texture : nullptr, 6}, {&small.texture, 7}};
    for (auto &t : pictures) {
        if (!t.texture) continue;
        use(textured, t.texture);
        quad(float(p[t.panel].x), float(p[t.panel].y), PW, PH, WHITE);
    }
    end_frame();
    next_region();
}

// ---- speed ----

double ms_now() { return double(sceKernelGetProcessTimeWide()) / 1000; }

void measure() {
    // a whole 3DS top screen, textured and transparent: 150 to 300 ms with the three processor cores
    constexpr int LAYERS = 100, ROUNDS = 5;
    sceGxmFinish(context());
    double t = ms_now();
    target_w = small.width, target_h = small.height;
    for (int r = 0; r < ROUNDS; r++) {
        begin(small);
        use(textured_blend, &swizzled);
        for (int i = 0; i < LAYERS; i++) quad(0, 0, 400, 240, rgba(255, 255, 255, 128));
        end();
        next_region();
    }
    sceGxmFinish(context());
    LOG("speed: a textured, transparent 400x240 layer: %.3f ms", (ms_now() - t) / (LAYERS * ROUNDS));

    constexpr int MESHES = 10;
    t = ms_now();
    for (int r = 0; r < ROUNDS; r++) {
        begin(small);
        depth_test = true;
        use(colored);
        for (int i = 0; i < MESHES; i++) draw_mesh(float(i) * 0.1f);
        depth_test = false;
        end();
    }
    sceGxmFinish(context());
    LOG("speed: a mesh of %d triangles and %d vertices: %.2f ms", GRID * GRID * 2, (GRID + 1) * (GRID + 1),
        (ms_now() - t) / (MESHES * ROUNDS));
    target_w = WIDTH, target_h = HEIGHT;
}

bool button() {
    SceCtrlData pad{};
    sceCtrlPeekBufferPositive(0, &pad, 1);
    return pad.buttons != 0;
}

[[noreturn]] void start_failed() {
    LOG("start-up failed: %s (%#x)", failure().what ? failure().what : "see above", unsigned(failure().code));
    SceUID id = sceKernelAllocMemBlock("red", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 2 * 1024 * 1024 + 256 * 1024, nullptr);
    void *base = nullptr;
    if (id >= 0 && sceKernelGetMemBlockBase(id, &base) >= 0) {
        std::fill_n(static_cast<uint32_t *>(base), WIDTH * HEIGHT, rgba(96, 0, 0));
        SceDisplayFrameBuf fb{};
        fb.size = sizeof fb, fb.base = base, fb.pitch = WIDTH, fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
        fb.width = WIDTH, fb.height = HEIGHT;
        sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
    }
    while (button()) sceKernelDelayThread(50000);
    while (!button()) sceKernelDelayThread(50000);
    sceKernelExitProcess(0);
    std::abort();
}
} // namespace

int main() {
    // the clocks the game runs at
    scePowerSetArmClockFrequency(444), scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222), scePowerSetGpuXbarClockFrequency(166);
    std::freopen("ux0:data/clockwork/gpu_test.txt", "w", stderr);
    LOG("Clockwork GPU test");
    if (!init()) start_failed();
    LOG("gxm: started");
    if (!prepare()) start_failed();
    LOG("programs, textures and buffers ready");
    draw_card(0);
    sceGxmFinish(context());
    check_panels(have_etc1);
    measure();

    int frames = 0;
    double start = ms_now();
    bool released = false;
    for (int frame = 1;; frame++) {
        draw_card(frame);
        if (++frames == 300) LOG("display: %.1f frames a second", 300 * 1000 / (ms_now() - start));
        released |= !button();
        if (released && button()) break;
    }
    LOG("quit after %d frames", frames);
    sceGxmFinish(context());
    sceKernelExitProcess(0);
}

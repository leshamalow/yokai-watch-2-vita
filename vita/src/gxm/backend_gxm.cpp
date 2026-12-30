// backend.h on the Vita's GPU.
#include "backend.h"
#include "device.h"
#include "screen.h"

#include "log.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace backend {

const bool HLSL = false;

struct Image {
    Kind kind;
    int width, height, stride;
    uint32_t *data;
    uint32_t bytes;
    SceGxmTexture texture;
    gxm::Target target;
    uint32_t scene = 0; // the last one that uses it
    uint8_t screen = 0; // drawn for the top one (1) or the bottom one (2)
};

struct Depth {
    int width, height, stride;
    uint32_t *data;
    uint32_t bytes;
    SceGxmDepthStencilSurface surface;
    uint32_t scene = 0;
};

struct Shape {
    gxm::Program code;
    SceGxmVertexProgram *program = nullptr;
    int streams = 0;
    uint8_t strides[12] = {};
    struct Input {
        const SceGxmProgramParameter *parameter;
        size_t offset; // in ShapeUniforms, in floats
        unsigned floats;
    };
    std::vector<Input> inputs;
};

struct Program {
    SceGxmFragmentProgram *fragment = nullptr;
    int unit[SAMPLERS] = {-1, -1, -1, -1};
    struct Input {
        const SceGxmProgramParameter *parameter;
        size_t offset; // in Uniforms, in floats
    };
    std::vector<Input> inputs;
};

namespace {
// The context, and everything below: the thread that draws the game's picture holds it from begin() to
// end(), the one that fills the screen while it draws its own
std::recursive_mutex gpu_lock;

// ---- video memory, one block cut up: by offset, the free pieces ----

uint8_t *pool = nullptr;
std::map<uint32_t, uint32_t> free_pieces;
constexpr uint32_t GRAIN = 256;
std::atomic<size_t> left_in_all{0};

uint32_t *take(uint32_t bytes) {
    bytes = (bytes + GRAIN - 1) & ~(GRAIN - 1);
    auto best = free_pieces.end();
    for (auto it = free_pieces.begin(); it != free_pieces.end(); ++it)
        if (it->second >= bytes && (best == free_pieces.end() || it->second < best->second)) best = it;
    if (best == free_pieces.end()) return nullptr;
    uint32_t at = best->first, left = best->second - bytes;
    free_pieces.erase(best);
    if (left) free_pieces[at + bytes] = left;
    left_in_all -= bytes;
    return reinterpret_cast<uint32_t *>(pool + at);
}

void give(void *p, uint32_t bytes) {
    bytes = (bytes + GRAIN - 1) & ~(GRAIN - 1);
    left_in_all += bytes;
    auto it = free_pieces.emplace(uint32_t(static_cast<uint8_t *>(p) - pool), bytes).first;
    if (auto next = std::next(it); next != free_pieces.end() && it->first + it->second == next->first)
        it->second += next->second, free_pieces.erase(next);
    if (it != free_pieces.begin())
        if (auto before = std::prev(it); before->first + before->second == it->first) before->second += it->second, free_pieces.erase(it);
}

// ---- drawing ----

constexpr const char *VERTEX = R"(
void main(float4 aPosition, float4 aColor, float3 aTex0, float2 aTex1, float2 aTex2, float4 aQuat, float3 aView,
          out float4 oPosition : POSITION, out float4 oColor : TEXCOORD0, out float3 oTex0 : TEXCOORD1,
          out float2 oTex1 : TEXCOORD2, out float2 oTex2 : TEXCOORD3, out float4 oQuat : TEXCOORD4, out float3 oView : TEXCOORD5,
          out float2 oDepth : TEXCOORD6, out float3 oNormal : TEXCOORD7) {
    oPosition = aPosition;
    oColor = saturate(aColor);
    oTex0 = aTex0;
    oTex1 = aTex1;
    oTex2 = aTex2;
    oQuat = aQuat;
    oView = aView;
    oDepth = aPosition.zw;
)" NORMAL_FROM_QUAT "}";

gxm::Program vertex;
SceGxmVertexProgram *vertex_program = nullptr;
constexpr uint32_t RING = 6 * 1024 * 1024, MAX_INDEX = 65535;
uint8_t *ring = nullptr; // vertices and indices, one after another
uint32_t ring_at = 0;
uint16_t *indices = nullptr;
Image *drawing = nullptr;
Depth *drawing_depth = nullptr;
DepthTest depth_now;
Cull cull_now = Cull::None;
bool cull_inverted = false; // measured in init()
bool depths_stay = false;   // this too

// Scenes are only waited for when the processor needs an image they use. The GPU does them in order, so
// one can draw from what the last one drew
uint32_t scene = 1, finished = 0; // the one being put together; all up to `finished` are done
uint32_t noted[256];              // the number the GPU notes when it is done with each of the last ones
void scene_ended() { noted[scene % 256] = gxm::last_scene(), scene++; }
void wait_for(uint32_t which) {
    if (which <= finished) return;
    // Mostly it is long done with it: a texture that makes room for another was last seen streets ago. It is never 200 scenes behind
    if (which < scene && (scene - which > 200 || gxm::scene_done(noted[which % 256]))) return;
    sceGxmFinish(gxm::context());
    finished = scene - 1, ring_at = drawing ? ring_at : 0;
}

void set_stencil(const StencilTest &t) {
    static constexpr SceGxmStencilFunc FUNCTIONS[8] = {SCE_GXM_STENCIL_FUNC_NEVER, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_FUNC_EQUAL, SCE_GXM_STENCIL_FUNC_NOT_EQUAL,
                                                       SCE_GXM_STENCIL_FUNC_LESS, SCE_GXM_STENCIL_FUNC_LESS_EQUAL, SCE_GXM_STENCIL_FUNC_GREATER, SCE_GXM_STENCIL_FUNC_GREATER_EQUAL};
    static constexpr SceGxmStencilOp CHANGES[8] = {SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_ZERO, SCE_GXM_STENCIL_OP_REPLACE, SCE_GXM_STENCIL_OP_INCR,
                                                   SCE_GXM_STENCIL_OP_DECR, SCE_GXM_STENCIL_OP_INVERT, SCE_GXM_STENCIL_OP_INCR_WRAP, SCE_GXM_STENCIL_OP_DECR_WRAP};
    SceGxmContext *c = gxm::context();
    auto function = t.on ? FUNCTIONS[t.compare & 7] : SCE_GXM_STENCIL_FUNC_ALWAYS;
    auto change = [&](uint8_t op) { return t.on ? CHANGES[op & 7] : SCE_GXM_STENCIL_OP_KEEP; };
    uint8_t writes = t.on ? t.write_mask : uint8_t(0);
    sceGxmSetFrontStencilFunc(c, function, change(t.fails), change(t.too_deep), change(t.passes), t.mask, writes);
    sceGxmSetBackStencilFunc(c, function, change(t.fails), change(t.too_deep), change(t.passes), t.mask, writes);
    sceGxmSetFrontStencilRef(c, t.reference), sceGxmSetBackStencilRef(c, t.reference);
}

// what the context has, so that it isn't told again: a street's draws share most of it
const void *vertex_now = nullptr, *fragment_now = nullptr;
SceGxmTexture textures_now[SAMPLERS + 4];
uint32_t textures_set = 0; // one bit each
void set_vertex(const SceGxmVertexProgram *p) {
    if (vertex_now != p) sceGxmSetVertexProgram(gxm::context(), static_cast<const SceGxmVertexProgram *>(vertex_now = p));
}

void set_up() { // what a new scene forgets
    SceGxmContext *c = gxm::context();
    vertex_now = fragment_now = nullptr, textures_set = 0;
    set_vertex(vertex_program);
    sceGxmSetCullMode(c, SCE_GXM_CULL_NONE);
    sceGxmSetFrontDepthFunc(c, SCE_GXM_DEPTH_FUNC_ALWAYS), sceGxmSetBackDepthFunc(c, SCE_GXM_DEPTH_FUNC_ALWAYS);
    sceGxmSetFrontDepthWriteEnable(c, SCE_GXM_DEPTH_WRITE_DISABLED), sceGxmSetBackDepthWriteEnable(c, SCE_GXM_DEPTH_WRITE_DISABLED);
    set_stencil({});
    depth_now = {}, cull_now = Cull::None;
}

void set_cull(Cull cull) {
    if (cull == cull_now) return;
    bool clockwise = (cull == Cull::KeepCounterclockwise) != cull_inverted;
    sceGxmSetCullMode(gxm::context(), cull == Cull::None ? SCE_GXM_CULL_NONE : clockwise ? SCE_GXM_CULL_CW : SCE_GXM_CULL_CCW);
    cull_now = cull;
}

void set_depth_test(DepthTest t) {
    if (!drawing_depth) t = {};
    if (t.stencil != depth_now.stencil) set_stencil(depth_now.stencil = t.stencil);
    if (t.compare == depth_now.compare && t.write == depth_now.write) return;
    static constexpr SceGxmDepthFunc FUNCTIONS[8] = {SCE_GXM_DEPTH_FUNC_NEVER, SCE_GXM_DEPTH_FUNC_ALWAYS, SCE_GXM_DEPTH_FUNC_EQUAL,   SCE_GXM_DEPTH_FUNC_NOT_EQUAL,
                                                     SCE_GXM_DEPTH_FUNC_LESS,  SCE_GXM_DEPTH_FUNC_LESS_EQUAL, SCE_GXM_DEPTH_FUNC_GREATER, SCE_GXM_DEPTH_FUNC_GREATER_EQUAL};
    auto write = t.write ? SCE_GXM_DEPTH_WRITE_ENABLED : SCE_GXM_DEPTH_WRITE_DISABLED;
    SceGxmContext *c = gxm::context();
    sceGxmSetFrontDepthFunc(c, FUNCTIONS[t.compare & 7]), sceGxmSetBackDepthFunc(c, FUNCTIONS[t.compare & 7]);
    sceGxmSetFrontDepthWriteEnable(c, write), sceGxmSetBackDepthWriteEnable(c, write);
    depth_now = t;
}

std::atomic<int> failures{0};
// a draw without its uniforms would have another's: better none at all
bool set_fragment(Program *p, const Sampler *samplers, const Uniforms &uniforms) {
    SceGxmContext *c = gxm::context();
    if (fragment_now != p->fragment) sceGxmSetFragmentProgram(c, p->fragment), fragment_now = p->fragment;
    for (int u = 0; u < SAMPLERS; u++) {
        if (p->unit[u] < 0 || !samplers[u].image) continue;
        SceGxmTexture t = samplers[u].image->texture;
        auto filter = samplers[u].linear ? SCE_GXM_TEXTURE_FILTER_LINEAR : SCE_GXM_TEXTURE_FILTER_POINT;
        sceGxmTextureSetMagFilter(&t, filter);
        if (samplers[u].image->kind == Kind::Texture || samplers[u].image->kind == Kind::Etc1) { // targets have one filter, and only clamp
            static constexpr SceGxmTextureAddrMode WRAP[3] = {SCE_GXM_TEXTURE_ADDR_CLAMP, SCE_GXM_TEXTURE_ADDR_REPEAT, SCE_GXM_TEXTURE_ADDR_MIRROR};
            sceGxmTextureSetMinFilter(&t, filter);
            sceGxmTextureSetUAddrMode(&t, WRAP[samplers[u].s]), sceGxmTextureSetVAddrMode(&t, WRAP[samplers[u].t]);
        }
        if (samplers[u].image->kind == Kind::Table) sceGxmTextureSetMinFilter(&t, filter);
        const unsigned unit = unsigned(p->unit[u]);
        if (unit >= std::size(textures_now) || !(textures_set >> unit & 1) || std::memcmp(&textures_now[unit], &t, sizeof t)) {
            sceGxmSetFragmentTexture(c, unit, &t);
            if (unit < std::size(textures_now)) textures_now[unit] = t, textures_set |= 1u << unit;
        }
        samplers[u].image->scene = scene;
    }
    if (!p->inputs.empty()) {
        void *buffer = nullptr;
        if (sceGxmReserveFragmentDefaultUniformBuffer(c, &buffer) < 0) return failures++, false;
        for (auto &i : p->inputs) sceGxmSetUniformDataF(buffer, i.parameter, 0, 4, reinterpret_cast<const float *>(&uniforms) + i.offset);
    }
    return true;
}

void draw_now(Program *p, const Sampler *samplers, const Uniforms &uniforms, const Vertex *v, uint32_t count) {
    SceGxmContext *c = gxm::context();
    set_vertex(vertex_program);
    if (!set_fragment(p, samplers, uniforms)) return;
    sceGxmSetVertexStream(c, 0, v);
    if (sceGxmDraw(c, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, indices, count) < 0) failures++;
}

gxm::Work work_of(const Image *i) { // the game's screens are on their side until they are copied to the LCD's
    if (i->screen) return i->screen == 1 ? gxm::TOP : gxm::BOTTOM;
    return i->height == 400 ? gxm::TOP : i->height == 320 ? gxm::BOTTOM : i->height == 240 ? gxm::COPY : gxm::SMALL;
}

// a new scene on the same target, once the GPU is done with everything: the ring starts over
void restart() {
    gxm::end(work_of(drawing));
    sceGxmFinish(gxm::context());
    finished = scene, scene_ended(), ring_at = 0;
    drawing->scene = scene;
    if (drawing_depth) {
        drawing_depth->scene = scene;
        sceGxmDepthStencilSurfaceSetForceLoadMode(&drawing_depth->surface, SCE_GXM_DEPTH_STENCIL_FORCE_LOAD_ENABLED);
    }
    gxm::begin(drawing->target, drawing_depth ? &drawing_depth->surface : nullptr);
    set_up();
}

SceGxmBlendInfo blend_info(const Output &o) {
    SceGxmBlendInfo b{};
    b.colorMask = uint8_t((o.mask & 1 ? SCE_GXM_COLOR_MASK_R : 0) | (o.mask & 2 ? SCE_GXM_COLOR_MASK_G : 0) |
                          (o.mask & 4 ? SCE_GXM_COLOR_MASK_B : 0) | (o.mask & 8 ? SCE_GXM_COLOR_MASK_A : 0));
    if (!o.blend) return b; // SCE_GXM_BLEND_FUNC_NONE
    auto function = [](uint32_t f) {
        static constexpr SceGxmBlendFunc F[5] = {SCE_GXM_BLEND_FUNC_ADD, SCE_GXM_BLEND_FUNC_SUBTRACT, SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT,
                                                 SCE_GXM_BLEND_FUNC_MIN, SCE_GXM_BLEND_FUNC_MAX};
        return uint8_t(F[(f & 7) < 5 ? f & 7 : 0]);
    };
    auto factor = [](uint32_t f, bool alpha) {
        f &= 15;
        if (alpha && f >= 2 && f <= 5) f += 4;  // a color's own alpha
        if (f == 15 || (alpha && f == 14)) f = 1;
        if (f == 14) return uint8_t(SCE_GXM_BLEND_FACTOR_SRC_ALPHA_SATURATE);
        static constexpr SceGxmBlendFactor F[10] = {
            SCE_GXM_BLEND_FACTOR_ZERO,      SCE_GXM_BLEND_FACTOR_ONE,           SCE_GXM_BLEND_FACTOR_SRC_COLOR, SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_COLOR,
            SCE_GXM_BLEND_FACTOR_DST_COLOR, SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_COLOR, SCE_GXM_BLEND_FACTOR_SRC_ALPHA,
            SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, SCE_GXM_BLEND_FACTOR_DST_ALPHA, SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA};
        return uint8_t(F[f < 10 ? f : 0]);
    };
    uint32_t f = o.blend_func;
    b.colorFunc = function(f), b.alphaFunc = function(f >> 8);
    b.colorSrc = factor(f >> 16, false), b.colorDst = factor(f >> 20, false);
    b.alphaSrc = factor(f >> 24, true), b.alphaDst = factor(f >> 28, true);
    // minimum and maximum don't use the factors, and sceGxm refuses any but these
    if (b.colorFunc == SCE_GXM_BLEND_FUNC_MIN || b.colorFunc == SCE_GXM_BLEND_FUNC_MAX) b.colorSrc = b.colorDst = SCE_GXM_BLEND_FACTOR_ONE;
    if (b.alphaFunc == SCE_GXM_BLEND_FUNC_MIN || b.alphaFunc == SCE_GXM_BLEND_FUNC_MAX) b.alphaSrc = b.alphaDst = SCE_GXM_BLEND_FACTOR_ONE;
    return b;
}
} // namespace

bool init() {
    if (!gxm::init()) return false;
    for (uint32_t mb : {88u, 76u, 64u, 48u, 32u, 24u}) {
        if (!(pool = static_cast<uint8_t *>(gxm::alloc(gxm::Memory::Video, mb << 20, true)))) continue;
        free_pieces[0] = mb << 20, left_in_all = mb << 20;
        LOG("gpu: %u MB for textures and pictures", mb);
        break;
    }
    ring = static_cast<uint8_t *>(gxm::alloc(gxm::Memory::Main, RING));
    indices = static_cast<uint16_t *>(gxm::alloc(gxm::Memory::Main, MAX_INDEX * sizeof(uint16_t)));
    if (!pool || !ring || !indices) return false;
    for (uint32_t i = 0; i < MAX_INDEX; i++) indices[i] = uint16_t(i);
    vertex = gxm::program("vertex", VERTEX, true);
    if (!vertex) return false;
    SceGxmVertexAttribute a[7];
    if (!gxm::attribute(vertex, "aPosition", offsetof(Vertex, position), SCE_GXM_ATTRIBUTE_FORMAT_F32, 4, &a[0]) ||
        !gxm::attribute(vertex, "aColor", offsetof(Vertex, color), SCE_GXM_ATTRIBUTE_FORMAT_F32, 4, &a[1]) ||
        !gxm::attribute(vertex, "aTex0", offsetof(Vertex, tex0), SCE_GXM_ATTRIBUTE_FORMAT_F32, 3, &a[2]) ||
        !gxm::attribute(vertex, "aTex1", offsetof(Vertex, tex1), SCE_GXM_ATTRIBUTE_FORMAT_F32, 2, &a[3]) ||
        !gxm::attribute(vertex, "aTex2", offsetof(Vertex, tex2), SCE_GXM_ATTRIBUTE_FORMAT_F32, 2, &a[4]) ||
        !gxm::attribute(vertex, "aQuat", offsetof(Vertex, quat), SCE_GXM_ATTRIBUTE_FORMAT_F32, 4, &a[5]) ||
        !gxm::attribute(vertex, "aView", offsetof(Vertex, view), SCE_GXM_ATTRIBUTE_FORMAT_F32, 3, &a[6])) {
        LOG("gpu: the vertex program lacks an input");
        return false;
    }
    if (!(vertex_program = gxm::vertex_program(vertex, a, 7, sizeof(Vertex)))) return false;

    // what this GPU calls clockwise: a triangle that is, on the picture, drawn with those left out
    Image *t = create(Kind::Target, 32, 32);
    Program *white = program("float4 main(float4 color : TEXCOORD0) : COLOR { return color; }\n", {});
    if (!t || !white) return false;
    Vertex v[3] = {};
    const float corners[3][2] = {{-1, 1}, {3, 1}, {-1, -3}};
    for (int pass = 0; pass < 2; pass++) { // black first
        for (int i = 0; i < 3; i++) {
            v[i].position[0] = corners[i][0], v[i].position[1] = corners[i][1], v[i].position[2] = 0.5f, v[i].position[3] = 1;
            for (float &c : v[i].color) c = float(pass);
        }
        begin(t);
        draw(white, nullptr, Uniforms{}, v, 3, {}, pass ? Cull::KeepCounterclockwise : Cull::None);
        end();
    }
    uint32_t rows[32 * 32];
    read(t, rows);
    cull_inverted = rows[16 * 32 + 16] & 0xFF;
    if (cull_inverted) LOG("gpu: clockwise is the other way round");

    // and whether a triangle has the very same depths the second time
    if (Depth *d = create_depth(32, 32)) {
        const float far_ = 1, ws[3] = {1, 2.3f, 0.7f}, depths[3] = {0.21f, 0.83f, 0.57f};
        begin(t, d, &far_);
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 0; i < 3; i++) {
                v[i].position[0] = corners[i][0] * ws[i], v[i].position[1] = corners[i][1] * ws[i], v[i].position[2] = depths[i] * ws[i], v[i].position[3] = ws[i];
                for (float &c : v[i].color) c = float(pass);
            }
            draw(white, nullptr, Uniforms{}, v, 3, pass ? DepthTest{2, false} : DepthTest{4, true});
        }
        end();
        read(t, rows);
        int same = 0;
        for (uint32_t c : rows) same += (c & 0xFF) == 0xFF;
        depths_stay = same == 32 * 32;
        LOG("gpu: drawn twice, %d of 1024 depths are the same", same);
        destroy(d);
    }
    destroy(t);
    return true;
}

void is_of_screen(Image *image, int screen) { image->screen = uint8_t(screen + 1); }
size_t room_left() { return left_in_all; }
bool etc1() { return gxm::extended_formats(); }
int take_failures() { return failures.exchange(0); }
bool same_depths() { return depths_stay; }

Image *create(Kind kind, int w, int h) {
    std::lock_guard lk(gpu_lock);
    Image i{};
    i.kind = kind, i.width = w, i.height = h;
    i.stride = kind == Kind::Target ? (w + 63) & ~63 : w;
    i.bytes = kind == Kind::Etc1 ? uint32_t(w * h / 2) : uint32_t(i.stride * h * 4);
    if (!(i.data = take(i.bytes))) return nullptr;
    int r = 0;
    if (kind == Kind::Target) {
        r = gxm::make_target(&i.target, w, h, i.data) ? 0 : -1;
        i.texture = i.target.texture;
        sceGxmTextureSetUAddrMode(&i.texture, SCE_GXM_TEXTURE_ADDR_CLAMP), sceGxmTextureSetVAddrMode(&i.texture, SCE_GXM_TEXTURE_ADDR_CLAMP);
    } else if (kind == Kind::Table) {
        r = sceGxmTextureInitLinear(&i.texture, i.data, SCE_GXM_TEXTURE_FORMAT_F16F16_00GR, unsigned(w), unsigned(h), 0);
        sceGxmTextureSetMinFilter(&i.texture, SCE_GXM_TEXTURE_FILTER_POINT);
        sceGxmTextureSetUAddrMode(&i.texture, SCE_GXM_TEXTURE_ADDR_CLAMP), sceGxmTextureSetVAddrMode(&i.texture, SCE_GXM_TEXTURE_ADDR_CLAMP);
    } else {
        r = sceGxmTextureInitSwizzled(&i.texture, i.data, kind == Kind::Etc1 ? SCE_GXM_TEXTURE_FORMAT_ETC1_1BGR : SCE_GXM_TEXTURE_FORMAT_A8B8G8R8,
                                      unsigned(w), unsigned(h), 0);
    }
    if (r < 0) {
        LOG("gpu: image %dx%d, kind %d: %#x", w, h, int(kind), unsigned(r));
        give(i.data, i.bytes);
        return nullptr;
    }
    return new Image(i);
}

void destroy(Image *image) {
    std::lock_guard lk(gpu_lock);
    wait_for(image->scene); // the screen may still be being drawn from it
    give(image->data, image->bytes);
    delete image;
}

int width(const Image *image) { return image->width; }
int height(const Image *image) { return image->height; }
uint32_t *pixels(Image *image, int *stride) {
    std::lock_guard lk(gpu_lock);
    wait_for(image->scene);
    *stride = image->stride;
    return image->data;
}
uint32_t *unused_pixels(Image *image, int *stride) {
    *stride = image->stride;
    return image->data;
}
void written(Image *) {} // the GPU reads the same memory

Depth *create_depth(int w, int h) {
    std::lock_guard lk(gpu_lock);
    Depth d{};
    d.width = w, d.height = h, d.stride = (w + 31) & ~31;
    d.bytes = uint32_t(d.stride * ((h + 31) & ~31) * 4);
    if (!(d.data = take(d.bytes))) return nullptr;
    int r = sceGxmDepthStencilSurfaceInit(&d.surface, SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24, SCE_GXM_DEPTH_STENCIL_SURFACE_LINEAR, unsigned(d.stride),
                                          d.data, nullptr);
    if (r < 0) {
        LOG("gpu: depth buffer %dx%d: %#x", w, h, unsigned(r));
        give(d.data, d.bytes);
        return nullptr;
    }
    sceGxmDepthStencilSurfaceSetForceStoreMode(&d.surface, SCE_GXM_DEPTH_STENCIL_FORCE_STORE_ENABLED);
    return new Depth(d);
}

void destroy(Depth *d) {
    std::lock_guard lk(gpu_lock);
    wait_for(d->scene);
    give(d->data, d->bytes);
    delete d;
}

void write(Depth *d, const uint32_t *rows) {
    std::lock_guard lk(gpu_lock);
    wait_for(d->scene);
    for (int y = 0; y < d->height; y++) std::memcpy(d->data + y * d->stride, rows + y * d->width, size_t(d->width) * 4);
}

void read(Depth *d, uint32_t *rows) {
    std::lock_guard lk(gpu_lock);
    wait_for(d->scene);
    for (int y = 0; y < d->height; y++) std::memcpy(rows + y * d->width, d->data + y * d->stride, size_t(d->width) * 4);
}

void read(Image *image, uint32_t *rows) {
    std::lock_guard lk(gpu_lock);
    wait_for(image->scene);
    for (int y = 0; y < image->height; y++) std::memcpy(rows + y * image->width, image->data + y * image->stride, size_t(image->width) * 4);
}

bool shape_ready(const std::string &source) { return gxm::prepare("shape", source, true); }
bool program_ready(const std::string &source) { return gxm::prepare("combiner", source, false); }

Shape *shape(const std::string &source, const Attribute *attributes, int count, const uint8_t *strides, int streams) {
    std::lock_guard lk(gpu_lock);
    auto s = std::make_unique<Shape>();
    if (!(s->code = gxm::program("shape", source.c_str(), true))) return nullptr;
    static constexpr SceGxmAttributeFormat FORMATS[4] = {SCE_GXM_ATTRIBUTE_FORMAT_S8, SCE_GXM_ATTRIBUTE_FORMAT_U8, SCE_GXM_ATTRIBUTE_FORMAT_S16, SCE_GXM_ATTRIBUTE_FORMAT_F32};
    SceGxmVertexAttribute a[12];
    int used = 0;
    for (int i = 0; i < count; i++) {
        std::string name = "a" + std::to_string(attributes[i].number);
        if (!gxm::attribute(s->code, name.c_str(), attributes[i].offset, FORMATS[attributes[i].type & 3], attributes[i].count, &a[used])) continue; // not read
        a[used++].streamIndex = attributes[i].stream;
    }
    SceGxmVertexStream layout[12];
    s->streams = streams;
    for (int i = 0; i < streams; i++) s->strides[i] = strides[i], layout[i] = {uint16_t((strides[i] + 3) & ~3), SCE_GXM_INDEX_SOURCE_INDEX_16BIT};
    if (!(s->program = gxm::vertex_program(s->code, a, used, layout, streams))) return nullptr;
    auto input = [&](const std::string &name, size_t offset, unsigned floats) {
        if (auto *p = sceGxmProgramFindParameterByName(s->code.code, name.c_str())) s->inputs.push_back({p, offset / sizeof(float), floats});
    };
    input("c", offsetof(ShapeUniforms, c), 96 * 4);
    for (size_t i = 0; i < 12; i++) input("f" + std::to_string(i), offsetof(ShapeUniforms, f) + 16 * i, 4);
    input("view", offsetof(ShapeUniforms, view), 4), input("range", offsetof(ShapeUniforms, range), 4), input("bounds", offsetof(ShapeUniforms, bounds), 4);
    return s.release();
}

Program *program(const std::string &source, const Output &output, Shape *shape) {
    std::lock_guard lk(gpu_lock);
    static std::map<std::string, gxm::Program> compiled;
    auto [it, fresh] = compiled.try_emplace(source);
    if (fresh) it->second = gxm::program("combiner", source.c_str(), false);
    if (!it->second) return nullptr;
    SceGxmBlendInfo blend = blend_info(output);
    auto *p = new Program;
    // null: it covers what is behind it, which the GPU then doesn't work out at all
    if (!(p->fragment = gxm::fragment_program(it->second, shape ? shape->code : vertex, output.blend || output.mask != 0xF ? &blend : nullptr))) {
        delete p;
        return nullptr;
    }
    const SceGxmProgram *code = it->second.code;
    for (int u = 0; u < 3; u++) {
        const char name[5] = {'t', 'e', 'x', char('0' + u), 0};
        if (auto *t = sceGxmProgramFindParameterByName(code, name)) p->unit[u] = int(sceGxmProgramParameterGetResourceIndex(t));
    }
    if (auto *t = sceGxmProgramFindParameterByName(code, "luts")) p->unit[3] = int(sceGxmProgramParameterGetResourceIndex(t));
    for (int n = 0; n < UNIFORMS; n++)
        if (auto *u = sceGxmProgramFindParameterByName(code, uniform_name(n).c_str())) p->inputs.push_back({u, size_t(4 * n)});
    return p;
}

void begin(Image *target, Depth *depth, const float *clear, uint8_t clear_stencil) {
    gpu_lock.lock();
    drawing = target, target->scene = scene;
    drawing_depth = depth;
    if (depth) {
        depth->scene = scene;
        sceGxmDepthStencilSurfaceSetForceLoadMode(&depth->surface, clear ? SCE_GXM_DEPTH_STENCIL_FORCE_LOAD_DISABLED : SCE_GXM_DEPTH_STENCIL_FORCE_LOAD_ENABLED);
        if (clear) sceGxmDepthStencilSurfaceSetBackgroundDepth(&depth->surface, *clear), sceGxmDepthStencilSurfaceSetBackgroundStencil(&depth->surface, clear_stencil);
    }
    gxm::begin(target->target, depth ? &depth->surface : nullptr);
    set_up();
}

void draw(Program *p, const Sampler samplers[SAMPLERS], const Uniforms &uniforms, const Vertex *v, uint32_t count, DepthTest test,
          Cull cull) {
    set_depth_test(test), set_cull(cull);
    while (count) {
        if (ring_at + 3 * sizeof *v > RING) restart(), set_depth_test(test), set_cull(cull);
        uint32_t n = std::min({count, uint32_t((RING - ring_at) / sizeof *v) / 3 * 3, MAX_INDEX});
        std::memcpy(ring + ring_at, v, n * sizeof *v);
        draw_now(p, samplers, uniforms, reinterpret_cast<Vertex *>(ring + ring_at), n);
        ring_at += n * uint32_t(sizeof *v), v += n, count -= n;
    }
}

struct Mesh {
    const uint8_t *streams[12];
    const uint16_t *indices;
    uint32_t count;
};
constexpr uint32_t MESHES = 12 * 1024 * 1024;
uint8_t *mesh_memory = nullptr;
uint32_t meshes_at = 0;
std::vector<std::unique_ptr<Mesh>> meshes;

uint32_t bytes_of(const ShapeInput &in, const Shape *s) {
    uint32_t bytes = (in.count * 2 + 15) & ~15u;
    for (int i = 0; i < s->streams; i++) bytes += (in.vertices * uint32_t((s->strides[i] + 3) & ~3) + 15) & ~15u;
    return bytes;
}
// copies the streams and the indices to `to`, which has room for bytes_of()
Mesh lay_out(const ShapeInput &in, const Shape *s, uint8_t *to) {
    Mesh m{};
    for (int i = 0; i < s->streams; i++) {
        uint32_t stride = s->strides[i], padded = (stride + 3) & ~3u;
        if (stride == padded) std::memcpy(to, in.streams[i], size_t(in.vertices) * stride);
        else
            for (uint32_t v = 0; v < in.vertices; v++) std::memcpy(to + v * padded, in.streams[i] + v * stride, stride);
        m.streams[i] = to;
        to += (in.vertices * padded + 15) & ~15u;
    }
    std::memcpy(to, in.indices, in.count * 2);
    m.indices = reinterpret_cast<const uint16_t *>(to), m.count = in.count;
    return m;
}

Mesh *mesh(const ShapeInput &in, const Shape *s) {
    std::lock_guard lk(gpu_lock);
    if (!mesh_memory && !(mesh_memory = static_cast<uint8_t *>(gxm::alloc(gxm::Memory::Main, MESHES)))) return nullptr;
    uint32_t bytes = bytes_of(in, s);
    if (meshes_at + bytes > MESHES) return nullptr;
    meshes.push_back(std::make_unique<Mesh>(lay_out(in, s, mesh_memory + meshes_at)));
    meshes_at += bytes;
    return meshes.back().get();
}

void forget_meshes() {
    std::lock_guard lk(gpu_lock);
    wait_for(scene - 1);
    meshes.clear(), meshes_at = 0;
}

void draw(Program *p, const Sampler samplers[SAMPLERS], const Uniforms &uniforms, Shape *s, const ShapeUniforms &shape_uniforms, const ShapeInput &in,
          DepthTest test, Cull cull) {
    uint32_t bytes = bytes_of(in, s);
    if (bytes > RING) return;
    if (((ring_at + 15) & ~15u) + bytes > RING) restart();
    ring_at = (ring_at + 15) & ~15u;
    Mesh m = lay_out(in, s, ring + ring_at);
    ring_at += bytes;
    draw(p, samplers, uniforms, s, shape_uniforms, &m, test, cull);
}

void draw(Program *p, const Sampler samplers[SAMPLERS], const Uniforms &uniforms, Shape *s, const ShapeUniforms &shape_uniforms, const Mesh *m,
          DepthTest test, Cull cull) {
    set_depth_test(test), set_cull(cull);
    SceGxmContext *c = gxm::context();
    set_vertex(s->program);
    if (!set_fragment(p, samplers, uniforms)) return;
    void *buffer = nullptr;
    if (!s->inputs.empty()) {
        if (sceGxmReserveVertexDefaultUniformBuffer(c, &buffer) < 0) return void(failures++);
        for (auto &i : s->inputs) sceGxmSetUniformDataF(buffer, i.parameter, 0, i.floats, reinterpret_cast<const float *>(&shape_uniforms) + i.offset);
    }
    for (int i = 0; i < s->streams; i++) sceGxmSetVertexStream(c, unsigned(i), m->streams[i]);
    if (sceGxmDraw(c, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, m->indices, m->count) < 0) failures++;
}

void end() {
    gxm::end(work_of(drawing));
    scene_ended();
    drawing = nullptr, drawing_depth = nullptr;
    gpu_lock.unlock();
}

} // namespace backend

// ---- the console's screen ----

namespace screen {
void show(const compose::Piece *pieces, int count, backend::Image *const pictures[compose::SOURCES]) {
    using namespace backend;
    static Program *whole = compose::program(), *program = whole ? whole : compose::simple_program();
    if (!whole) count = std::min(count, 1);
    static Program *plain = backend::program("float4 main(float4 color : TEXCOORD0) : COLOR { return color; }\n", {});
    constexpr int SLOTS = 6, EACH = compose::VERTICES + 6; // no waiting for the GPU here: some pictures' vertices are in use
    static auto *vertices = static_cast<Vertex *>(gxm::alloc(gxm::Memory::Main, SLOTS * EACH * sizeof(Vertex)));
    static int slot = 0;
    static compose::Batch batches[compose::PIECES];
    if (!program || !plain || !vertices) return;
    {
        std::lock_guard lk(gpu_lock);
        if (!gxm::begin_frame()) return;
        set_up();
        Vertex *to = vertices + slot * EACH;
        slot = (slot + 1) % SLOTS;
        static Vertex built[compose::VERTICES]; // the GPU's memory is slow to go back and forth in
        int draws = compose::build(pieces, count, pictures, built, batches);
        uint32_t used = draws ? batches[draws - 1].first + batches[draws - 1].count : 0;
        std::memcpy(to, built, used * sizeof(Vertex));
        Uniforms u{};
        if (!count || pieces[0].to.w < compose::WIDTH || pieces[0].to.h < compose::HEIGHT) { // something shows beside it
            Vertex v[6] = {};
            for (int i = 0; i < 6; i++) {
                int corner = "012213"[i] - '0';
                v[i].position[0] = corner & 1 ? 1.0f : -1.0f, v[i].position[1] = corner & 2 ? 1.0f : -1.0f, v[i].position[2] = 0.5f, v[i].position[3] = 1, v[i].color[3] = 1;
            }
            std::memcpy(to + compose::VERTICES, v, sizeof v);
            draw_now(plain, nullptr, u, to + compose::VERTICES, 6);
        }
        static Program *whole_only = compose::plain_program(), *flat = compose::flat_program(), *fine = compose::fine_program();
        for (int i = 0; i < draws; i++) {
            Image *image = pictures[batches[i].source];
            Sampler s[SAMPLERS];
            s[0] = {image, true, CLAMP, CLAMP};
            compose::uniforms(image, &u);
            draw_now(batches[i].whole && batches[i].fine && fine ? fine : batches[i].whole && whole_only ? whole_only : batches[i].flat && flat ? flat : program, s, u, to + batches[i].first, batches[i].count);
        }
        gxm::end_frame_scene();
        scene_ended();
    }
    gxm::show_frame();
}
} // namespace screen

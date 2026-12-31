// backend.h on Direct3D 11's software device (WARP), to test the renderer on a PC. Textures come in the
// Vita's order and are put back in rows here, by the same rule the test card has checked on the console.
#include "gxm/backend.h"
#include "gxm/textures.h"

#include "log.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include <d3d11.h>
#include <d3dcompiler.h>

namespace backend {
const bool HLSL = true;
const std::atomic<float> *camera = nullptr; // where it is, for FRAME_COST

struct Image {
    Kind kind;
    int width, height;
    std::vector<uint32_t> memory;
    ID3D11Texture2D *texture = nullptr;
    ID3D11ShaderResourceView *view = nullptr;
    ID3D11RenderTargetView *target = nullptr;
};
struct Depth {
    int width, height;
    ID3D11Texture2D *texture = nullptr;
    ID3D11DepthStencilView *view = nullptr;
};
struct Shape {
    ID3D11VertexShader *shader = nullptr;
    ID3D11InputLayout *layout = nullptr;
    std::vector<Attribute> attributes;
    std::vector<uint8_t> strides;
    struct Input {
        uint32_t to, from, bytes;
    };
    std::vector<Input> inputs;
};
struct Program {
    ID3D11PixelShader *shader = nullptr;
    ID3D11BlendState *blend = nullptr;
    int texture[SAMPLERS] = {-1, -1, -1, -1}, sampler[SAMPLERS] = {-1, -1, -1, -1}; // the compiler numbers them as it likes
    struct Input {
        uint32_t to, from; // bytes in the constant buffer, floats in Uniforms
    };
    std::vector<Input> inputs;
    uint32_t id = 0;      // of its source
    int instructions = 0, reads = 0;
    bool discards = false, blends = false;
    uint32_t how = 0;     // blending and mask
};

int take_failures() { return 0; }
namespace {
// FRAME_COST=<file>: every half second, each draw of one picture: how many pixels the GPU works out for it, and by what program
struct Cost {
    int target_w, target_h, compare, write, cull;
    uint32_t vertices, texture;
    const Program *program;
    ID3D11Query *query, *front; // front: how many are nearer than what is there, before its own test on alpha
};
std::vector<Cost> costs;
bool costing = false;
int target_w = 0, target_h = 0;
std::recursive_mutex gpu_lock;
ID3D11Device *device;
ID3D11DeviceContext *context;
ID3D11VertexShader *vertex_shader;
ID3D11InputLayout *layout;
ID3D11RasterizerState *rasterizer[3]; // by Cull
std::map<uint64_t, ID3D11DepthStencilState *> depth_states;
bool has_depth = false;
ID3D11Buffer *vertex_buffer, *constants;
constexpr uint32_t MAX_VERTICES = 65535;

const char *VERTEX = R"(
void main(float4 p : A0, float4 c : A1, float3 t0 : A2, float2 t1 : A3, float2 t2 : A4, float4 q : A5, float3 v : A6, out float4 oc : TEXCOORD0,
          out float3 o0 : TEXCOORD1, out float2 o1 : TEXCOORD2, out float2 o2 : TEXCOORD3, out float4 oq : TEXCOORD4, out float3 ov : TEXCOORD5,
          out float2 od : TEXCOORD6, out float3 oNormal : TEXCOORD7, out float4 op : SV_Position) {
    float4 oQuat = q;
    op = p; od = p.zw; oc = saturate(c); o0 = t0; o1 = t1; o2 = t2; oq = q; ov = v;
)" NORMAL_FROM_QUAT "}";

ID3DBlob *compile(const std::string &source, const char *profile) {
    ID3DBlob *code = nullptr, *errors = nullptr;
    HRESULT r = D3DCompile(source.data(), source.size(), nullptr, nullptr, nullptr, "main", profile, D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY, 0,
                           &code, &errors);
    if (FAILED(r)) LOG("d3d: %s\n%s", errors ? static_cast<const char *>(errors->GetBufferPointer()) : "?", source.c_str());
    return FAILED(r) ? nullptr : code;
}
ID3DBlob *compile(const std::string &source, const char *profile);
// `again`: draws the same once more
template <typename F> void cost_of(const Program *p, uint32_t count, DepthTest test, Cull cull, const Image *image, bool before, F again) {
    if (!costing) return;
    if (before) {
        D3D11_QUERY_DESC d{D3D11_QUERY_PIPELINE_STATISTICS, 0};
        costs.push_back({target_w, target_h, test.compare, test.write, int(cull), count, image ? uint32_t(image->width << 16 | image->height) : 0, p, nullptr, nullptr});
        if (p->discards) { // this device works all of them out
            static ID3D11PixelShader *none = nullptr;
            static ID3D11DepthStencilState *states[8] = {};
            if (!none) {
                ID3DBlob *code = compile("float4 main() : SV_Target { return 0; }", "ps_4_0");
                device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &none);
            }
            auto &state = states[test.compare & 7];
            if (!state) {
                D3D11_DEPTH_STENCIL_DESC s{};
                s.DepthEnable = TRUE, s.DepthFunc = D3D11_COMPARISON_FUNC(test.compare == 1 ? 8 : test.compare == 0 ? 1 : test.compare == 2 ? 3 : test.compare == 3 ? 6 : test.compare == 4 ? 2 : test.compare == 5 ? 4 : test.compare == 6 ? 5 : 7);
                device->CreateDepthStencilState(&s, &state);
            }
            static ID3D11BlendState *hidden = nullptr;
            if (!hidden) {
                D3D11_BLEND_DESC b{};
                device->CreateBlendState(&b, &hidden);
            }
            ID3D11PixelShader *shader;
            ID3D11DepthStencilState *depth;
            ID3D11BlendState *blend;
            UINT reference, mask;
            float factor[4];
            context->PSGetShader(&shader, nullptr, nullptr), context->OMGetDepthStencilState(&depth, &reference), context->OMGetBlendState(&blend, factor, &mask);
            D3D11_QUERY_DESC o{D3D11_QUERY_OCCLUSION, 0};
            device->CreateQuery(&o, &costs.back().front);
            context->PSSetShader(none, nullptr, 0), context->OMSetDepthStencilState(state, 0), context->OMSetBlendState(hidden, nullptr, 0xFFFFFFFF);
            context->Begin(costs.back().front), again(), context->End(costs.back().front);
            context->PSSetShader(shader, nullptr, 0), context->OMSetDepthStencilState(depth, reference), context->OMSetBlendState(blend, factor, mask);
            if (shader) shader->Release();
            if (depth) depth->Release();
            if (blend) blend->Release();
        }
        device->CreateQuery(&d, &costs.back().query);
        context->Begin(costs.back().query);
    } else context->End(costs.back().query);
}
// from one copy of the top screen to the next
void cost_picture() {
    static const char *const to = std::getenv("FRAME_COST");
    if (!to) return;
    static auto began = std::chrono::steady_clock::now();
    static double next = 0;
    static std::FILE *file = std::fopen(to, "w");
    double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    if (costing) {
        std::fprintf(file, "picture %.2f at %.0f %.0f %.0f\n", now, camera ? camera[0].load() : 0, camera ? camera[1].load() : 0, camera ? camera[2].load() : 0);
        for (Cost &c : costs) {
            D3D11_QUERY_DATA_PIPELINE_STATISTICS s{};
            while (context->GetData(c.query, &s, sizeof s, 0) == S_FALSE) {}
            c.query->Release();
            if (UINT64 n = 0; c.front) {
                while (context->GetData(c.front, &n, sizeof n, 0) == S_FALSE) {}
                c.front->Release(), s.PSInvocations = n;
            }
            std::fprintf(file, "%dx%d v %u px %llu prog %08x how %08x ins %d reads %d%s%s z %d%s cull %d tex %ux%u\n", c.target_w, c.target_h, c.vertices, (unsigned long long)s.PSInvocations, c.program->id, c.program->how,
                         c.program->instructions, c.program->reads, c.program->discards ? " discards" : "", c.program->blends ? " blends" : "", c.compare, c.write ? "w" : "", c.cull, c.texture >> 16, c.texture & 0xFFFF);
        }
        std::fflush(file);
        costs.clear(), costing = false, next = now + 0.5;
    } else costing = now >= next;
}
} // namespace

bool init() {
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))) return false;
    ID3DBlob *code = compile(VERTEX, "vs_4_0");
    if (!code) return false;
    device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &vertex_shader);
    const D3D11_INPUT_ELEMENT_DESC in[7] = {
        {"A", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"A", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, color), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"A", 2, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, tex0), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"A", 3, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, tex1), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"A", 4, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, tex2), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"A", 5, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, quat), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"A", 6, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, view), D3D11_INPUT_PER_VERTEX_DATA, 0}};
    device->CreateInputLayout(in, 7, code->GetBufferPointer(), code->GetBufferSize(), &layout);
    D3D11_RASTERIZER_DESC r{};
    r.FillMode = D3D11_FILL_SOLID, r.CullMode = D3D11_CULL_NONE, r.DepthClipEnable = TRUE;
    device->CreateRasterizerState(&r, &rasterizer[0]);
    r.CullMode = D3D11_CULL_BACK, device->CreateRasterizerState(&r, &rasterizer[1]); // clockwise is the front here
    r.CullMode = D3D11_CULL_FRONT, device->CreateRasterizerState(&r, &rasterizer[2]);
    D3D11_BUFFER_DESC b{MAX_VERTICES * sizeof(Vertex), D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
    device->CreateBuffer(&b, nullptr, &vertex_buffer);
    D3D11_BUFFER_DESC c{sizeof(Uniforms), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    device->CreateBuffer(&c, nullptr, &constants);
    return layout && vertex_buffer && constants;
}
bool etc1() { return true; }

// POOL=<MB>: as if there were only so much memory for images, as on the console
static std::atomic<long long> used_in_all{0};
static long long pool() {
    static const long long all = std::getenv("POOL") ? std::atoll(std::getenv("POOL")) << 20 : 0;
    return all;
}
static long long bytes_of(Kind kind, int w, int h) { return kind == Kind::Etc1 ? w * h / 2 : (kind == Kind::Target ? (w + 63) & ~63 : w) * h * 4; }

static std::set<const Image *> living;
bool alive(const Image *i) { // for headless.cpp: whether what the console would show is still there
    std::lock_guard lk(gpu_lock);
    return !i || living.count(i);
}
Image *create(Kind kind, int w, int h) {
    std::lock_guard lk(gpu_lock);
    const long long bytes = bytes_of(kind, w, h);
    if (pool() && used_in_all + bytes > pool()) return nullptr;
    used_in_all += bytes;
    auto *i = new Image{kind, w, h, {}};
    i->memory.resize(size_t(w) * h);
    D3D11_TEXTURE2D_DESC d{UINT(w), UINT(h), 1, 1, kind == Kind::Table ? DXGI_FORMAT_R16G16_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT,
                           D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, 0};
    device->CreateTexture2D(&d, nullptr, &i->texture);
    device->CreateShaderResourceView(i->texture, nullptr, &i->view);
    device->CreateRenderTargetView(i->texture, nullptr, &i->target);
    living.insert(i);
    return i;
}
void destroy(Image *i) {
    std::lock_guard lk(gpu_lock);
    i->target->Release(), i->view->Release(), i->texture->Release();
    used_in_all -= bytes_of(i->kind, i->width, i->height);
    living.erase(i);
    delete i;
}
void is_of_screen(Image *, int) {}
size_t room_left() { return pool() ? size_t(std::max(pool() - used_in_all, 0ll)) : 64 << 20; }
int width(const Image *i) { return i->width; }
int height(const Image *i) { return i->height; }
uint32_t *pixels(Image *i, int *stride) { return *stride = i->width, i->memory.data(); }
uint32_t *unused_pixels(Image *i, int *stride) { return pixels(i, stride); }

Depth *create_depth(int w, int h) {
    std::lock_guard lk(gpu_lock);
    auto *d = new Depth{w, h};
    D3D11_TEXTURE2D_DESC t{UINT(w), UINT(h), 1, 1, DXGI_FORMAT_D24_UNORM_S8_UINT, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL, 0, 0};
    device->CreateTexture2D(&t, nullptr, &d->texture);
    device->CreateDepthStencilView(d->texture, nullptr, &d->view);
    return d;
}
void destroy(Depth *d) {
    std::lock_guard lk(gpu_lock);
    d->view->Release(), d->texture->Release();
    delete d;
}
static void copy_depth(Depth *d, uint32_t *rows, bool to_gpu) {
    std::lock_guard lk(gpu_lock);
    D3D11_TEXTURE2D_DESC t;
    d->texture->GetDesc(&t);
    t.Usage = D3D11_USAGE_STAGING, t.BindFlags = 0, t.CPUAccessFlags = to_gpu ? D3D11_CPU_ACCESS_WRITE : D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *copy;
    device->CreateTexture2D(&t, nullptr, &copy);
    if (!to_gpu) context->CopyResource(copy, d->texture);
    D3D11_MAPPED_SUBRESOURCE m;
    context->Map(copy, 0, to_gpu ? D3D11_MAP_WRITE : D3D11_MAP_READ, 0, &m);
    for (int y = 0; y < d->height; y++) {
        auto *there = static_cast<uint8_t *>(m.pData) + y * m.RowPitch;
        uint32_t *here = rows + y * d->width;
        std::memcpy(to_gpu ? static_cast<void *>(there) : here, to_gpu ? static_cast<const void *>(here) : there, size_t(d->width) * 4);
    }
    context->Unmap(copy, 0);
    if (to_gpu) context->CopyResource(d->texture, copy);
    copy->Release();
}
void write(Depth *d, const uint32_t *rows) { copy_depth(d, const_cast<uint32_t *>(rows), true); }
void read(Depth *d, uint32_t *rows) { copy_depth(d, rows, false); }

void written(Image *i) {
    std::lock_guard lk(gpu_lock);
    uint32_t w = uint32_t(i->width), h = uint32_t(i->height);
    std::vector<uint32_t> rows = i->memory;
    if (i->kind == Kind::Texture) {
        for (uint32_t y = 0; y < h; y++)
            for (uint32_t x = 0; x < w; x++) rows[y * w + x] = i->memory[pica::gpu::gpu_order(x, y, w, h)];
    } else if (i->kind == Kind::Etc1) { // colors first, then the texels' bits; one block at a time through the game's own format
        for (uint32_t y = 0; y < h; y++)
            for (uint32_t x = 0; x < w; x++) {
                const uint32_t *b = &i->memory[2 * pica::gpu::gpu_order(x / 4, y / 4, w / 4, h / 4)];
                uint32_t tile[8] = {b[1], b[0], b[1], b[0], b[1], b[0], b[1], b[0]}, out[64];
                pica::Texture t;
                t.data = reinterpret_cast<uint8_t *>(tile), t.width = t.height = 8, t.format = 12;
                pica::gpu::texture_to_rows(t, out, 8);
                rows[y * w + x] = out[y % 4 * 8 + x % 4];
            }
    }
    context->UpdateSubresource(i->texture, 0, nullptr, rows.data(), w * 4, 0);
}

void read(Image *i, uint32_t *rows) {
    std::lock_guard lk(gpu_lock);
    D3D11_TEXTURE2D_DESC d;
    i->texture->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING, d.BindFlags = 0, d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *copy;
    device->CreateTexture2D(&d, nullptr, &copy);
    context->CopyResource(copy, i->texture);
    D3D11_MAPPED_SUBRESOURCE m;
    context->Map(copy, 0, D3D11_MAP_READ, 0, &m);
    for (int y = 0; y < i->height; y++) std::memcpy(rows + y * i->width, static_cast<uint8_t *>(m.pData) + y * m.RowPitch, size_t(i->width) * 4);
    context->Unmap(copy, 0);
    copy->Release();
}

// LATE_SHAPES=<ms>: as if compiling took that long, to try what is done meanwhile
bool shape_ready(const std::string &source) {
    static const int late = std::getenv("LATE_SHAPES") ? std::atoi(std::getenv("LATE_SHAPES")) : 0;
    static std::map<std::string, std::chrono::steady_clock::time_point> asked;
    auto now = std::chrono::steady_clock::now();
    return now - asked.try_emplace(source, now).first->second >= std::chrono::milliseconds(late);
}

bool program_ready(const std::string &source) { return shape_ready(source); }
bool same_depths() {
    static const bool once = std::getenv("ONE_STEP"); // ONE_STEP: as if they weren't
    return !once;
}

Shape *shape(const std::string &source, const Attribute *attributes, int count, const uint8_t *strides, int streams) {
    std::lock_guard lk(gpu_lock);
    ID3DBlob *code = compile(source, "vs_4_0");
    if (!code) return nullptr;
    auto *s = new Shape;
    s->attributes.assign(attributes, attributes + count), s->strides.assign(strides, strides + streams);
    device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &s->shader);
    D3D11_INPUT_ELEMENT_DESC in[12];
    for (int i = 0; i < count; i++) // all as four floats, made by draw()
        in[i] = {"A", attributes[i].number, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, UINT(16 * i), D3D11_INPUT_PER_VERTEX_DATA, 0};
    device->CreateInputLayout(in, UINT(count), code->GetBufferPointer(), code->GetBufferSize(), &s->layout);
    ID3D11ShaderReflection *r;
    D3DReflect(code->GetBufferPointer(), code->GetBufferSize(), IID_ID3D11ShaderReflection, reinterpret_cast<void **>(&r));
    if (auto *cb = r->GetConstantBufferByIndex(0)) {
        D3D11_SHADER_BUFFER_DESC bd;
        if (SUCCEEDED(cb->GetDesc(&bd)))
            for (UINT i = 0; i < bd.Variables; i++) {
                D3D11_SHADER_VARIABLE_DESC v;
                cb->GetVariableByIndex(i)->GetDesc(&v);
                std::string n = v.Name;
                uint32_t from = n == "c" ? 0 : n[0] == 'f' ? uint32_t(offsetof(ShapeUniforms, f)) + 16 * uint32_t(std::atoi(n.c_str() + 1))
                              : n == "view" ? uint32_t(offsetof(ShapeUniforms, view)) : n == "range" ? uint32_t(offsetof(ShapeUniforms, range)) : uint32_t(offsetof(ShapeUniforms, bounds));
                s->inputs.push_back({v.StartOffset, from, v.Size});
            }
    }
    return s;
}

Program *program(const std::string &source, const Output &o, Shape *) {
    std::lock_guard lk(gpu_lock);
    ID3DBlob *code = compile(source, "ps_4_0");
    if (!code) return nullptr;
    auto *p = new Program;
    device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &p->shader);
    ID3D11ShaderReflection *r;
    D3DReflect(code->GetBufferPointer(), code->GetBufferSize(), IID_ID3D11ShaderReflection, reinterpret_cast<void **>(&r));
    D3D11_SHADER_DESC all;
    r->GetDesc(&all);
    for (UINT i = 0; i < all.BoundResources; i++) {
        D3D11_SHADER_INPUT_BIND_DESC b;
        r->GetResourceBindingDesc(i, &b);
        const char *name = b.Name + (b.Name[0] == '$'); // it adds one
        int unit = !std::strncmp(name, "tex", 3) ? name[3] - '0' : !std::strcmp(name, "luts") ? 3 : -1;
        if (unit >= 0) (b.Type == D3D_SIT_SAMPLER ? p->sampler : p->texture)[unit] = int(b.BindPoint);
    }
    if (auto *cb = r->GetConstantBufferByIndex(0)) {
        D3D11_SHADER_BUFFER_DESC bd;
        if (SUCCEEDED(cb->GetDesc(&bd)))
            for (UINT i = 0; i < bd.Variables; i++) {
                D3D11_SHADER_VARIABLE_DESC v;
                cb->GetVariableByIndex(i)->GetDesc(&v);
                for (int n = 0; n < UNIFORMS; n++)
                    if (v.Name == uniform_name(n)) p->inputs.push_back({v.StartOffset, uint32_t(4 * n)});
            }
    }
    for (char c : source) p->id = p->id * 31 + uint8_t(c);
    p->instructions = int(all.InstructionCount), p->reads = int(all.TextureNormalInstructions), p->discards = source.find("discard") != std::string::npos || source.find("clip(") != std::string::npos;
    p->blends = o.blend, p->how = o.blend ? o.blend_func ^ uint32_t(o.mask) << 3 : uint32_t(o.mask);
    D3D11_BLEND_DESC b{};
    auto &t = b.RenderTarget[0];
    t.RenderTargetWriteMask = UINT8(o.mask);
    t.BlendEnable = o.blend;
    static constexpr D3D11_BLEND_OP OPS[8] = {D3D11_BLEND_OP_ADD, D3D11_BLEND_OP_SUBTRACT, D3D11_BLEND_OP_REV_SUBTRACT, D3D11_BLEND_OP_MIN,
                                              D3D11_BLEND_OP_MAX, D3D11_BLEND_OP_ADD, D3D11_BLEND_OP_ADD, D3D11_BLEND_OP_ADD};
    auto factor = [](uint32_t f, bool alpha) {
        f &= 15;
        if (alpha && f >= 2 && f <= 5) f += 4;
        if (f == 15 || (alpha && f == 14)) f = 1;
        static constexpr D3D11_BLEND F[10] = {D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_SRC_COLOR, D3D11_BLEND_INV_SRC_COLOR, D3D11_BLEND_DEST_COLOR,
                                              D3D11_BLEND_INV_DEST_COLOR, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_DEST_ALPHA,
                                              D3D11_BLEND_INV_DEST_ALPHA};
        return f == 14 ? D3D11_BLEND_SRC_ALPHA_SAT : F[f < 10 ? f : 0];
    };
    uint32_t f = o.blend_func;
    t.BlendOp = OPS[f & 7], t.BlendOpAlpha = OPS[f >> 8 & 7];
    t.SrcBlend = factor(f >> 16, false), t.DestBlend = factor(f >> 20, false);
    t.SrcBlendAlpha = factor(f >> 24, true), t.DestBlendAlpha = factor(f >> 28, true);
    device->CreateBlendState(&b, &p->blend);
    return p;
}

void begin(Image *i, Depth *depth, const float *clear, uint8_t clear_stencil) {
    gpu_lock.lock();
    ID3D11ShaderResourceView *none[SAMPLERS] = {};
    context->PSSetShaderResources(0, SAMPLERS, none);
    has_depth = depth;
    if (i->width == 400 && i->height == 240) cost_picture(); // the copy of the top screen
    target_w = i->width, target_h = i->height;
    context->OMSetRenderTargets(1, &i->target, depth ? depth->view : nullptr);
    if (depth && clear) context->ClearDepthStencilView(depth->view, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, *clear, clear_stencil);
    D3D11_VIEWPORT v{0, 0, float(i->width), float(i->height), 0, 1};
    context->RSSetViewports(1, &v);
}

static void set_fragment(Program *p, const Sampler s[SAMPLERS], const Uniforms &u, DepthTest test, Cull cull) {
    if (!has_depth) test = {};
    const StencilTest &stencil = test.stencil;
    uint64_t key = uint64_t(test.compare | test.write << 3);
    if (stencil.on)
        key |= 1ull << 4 | uint64_t(stencil.compare & 7) << 8 | uint64_t(stencil.fails & 7) << 12 | uint64_t(stencil.too_deep & 7) << 16 | uint64_t(stencil.passes & 7) << 20 |
               uint64_t(stencil.mask) << 24 | uint64_t(stencil.write_mask) << 32;
    auto &depth_state = depth_states[key];
    if (!depth_state) {
        static constexpr D3D11_COMPARISON_FUNC COMPARE[8] = {D3D11_COMPARISON_NEVER, D3D11_COMPARISON_ALWAYS, D3D11_COMPARISON_EQUAL, D3D11_COMPARISON_NOT_EQUAL,
                                                             D3D11_COMPARISON_LESS, D3D11_COMPARISON_LESS_EQUAL, D3D11_COMPARISON_GREATER, D3D11_COMPARISON_GREATER_EQUAL};
        D3D11_DEPTH_STENCIL_DESC d{};
        d.DepthEnable = TRUE, d.DepthFunc = COMPARE[test.compare & 7];
        d.DepthWriteMask = test.write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        if (stencil.on) {
            d.StencilEnable = TRUE, d.StencilReadMask = stencil.mask, d.StencilWriteMask = stencil.write_mask;
            auto change = [](uint8_t op) { return D3D11_STENCIL_OP((op & 7) + 1); }; // the same ones, counted from 1
            d.FrontFace = d.BackFace = {change(stencil.fails), change(stencil.too_deep), change(stencil.passes), COMPARE[stencil.compare & 7]};
        }
        device->CreateDepthStencilState(&d, &depth_state);
    }
    float block[sizeof(Uniforms) / sizeof(float)] = {};
    for (auto &i : p->inputs) std::memcpy(reinterpret_cast<uint8_t *>(block) + i.to, reinterpret_cast<const float *>(&u) + i.from, 16);
    context->UpdateSubresource(constants, 0, nullptr, block, 0, 0);
    for (UINT k = 0; k < SAMPLERS; k++) {
        if (!s[k].image) continue;
        static std::map<uint32_t, ID3D11SamplerState *> samplers;
        auto &state = samplers[uint32_t(s[k].linear) | s[k].s << 1 | s[k].t << 3];
        if (!state) {
            static constexpr D3D11_TEXTURE_ADDRESS_MODE W[3] = {D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_MIRROR};
            D3D11_SAMPLER_DESC d{};
            d.Filter = s[k].linear ? D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_POINT;
            d.AddressU = W[s[k].s], d.AddressV = W[s[k].t], d.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            d.ComparisonFunc = D3D11_COMPARISON_NEVER;
            device->CreateSamplerState(&d, &state);
        }
        if (p->texture[k] >= 0) context->PSSetShaderResources(UINT(p->texture[k]), 1, &s[k].image->view);
        if (p->sampler[k] >= 0) context->PSSetSamplers(UINT(p->sampler[k]), 1, &state);
    }
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->PSSetShader(p->shader, nullptr, 0);
    context->PSSetConstantBuffers(0, 1, &constants);
    context->RSSetState(rasterizer[int(cull)]);
    context->OMSetDepthStencilState(depth_state, stencil.reference);
    context->OMSetBlendState(p->blend, nullptr, 0xFFFFFFFF);
}

void draw(Program *p, const Sampler s[SAMPLERS], const Uniforms &u, const Vertex *v, uint32_t count, DepthTest test, Cull cull) {
    set_fragment(p, s, u, test, cull);
    while (count) {
        uint32_t n = count < MAX_VERTICES ? count : MAX_VERTICES;
        D3D11_MAPPED_SUBRESOURCE m;
        context->Map(vertex_buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &m);
        std::memcpy(m.pData, v, n * sizeof *v);
        context->Unmap(vertex_buffer, 0);
        UINT stride = sizeof(Vertex), offset = 0;
        context->IASetVertexBuffers(0, 1, &vertex_buffer, &stride, &offset);
        context->IASetInputLayout(layout);
        context->VSSetShader(vertex_shader, nullptr, 0);
        cost_of(p, n, has_depth ? test : DepthTest{}, cull, s[0].image, true, [&] { context->Draw(n, 0); });
        context->Draw(n, 0);
        cost_of(p, n, test, cull, nullptr, false, [] {});
        v += n, count -= n;
    }
}

void draw(Program *p, const Sampler s[SAMPLERS], const Uniforms &u, Shape *shape, const ShapeUniforms &su, const ShapeInput &in, DepthTest test, Cull cull) {
    set_fragment(p, s, u, test, cull);
    size_t each = shape->attributes.size() * 4;
    std::vector<float> v(in.vertices * each);
    for (size_t i = 0; i < in.vertices; i++)
        for (size_t a = 0; a < shape->attributes.size(); a++) {
            const Attribute &from = shape->attributes[a];
            const uint8_t *d = in.streams[from.stream] + i * shape->strides[from.stream] + from.offset;
            float *to = &v[i * each + 4 * a];
            to[3] = 1;
            for (int c = 0; c < from.count; c++) {
                if (from.type == 0) to[c] = float(int8_t(d[c]));
                else if (from.type == 1) to[c] = float(d[c]);
                else if (from.type == 2) to[c] = float(int16_t(d[2 * c] | d[2 * c + 1] << 8));
                else std::memcpy(&to[c], d + 4 * c, 4);
            }
        }
    uint8_t block[sizeof(ShapeUniforms)] = {};
    for (auto &i : shape->inputs) std::memcpy(block + i.to, reinterpret_cast<const uint8_t *>(&su) + i.from, i.bytes);
    auto buffer = [](const void *data, size_t bytes, UINT bind) {
        D3D11_BUFFER_DESC d{UINT(bytes), D3D11_USAGE_IMMUTABLE, bind, 0, 0, 0};
        D3D11_SUBRESOURCE_DATA from{data, 0, 0};
        ID3D11Buffer *b = nullptr;
        device->CreateBuffer(&d, &from, &b);
        return b;
    };
    ID3D11Buffer *vb = buffer(v.data(), v.size() * 4, D3D11_BIND_VERTEX_BUFFER), *ib = buffer(in.indices, in.count * 2, D3D11_BIND_INDEX_BUFFER),
                 *cb = buffer(block, sizeof block, D3D11_BIND_CONSTANT_BUFFER);
    UINT stride = UINT(each * 4), offset = 0;
    context->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    context->IASetIndexBuffer(ib, DXGI_FORMAT_R16_UINT, 0);
    context->IASetInputLayout(shape->layout);
    context->VSSetShader(shape->shader, nullptr, 0);
    context->VSSetConstantBuffers(0, 1, &cb);
    cost_of(p, in.count, has_depth ? test : DepthTest{}, cull, s[0].image, true, [&] { context->DrawIndexed(in.count, 0, 0); });
    context->DrawIndexed(in.count, 0, 0);
    cost_of(p, in.count, test, cull, nullptr, false, [] {});
    vb->Release(), ib->Release(), cb->Release();
}

struct Mesh {
    std::vector<uint8_t> streams[12];
    std::vector<uint16_t> indices;
    ShapeInput in{};
};
static std::vector<std::unique_ptr<Mesh>> meshes;
static size_t mesh_bytes = 0;
Mesh *mesh(const ShapeInput &in, const Shape *shape) {
    static const size_t room = std::getenv("MESH_ROOM") ? size_t(std::atoi(std::getenv("MESH_ROOM"))) * 1024 : 12 * 1024 * 1024;
    size_t bytes = in.count * 2;
    for (uint32_t s : shape->strides) bytes += size_t(s) * in.vertices;
    if (mesh_bytes + bytes > room) return nullptr;
    mesh_bytes += bytes;
    auto m = std::make_unique<Mesh>();
    m->in = in;
    for (size_t s = 0; s < shape->strides.size(); s++) {
        m->streams[s].assign(in.streams[s], in.streams[s] + size_t(shape->strides[s]) * in.vertices);
        m->in.streams[s] = m->streams[s].data();
    }
    m->indices.assign(in.indices, in.indices + in.count), m->in.indices = m->indices.data();
    meshes.push_back(std::move(m));
    return meshes.back().get();
}
void forget_meshes() { meshes.clear(), mesh_bytes = 0; }
void draw(Program *p, const Sampler s[SAMPLERS], const Uniforms &u, Shape *shape, const ShapeUniforms &su, const Mesh *m, DepthTest test, Cull cull) {
    draw(p, s, u, shape, su, m->in, test, cull);
}

void end() {
    context->OMSetRenderTargets(0, nullptr, nullptr);
    gpu_lock.unlock();
}
} // namespace backend

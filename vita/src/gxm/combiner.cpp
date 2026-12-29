#include "combiner.h"

#include "video/internal.h"

#include <algorithm>
#include <cstdio>

namespace pica::gpu {
namespace {
constexpr uint32_t STAGE[6] = {0x0C0, 0x0C8, 0x0D0, 0x0D8, 0x0F0, 0x0F8};
constexpr uint32_t UNIT_PARAM[3] = {TEX0_PARAM, 0x093, 0x09B}, UNIT_BORDER[3] = {TEX0_BORDER, 0x091, 0x099};

// a stage's word: sources (bits 0-11), operands (12-23), operation (24-27), scale (28-29)
constexpr uint32_t PASS = 0xF; // the previous stage's result, as it is
constexpr uint32_t WHITE = 1u << 31; // the lighting's primary color is: nothing to work out

// config: number of stages (bits 0-2), stages that update the buffer's color (4-7) and alpha (8-11),
// alpha test (12-14, 1 when off), projected texture 0 (15), unit 2 at unit 1's coordinates (16),
// units sampled (17-19), their border on s (20-22) and t (23-25), fog (26), from the far end (27),
// units with a border and a linear filter (28-30), WHITE (31)
int stages(const Combiner &c) { return int(c.config & 7); }

int sources_used(uint32_t op) { return op == 0 ? 1 : op == 4 || op == 8 || op == 9 ? 3 : 2; }

// what an operation doesn't read is left out, so that it doesn't make another program
uint32_t stage_word(uint32_t sources, uint32_t operands, uint32_t op, uint32_t scale) {
    if (op > 9 || op == 0) op = 0;
    uint32_t used = (1u << (4 * sources_used(op))) - 1;
    return (sources & used) | (operands & used) << 12 | op << 24 | (scale == 3 ? 2 : scale) << 28;
}

std::string source(uint32_t id, int stage, const Combiner &c) {
    switch (id) {
    case 0: return "primary";
    case 1:
    case 2: return id == 1 && (c.config & WHITE) ? "white" : !c.lights[0] ? "none" : id == 1 ? "lit0" : "lit1";
    case 3:
    case 4:
    case 5: return c.samples(int(id - 3)) ? "t" + std::to_string(id - 3) : "none";
    case 0xD: return "kept";
    case 0xE: return "c" + std::to_string(stage);
    case 0xF: return "previous";
    default: return "none"; // the procedural texture
    }
}

std::string color_operand(const std::string &s, uint32_t op) {
    switch (op) {
    case 1: return "(1.0f - " + s + ".rgb)";
    case 2: return s + ".aaa";
    case 3: return "(1.0f - " + s + ".aaa)";
    case 4: return s + ".rrr";
    case 5: return "(1.0f - " + s + ".rrr)";
    case 8: return s + ".ggg";
    case 9: return "(1.0f - " + s + ".ggg)";
    case 12: return s + ".bbb";
    case 13: return "(1.0f - " + s + ".bbb)";
    default: return s + ".rgb";
    }
}

std::string alpha_operand(const std::string &s, uint32_t op) {
    std::string channel = s + "." + "argb"[(op >> 1) & 3];
    return op & 1 ? "(1.0f - " + channel + ")" : channel;
}

std::string combine(uint32_t op, const std::string v[3]) {
    const std::string &a = v[0], &b = v[1], &c = v[2];
    switch (op) {
    case 1: return a + " * " + b;
    case 2: return a + " + " + b;
    case 3: return a + " + " + b + " - 0.50196f";
    case 4: return a + " * " + c + " + " + b + " * (1.0f - " + c + ")";
    case 5: return a + " - " + b;
    case 8: return a + " * " + b + " + " + c;
    case 9: return "saturate(" + a + " + " + b + ") * " + c;
    default: return a;
    }
}
} // namespace

bool Combiner::samples(int unit) const { return config >> (17 + unit) & 1; }

Combiner latch_combiner(uint32_t units) {
    Combiner c;
    uint32_t count = 0;
    for (uint32_t i = 0; i < 6; i++) {
        const uint32_t *r = &regs[STAGE[i]];
        uint32_t alpha_operands = 0;
        for (int k = 0; k < 3; k++) alpha_operands |= ((r[1] >> (12 + 4 * k)) & 7) << (4 * k);
        uint32_t color = stage_word(r[0] & 0xFFF, r[1] & 0xFFF, r[2] & 0xF, r[4] & 3);
        uint32_t alpha = stage_word((r[0] >> 16) & 0xFFF, alpha_operands, (r[2] >> 16) & 0xF, (r[4] >> 16) & 3);
        c.stage[2 * i] = color, c.stage[2 * i + 1] = alpha;
        if (color != PASS || alpha != PASS) count = i + 1;
    }
    for (uint32_t i = 2 * count; i < 12; i++) c.stage[i] = 0;
    uint32_t buffer = regs[TEV_BUFFER_CONFIG], keep = count > 1 ? (1u << (count - 1)) - 1 : 0;
    c.config = count | ((buffer >> 8) & 0xF & keep) << 4 | ((buffer >> 12) & 0xF & keep) << 8;
    if ((buffer & 7) == 5) c.config |= 1u << 26 | (buffer >> 16 & 1) << 27;
    uint32_t test = regs[ALPHA_TEST];
    c.config |= (test & 1 ? (test >> 4) & 7 : 1) << 12;

    bool used[16] = {};
    for (uint32_t i = 0; i < 2 * count; i++)
        for (int k = 0; k < sources_used(c.stage[i] >> 24 & 0xF); k++) used[c.stage[i] >> (4 * k) & 0xF] = true;
    if (used[1] || used[2]) c.lights = latch_lights();
    if (used[1] && lights_are_white(c.lights)) {
        c.config |= WHITE;
        if (!used[2]) c.lights = {};
    }
    for (uint32_t u = 0; u < 3; u++) {
        if (!(used[3 + u] || lights_sample(c.lights, int(u))) || !(units >> u & 1)) continue;
        uint32_t param = regs[UNIT_PARAM[u]];
        c.config |= 1u << (17 + u);
        if (((param >> 12) & 3) == 1) c.config |= 1u << (20 + u);
        if (((param >> 8) & 3) == 1) c.config |= 1u << (23 + u);
        if ((((param >> 12) & 3) == 1 || ((param >> 8) & 3) == 1) && (param >> 1 & 1)) c.config |= 1u << (28 + u);
    }
    if (c.samples(0) && ((regs[TEX0_PARAM] >> 28) & 7) == 3) c.config |= 1u << 15;
    if (c.samples(2) && ((regs[TEX_CONFIG] >> 13) & 1)) c.config |= 1u << 16;
    return c;
}

void latch_uniforms(const Combiner &c, backend::Uniforms *u, float (*row_of)(int)) {
    auto color = [](uint32_t v, float *to) {
        for (int i = 0; i < 4; i++) to[i] = float(v >> (8 * i) & 0xFF) / 255.0f;
    };
    for (int i = 0; i < stages(c); i++) color(regs[STAGE[i] + 3], u->k[i]);
    color(regs[TEV_BUFFER_COLOR], u->buffer0);
    for (int i = 0; i < 3; i++) {
        color(regs[UNIT_BORDER[i]], u->border[i]);
        uint32_t size = regs[UNIT_BORDER[i] + 1];
        u->size[i][0] = float(size >> 16 & 0x7FF), u->size[i][1] = float(size & 0x7FF);
    }
    const uint32_t test = c.config >> 12 & 7;
    u->misc[0] = float((regs[ALPHA_TEST] >> 8) & 0xFF);
    u->misc[1] = (u->misc[0] + (test == 5 || test == 6 ? 0.5f : -0.5f)) / 255.0f; // from where on an alpha is rounded to more than that; to that
    latch_light_uniforms(c.lights, u, row_of);
    if (c.fog()) color(regs[FOG_COLOR], u->fog), u->fog[3] = row_of(24);
}

int dialect = 0;

namespace {
std::string replaced(std::string text, const std::string &what, const std::string &by) {
    for (size_t at = 0; (at = text.find(what, at)) != std::string::npos; at += by.size()) text.replace(at, what.size(), by);
    return text;
}
// 1.0f to 1.0h: with one of 32 bits in it, all of a product is worked out in as many
std::string with_suffix(std::string text, char from, char to) {
    for (size_t i = 1; i < text.size(); i++)
        if (text[i] == from && text[i - 1] >= '0' && text[i - 1] <= '9') text[i] = to;
    return text;
}
} // namespace

// The vertex programs turn v around, as rows are in the order of the game's memory: a texture is read at a place that comes from them as it
// is wherever that can be. This GPU has it ready before the program begins then
std::string fragment_source(const Combiner &c, bool hlsl, uint8_t style) {
    std::string body, parameters;
    auto uniform = [&](const std::string &name) { parameters += ",\n    uniform float4 " + name; };
    for (int u = 0; u < 3; u++) {
        if (!c.samples(u)) continue;
        std::string n = std::to_string(u);
        parameters += ",\n    uniform sampler2D tex" + n + (hlsl ? " : register(s" + n + ")" : " : TEXUNIT" + n);
        bool projected = u == 0 && (c.config >> 15 & 1);
        std::string at = projected ? "float2(at0.x / at0.z, 1.0f - (1.0f - at0.y) / at0.z)" : u == 0 ? "at0.xy" : u == 2 && (c.config >> 16 & 1) ? "at1" : "at" + n;
        std::string outside, share; // share: how much of a filtered texel is the texture's, near its edges
        for (int axis = 0; axis < 2; axis++)
            if (c.config >> (20 + 3 * axis + u) & 1) {
                std::string xy = axis ? ".y" : ".x", v = "uv" + n + xy, size = " * size" + n + xy + " + 0.5f)";
                outside += (outside.empty() ? "" : " || ") + v + " < 0.0f || " + v + " > 1.0f";
                share += (share.empty() ? "" : " * ") + ("saturate(" + v + size) + " * saturate((1.0f - " + v + ")" + size;
            }
        if (outside.empty()) {
            body += "    half4 t" + n + " = tex2D<half4>(tex" + n + ", " + at + ");\n";
            continue;
        }
        body += "    float2 uv" + n + " = " + at + ";\n    half4 t" + n + " = tex2D<half4>(tex" + n + ", uv" + n + "), edge" + n + " = border" + n + ";\n";
        uniform("border" + n);
        if (c.config >> (28 + u) & 1) body += "    half share" + n + " = " + share + ";\n    t" + n + " = lerp(edge" + n + ", t" + n + ", share" + n + ");\n", uniform("size" + n);
        else body += "    if (" + outside + ") t" + n + " = edge" + n + ";\n";
    }
    if (c.tables()) parameters += std::string(",\n    uniform sampler2D luts") + (hlsl ? " : register(s3)" : " : TEXUNIT3");
    if (c.lights[0]) {
        for (int u = 0; u < 3; u++) // a unit without a texture reads as zero
            if (lights_sample(c.lights, u) && !c.samples(u)) body += "    float4 t" + std::to_string(u) + " = float4(0.0f, 0.0f, 0.0f, 0.0f);\n";
        std::string names;
        light_source(c.lights, &body, &names);
        for (size_t at = 1; at < names.size();) {
            size_t end = std::min(names.find(' ', at), names.size());
            std::string name = names.substr(at, end - at);
            if (name != "luts") uniform(name);
            at = end + 1;
        }
    }
    bool buffer = false, konst[6] = {}, none = false, white = false;
    int count = stages(c);
    std::string combine_text;
    for (int i = 0; i < count; i++) {
        std::string part[2];
        for (int alpha = 0; alpha < 2; alpha++) {
            uint32_t w = c.stage[2 * i + alpha], op = w >> 24 & 0xF;
            std::string v[3];
            for (int k = 0; k < sources_used(op); k++) {
                uint32_t id = w >> (4 * k) & 0xF, operand = w >> (12 + 4 * k) & 0xF;
                std::string s = source(id, i, c);
                buffer |= id == 0xD, none |= s == "none", white |= s == "white";
                if (id == 0xE) konst[i] = true;
                v[k] = alpha ? alpha_operand(s, operand) : color_operand(s, operand);
            }
            std::string e;
            if (!alpha && (op == 6 || op == 7)) e = "dot(" + v[0] + " * 2.0f - 1.0f, " + v[1] + " * 2.0f - 1.0f)";
            else e = combine(op, v);
            uint32_t scale = w >> 28 & 3;
            if (scale) e = "saturate(" + e + ") * " + (scale == 1 ? "2.0f" : "4.0f");
            part[alpha] = "saturate(" + e + ")";
        }
        uint32_t op = c.stage[2 * i] >> 24 & 0xF;
        bool dot = op == 6 || op == 7;
        std::string s = "s" + std::to_string(i);
        combine_text += "    half4 " + s + ";\n    " + s + ".rgb = " + (dot ? "half3(1.0f, 1.0f, 1.0f) * " : "") + part[0] + ";\n    " +
                        s + ".a = " + (op == 7 ? s + ".r" : part[1]) + ";\n";
        combine_text += "    previous = " + s + ";\n    kept = next;\n"; // a stage's update is seen two stages later
        if (c.config >> (4 + i) & 1) combine_text += "    next.rgb = " + s + ".rgb;\n";
        if (c.config >> (8 + i) & 1) combine_text += "    next.a = " + s + ".a;\n";
    }
    for (int i = 0; i < 6; i++)
        if (konst[i]) uniform("k" + std::to_string(i)), body += "    half4 c" + std::to_string(i) + " = k" + std::to_string(i) + ";\n";
    if (buffer) uniform("buffer0");
    body += "    half4 primary = color, previous = half4(0.0h, 0.0h, 0.0h, 0.0h);\n";
    if (none) body += "    half4 none = half4(0.0h, 0.0h, 0.0h, 0.0h);\n";
    if (white) body += "    half4 white = half4(1.0h, 1.0h, 1.0h, 1.0h);\n";
    body += std::string("    half4 kept = ") + (buffer ? "buffer0" : "previous") + ", next = kept;\n" + with_suffix(combine_text, 'f', 'h');
    if (c.fog()) { // 128 steps of depth, each with a value and what to add on the way to the next, which is the next one's value
        uniform("fog");
        body += std::string("    float far = saturate(") + (c.config >> 27 & 1 ? "1.0f - " : "") + "depth.x / depth.y);\n    half3 mist = fog.rgb;\n";
        if (c.filters_tables()) body += "    half haze = tex2D<half4>(luts, float2(far * 0.5f + 0.001953125f, fog.w)).r;\n";
        else body += "    far = far * 128.0f;\n    float nearer = clamp(floor(far), 0.0f, 127.0f);\n    float2 steps = tex2D(luts, float2((nearer + 0.5f) / 256.0f, fog.w)).rg;\n"
                     "    half haze = saturate(steps.x + steps.y * (far - nearer));\n";
        body += "    previous.rgb = lerp(mist, previous.rgb, haze);\n";
    }
    uint32_t test = c.config >> 12 & 7;
    if (test == 0) body += "    discard;\n";
    else if (test != 1) {
        uniform("misc");
        if (test < 4) body += std::string("    if (!(floor(previous.a * 255.0h + 0.5h) ") + (test == 2 ? "==" : "!=") + " misc.x)) discard;\n";
        else body += std::string("    half least = misc.y;\n    if (previous.a ") + (test >= 6 ? "<" : ">=") + " least) discard;\n";
    }
    std::string all = std::string("half4 main(half4 color : TEXCOORD0, float3 at0 : TEXCOORD1, float2 at1 : TEXCOORD2, float2 at2 : TEXCOORD3") +
                      // all that come before the last one used: Direct3D wants them in the vertex program's order
                      (c.tables() ? ", float4 quat : TEXCOORD4, float3 view : TEXCOORD5, float2 depth : TEXCOORD6" : "") + (c.lights[0] ? ", float3 normal : TEXCOORD7" : "") +
                      parameters + ") : " + (hlsl ? "SV_Target" : "COLOR") + " {\n" + body +
                      (style & ONLY_TEST ? "    return previous.aaaa;\n}\n" : style & COVERS ? "    return half4(previous.rgb, 1.0h);\n}\n" : "    return previous;\n}\n"); // the compiler leaves out what that doesn't need
    if (hlsl || dialect > 0) all = replaced(all, "tex2D<half4>", "tex2D");
    if (!hlsl && dialect > 1) all = with_suffix(replaced(all, "half", "float"), 'h', 'f');
    return all;
}

// The same stages as above, from the least to the most each value can be
float least_alpha(const Combiner &c, const backend::Uniforms &u, float primary, const float textures[3]) {
    struct Range {
        float low = 0, high = 1;
    };
    auto cut = [](float low, float high) { return Range{std::clamp(low, 0.0f, 1.0f), std::clamp(high, 0.0f, 1.0f)}; };
    const bool lit = (c.config & WHITE) || (c.lights[0] && !(c.lights[0] >> 9 & 1)); // the primary color's alpha is 1 without shadows or fresnel
    Range previous{0, 0}, kept = cut(u.buffer0[3], u.buffer0[3]), next = kept;
    for (int i = 0; i < stages(c); i++) {
        const uint32_t w = c.stage[2 * i + 1], op = w >> 24 & 0xF, scale = w >> 28 & 3;
        Range v[3];
        for (int k = 0; k < sources_used(op); k++) {
            const uint32_t id = w >> (4 * k) & 0xF, operand = w >> (12 + 4 * k) & 0xF;
            Range r;
            if (!((operand >> 1) & 3)) { // of a color nothing is known
                if (id == 0) r = {primary, 1};
                else if (id == 1 && lit) r = {1, 1};
                else if (id >= 3 && id <= 5 && c.samples(int(id - 3)) && !(c.config >> (17 + id) & 1) && !(c.config >> (20 + id) & 1)) r = {textures[id - 3], 1}; // no border
                else if (id == 0xD) r = kept;
                else if (id == 0xE) r = cut(u.k[i][3], u.k[i][3]);
                else if (id == 0xF) r = previous;
            }
            v[k] = operand & 1 ? Range{1 - r.high, 1 - r.low} : r;
        }
        const Range &a = v[0], &b = v[1], &d = v[2];
        Range e;
        switch (op) {
        case 1: e = {a.low * b.low, a.high * b.high}; break;
        case 2: e = {a.low + b.low, a.high + b.high}; break;
        case 3: e = {a.low + b.low - 0.50196f, a.high + b.high - 0.50196f}; break;
        case 4: e = {std::min(a.low, b.low), std::max(a.high, b.high)}; break; // somewhere between the two
        case 5: e = {a.low - b.high, a.high - b.low}; break;
        case 8: e = {a.low * b.low + d.low, a.high * b.high + d.high}; break;
        case 9: e = {std::min(a.low + b.low, 1.0f) * d.low, std::min(a.high + b.high, 1.0f) * d.high}; break;
        default: e = a;
        }
        const float times = scale == 0 ? 1.0f : scale == 1 ? 2.0f : 4.0f;
        e = cut(e.low, e.high), e = cut(e.low * times, e.high * times);
        if ((c.stage[2 * i] >> 24 & 0xF) == 7) e = {}; // its alpha is its color's
        previous = e, kept = next;
        if (c.config >> (8 + i) & 1) next = e;
    }
    return previous.low;
}

} // namespace pica::gpu

#include "shapes.h"

#include "backend.h"

#include <algorithm>
#include <cstdio>

namespace pica::gpu {
namespace {

struct Translator {
    const ShaderSetup &s;
    const ShapeKey &key;
    std::string out;
    const char *problem = nullptr;
    bool ended = false;
    int nested = 0;     // inside something that depends on the vertex
    int32_t loop = 0;   // aL, known in advance as loops are written out
    int instructions = 0, depth = 0;
    std::vector<Reach::Step> steps;

    void fail(const char *why) {
        if (!problem) problem = why;
    }
    void line(const std::string &text) { out += "    " + text + "\n"; }

    std::string source(uint32_t reg, uint32_t index) {
        if (reg < 0x10) return "v" + std::to_string(reg);
        if (reg < 0x20) return "r" + std::to_string(reg - 0x10);
        int32_t n = int32_t(reg - 0x20);
        if (index == 1 || index == 2) return "c[int(clamp(" + std::to_string(n) + ".0f + " + (index == 1 ? "ax" : "ay") + ", 0.0f, 95.0f))]";
        if (index == 3) n += loop;
        return n >= 0 && n < 96 ? "c[" + std::to_string(n) + "]" : "float4(1.0f, 1.0f, 1.0f, 1.0f)";
    }
    static std::string swizzled(const std::string &v, uint32_t selector, bool negate) {
        std::string r = negate ? "-" : "";
        r += v + ".";
        for (int i = 0; i < 4; i++) r += "xyzw"[selector >> (2 * (3 - i)) & 3];
        return r;
    }
    std::string condition(uint32_t ins) {
        std::string x = ins >> 25 & 1 ? "c0" : "!c0", y = ins >> 24 & 1 ? "c1" : "!c1";
        switch (ins >> 22 & 3) {
        case 0: return "(" + x + " || " + y + ")";
        case 1: return "(" + x + " && " + y + ")";
        case 2: return "(" + x + ")";
        default: return "(" + y + ")";
        }
    }
    static std::string compared(const std::string &a, const std::string &b, uint32_t op) {
        static const char *const OPS[6] = {" == ", " != ", " < ", " <= ", " > ", " >= "};
        return op < 6 ? a + OPS[op] + b : "true";
    }

    void arithmetic(uint32_t ins, uint32_t op) {
        uint32_t desc, dest, s1, s2, s3 = 0, i1 = 0, i2 = 0, i3 = 0;
        if (op >= 0x30) {
            desc = s.swizzle[ins & 0x1F], dest = ins >> 24 & 0x1F, s1 = ins >> 17 & 0x1F;
            if (op >= 0x38) s2 = ins >> 10 & 0x7F, s3 = ins >> 5 & 0x1F, i2 = ins >> 22 & 3;
            else s2 = ins >> 12 & 0x1F, s3 = ins >> 5 & 0x7F, i3 = ins >> 22 & 3;
        } else {
            desc = s.swizzle[ins & 0x7F], dest = ins >> 21 & 0x1F;
            if (op >= 0x18 && op <= 0x1B) s1 = ins >> 14 & 0x1F, s2 = ins >> 7 & 0x7F, i2 = ins >> 19 & 3;
            else s1 = ins >> 12 & 0x7F, s2 = ins >> 7 & 0x1F, i1 = ins >> 19 & 3;
        }
        std::string a = swizzled(source(s1, i1), desc >> 5 & 0xFF, desc >> 4 & 1), b = swizzled(source(s2, i2), desc >> 14 & 0xFF, desc >> 13 & 1);
        uint32_t mask = desc & 0xF;
        std::string e;      // the result, four wide
        bool one = false;   // or a single value for all
        bool uses_b = true;
        switch (op) {
        case 0x00: e = "a + b"; break;
        case 0x01: e = "dot(a.xyz, b.xyz)", one = true; break;
        case 0x02: e = "dot(a, b)", one = true; break;
        case 0x03:
        case 0x18: e = "dot(a.xyz, b.xyz) + b.w", one = true; break;
        case 0x04:
        case 0x19: e = "float4(1.0f, a.y * b.y, a.z, b.w)"; break;
        case 0x05: e = "exp2(a.x)", one = true, uses_b = false; break;
        case 0x06: e = "log2(a.x)", one = true, uses_b = false; break;
        case 0x07: e = "float4(max(a.x, 0.0f), clamp(a.y, -127.9961f, 127.9961f), 0.0f, max(a.w, 0.0f))", uses_b = false; break;
        case 0x08: e = "a * b"; break;
        case 0x09:
        case 0x1A: e = "step(b, a)"; break;
        case 0x0A:
        case 0x1B: e = "1.0f - step(b, a)"; break;
        case 0x0B: e = "floor(a)", uses_b = false; break;
        case 0x0C: e = "max(a, b)"; break;
        case 0x0D: e = "min(a, b)"; break;
        case 0x0E: e = "1.0f / a.x", one = true, uses_b = false; break;
        case 0x0F: e = "1.0f / sqrt(a.x)", one = true, uses_b = false; break;
        case 0x12: // MOVA: towards zero
            line("{ float4 a = " + a + ";" + (mask & 8 ? " ax = a.x < 0.0f ? ceil(a.x) : floor(a.x);" : "") +
                 (mask & 4 ? " ay = a.y < 0.0f ? ceil(a.y) : floor(a.y);" : "") + " }");
            return;
        case 0x13: e = "a", uses_b = false; break;
        case 0x2E:
        case 0x2F:
            line("{ float4 a = " + a + ", b = " + b + "; c0 = " + compared("a.x", "b.x", ins >> 24 & 7) + "; c1 = " + compared("a.y", "b.y", ins >> 21 & 7) + "; }");
            return;
        default:
            if (op < 0x30) return fail("an unknown instruction");
            e = "a * b + c3";
        }
        if (!mask && op != 0x07) return;
        if (mask) { // for how_far(): what it can't follow may come to anything
            Reach::Step step{uint8_t(op >= 0x30 ? 0x30 : op), uint8_t(dest), 0, {}};
            const uint32_t reg[3] = {s1, s2, s3}, index[3] = {i1, i2, i3}, selector[3] = {desc >> 5 & 0xFF, desc >> 14 & 0xFF, desc >> 23 & 0xFF}, negative[3] = {desc >> 4 & 1, desc >> 13 & 1, desc >> 22 & 1};
            for (int i = 0; i < 4; i++) step.mask |= uint8_t((mask >> (3 - i) & 1) << i);
            const int sources = op >= 0x30 ? 3 : uses_b ? 2 : 1;
            for (int i = 0; i < sources; i++) {
                uint32_t r = reg[i];
                if (r >= 0x20 && index[i] == 3) r = uint32_t(int32_t(r) + loop);
                if (nested || (r >= 0x20 && (index[i] == 1 || index[i] == 2)) || r >= 0x20 + 96) step.op = 0xFF;
                step.from[i] = {uint8_t(r), uint8_t(selector[i]), bool(negative[i])};
            }
            steps.push_back(step);
        }
        std::string parts, d = (dest < 0x10 ? "o" + std::to_string(dest) : "r" + std::to_string(dest - 0x10));
        for (int i = 0; i < 4; i++)
            if (mask & (8u >> i)) parts += "xyzw"[i];
        std::string text = "{ float4 a = " + a;
        if (uses_b) text += ", b = " + b;
        if (op >= 0x30) text += ", c3 = " + swizzled(source(s3, i3), desc >> 23 & 0xFF, desc >> 22 & 1);
        text += "; ";
        if (op == 0x07) text += "c0 = a.x >= 0.0f; c1 = a.w >= 0.0f; ";
        if (one) text += "float e = " + e + "; float4 t = float4(e, e, e, e); ";
        else text += "float4 t = " + e + "; ";
        if (mask) text += d + "." + parts + " = t." + parts + "; ";
        line(text + "}");
    }

    void block(uint32_t pc, uint32_t end) {
        if (++depth > 16) fail("calls too deep");
        while (pc < end && !ended && !problem) {
            uint32_t ins = s.code[pc & 4095], op = ins >> 26, num = ins & 0xFF, to = ins >> 10 & 0xFFF;
            if (++instructions > 4000) return fail("too long");
            if (op < 0x20 || op >= 0x2E) {
                arithmetic(ins, op), pc++;
                continue;
            }
            bool set = s.b >> (ins >> 22 & 15) & 1;
            switch (op) {
            case 0x22: // END
                if (nested) return fail("an end that depends on the vertex");
                ended = true;
                break;
            case 0x24: block(to, to + num); break;
            case 0x25:
                line("if " + condition(ins) + " {");
                nested++, block(to, to + num), nested--;
                line("}");
                break;
            case 0x26:
                if (set) block(to, to + num);
                break;
            case 0x27: // IFU: known in advance
                if (set) block(pc + 1, to);
                else block(to, to + num);
                pc = to + num;
                continue;
            case 0x28:
                line("if " + condition(ins) + " {");
                nested++, block(pc + 1, to);
                if (num) line("} else {"), block(to, to + num);
                nested--, line("}");
                pc = to + num;
                continue;
            case 0x29: {
                const uint8_t *n = s.i[ins >> 22 & 3];
                loop = n[1];
                for (int i = 0; i <= n[0] && !ended && !problem; i++) block(pc + 1, to + 1), loop += n[2];
                pc = to + 1;
                continue;
            }
            case 0x2D:
                if (set == !(num & 1)) {
                    if (to <= pc || to > end) return fail("a jump out of a block");
                    pc = to;
                    continue;
                }
                break;
            case 0x20:
            case 0x23:
            case 0x2C: return fail("a jump that depends on the vertex");
            default: break; // NOP, and what only geometry shaders have
            }
            pc++;
        }
        depth--;
    }
};

} // namespace

namespace {
constexpr uint32_t component(uint32_t selector, int i) { return selector >> (2 * (3 - i)) & 3; }
int sources_of(uint32_t op) { // of what how_far() follows
    switch (op) {
    case 0x13: return 1;
    case 0x00:
    case 0x01:
    case 0x02:
    case 0x08:
    case 0x0C:
    case 0x0D: return 2;
    case 0x30: return 3;
    default: return 0;
    }
}
int summed(uint32_t op) { return op == 0x01 ? 3 : op == 0x02 ? 4 : 0; } // products, for all components alike
} // namespace

// only the steps that lead there, each for the components that are read later
static void trace(Reach *reach, const std::vector<Reach::Step> &all) {
    uint8_t wanted[32] = {}, moving[32] = {}; // moving: comes from the vertices
    for (auto &o : reach->outputs) wanted[o[0]] |= uint8_t(1 << o[1]);
    for (size_t i = all.size(); i--;) {
        Reach::Step s = all[i];
        if (!(s.mask &= wanted[s.to])) continue;
        wanted[s.to] &= uint8_t(~s.mask);
        for (int k = 0; k < sources_of(s.op); k++) {
            const auto &f = s.from[k];
            for (int c = 0; c < 4; c++) {
                if (summed(s.op) ? c >= summed(s.op) : !(s.mask >> c & 1)) continue;
                if (f.reg < 0x10) {
                    if (int a = reach->attribute_of[f.reg]; a >= 0) reach->attributes |= 1u << a;
                } else if (f.reg < 0x20) wanted[f.reg] |= uint8_t(1 << component(f.selector, c));
            }
        }
        reach->steps.insert(reach->steps.begin(), s);
    }
    reach->known = reach->steps.size() <= 24; // it is done for each draw
    reach->straight = reach->known;
    for (const Reach::Step &s : reach->steps) {
        if (!sources_of(s.op) || s.op == 0x0C || s.op == 0x0D) reach->straight = false;
        bool moves[3][4] = {};
        for (int k = 0; k < sources_of(s.op); k++)
            for (int c = 0; c < 4; c++) {
                const uint32_t r = s.from[k].reg;
                moves[k][c] = r < 0x10 ? reach->attribute_of[r] >= 0 : r < 0x20 && (moving[r] >> component(s.from[k].selector, c) & 1);
            }
        uint8_t now = 0;
        const int sum = summed(s.op);
        for (int c = 0; c < 4; c++) {
            if (sum ? c >= sum : !(s.mask >> c & 1)) continue;
            if ((sum || s.op == 0x08 || s.op == 0x30) && moves[0][c] && moves[1][c]) reach->straight = false;
            if (moves[0][c] || moves[1][c] || moves[2][c]) now |= sum ? s.mask : uint8_t(1 << c);
        }
        moving[s.to] = uint8_t((moving[s.to] & ~s.mask) | now);
    }
}

Reached how_far(const Reach &reach, const Vec4 *uniforms, const Range attributes[12][4]) {
    static const Range ANYTHING{-1e30f, 1e30f};
    Range registers[32][4]; // they start as 0
    for (const Reach::Step &s : reach.steps) {
        Range in[3][4], out[4];
        const int sources = sources_of(s.op), sum = summed(s.op);
        for (int k = 0; k < sources; k++)
            for (int i = 0; i < 4; i++) {
                if (sum ? i >= sum : !(s.mask >> i & 1)) continue;
                const uint32_t r = s.from[k].reg, c = component(s.from[k].selector, i);
                Range &v = in[k][i];
                if (r >= 0x20) v.low = v.high = uniforms[r - 0x20].v[c];
                else if (r >= 0x10) v = registers[r][c];
                else if (int a = reach.attribute_of[r]; a >= 0) v = attributes[a][c];
                if (s.from[k].negative) v = {-v.high, -v.low};
            }
        auto product = [](const Range &a, const Range &b) {
            const float x[4] = {a.low * b.low, a.low * b.high, a.high * b.low, a.high * b.high};
            return Range{std::min({x[0], x[1], x[2], x[3]}), std::max({x[0], x[1], x[2], x[3]})};
        };
        Range total;
        for (int i = 0; i < sum; i++) {
            const Range p = product(in[0][i], in[1][i]);
            total.low += p.low, total.high += p.high;
        }
        for (int i = 0; i < 4; i++) {
            if (!(s.mask >> i & 1)) continue;
            const Range &a = in[0][i], &b = in[1][i], &c = in[2][i];
            switch (s.op) {
            case 0x00: out[i] = {a.low + b.low, a.high + b.high}; break;
            case 0x01:
            case 0x02: out[i] = total; break;
            case 0x08: out[i] = product(a, b); break;
            case 0x0C: out[i] = {std::max(a.low, b.low), std::max(a.high, b.high)}; break;
            case 0x0D: out[i] = {std::min(a.low, b.low), std::min(a.high, b.high)}; break;
            case 0x13: out[i] = a; break;
            case 0x30: out[i] = product(a, b), out[i].low += c.low, out[i].high += c.high; break;
            default: out[i] = ANYTHING;
            }
            registers[s.to][i] = out[i];
        }
    }
    const auto &o = reach.outputs;
    return {registers[o[0][0]][o[0][1]], registers[o[1][0]][o[1][1]], registers[o[2][0]][o[2][1]], registers[o[3][0]][o[3][1]]};
}

std::string shape_source(const ShapeKey &key, const ShaderSetup &program, bool hlsl, const char **why, Reach *reach, Reach *place) {
    Translator t{program, key, {}, nullptr, false, 0, 0, 0, 0, {}};
    t.block(key.entry, 4096);
    if (!t.ended) t.fail("no end");
    if ((*why = t.problem)) return {};

    std::string head, body;
    bool first = true;
    auto parameter = [&](const std::string &p) { head += (first ? "" : ",\n          ") + p, first = false; };
    for (int i = 0; i < key.attribute_count; i++) {
        std::string n = std::to_string(i);
        if (uint32_t a = key.attributes[size_t(i)]) {
            int count = int(((a - 1) >> 2) + 1);
            std::string type = count == 1 ? "float" : "float" + std::to_string(count);
            parameter(type + " a" + n + (hlsl ? " : A" + n : ""));
            static const char *const REST[5] = {"", ", 0.0f, 0.0f, 1.0f", ", 0.0f, 1.0f", ", 1.0f", ""};
            body += "    float4 in" + n + " = " + (count == 4 ? "a" + n : "float4(a" + n + REST[count] + ")") + ";\n";
        } else {
            parameter("uniform float4 f" + n);
            body += "    float4 in" + n + " = f" + n + ";\n";
        }
    }
    parameter("uniform float4 c[96]"), parameter("uniform float4 view"), parameter("uniform float4 range");
    if (key.options & BOUNDS) parameter("uniform float4 bounds");
    static const char *const OUTPUTS[8] = {"float4 oColor", "float3 oTex0", "float2 oTex1", "float2 oTex2", "float4 oQuat", "float3 oView", "float2 oDepth", "float3 oNormal"};
    std::string position = std::string("out float4 oPosition : ") + (hlsl ? "SV_Position" : "POSITION");
    if (!hlsl) parameter(position);
    for (int i = 0; i < 8; i++) parameter(std::string("out ") + OUTPUTS[i] + " : TEXCOORD" + std::to_string(i));
    if (hlsl) parameter(position);
    int planes = key.options & BOUNDS ? 6 : 2;
    if (hlsl) { // two sets of four
        parameter("out float4 cuts0 : SV_ClipDistance0"), parameter("out float4 cuts1 : SV_ClipDistance1");
        body += "    float clip0 = 0.0f, clip1 = 0.0f, clip2 = 0.0f, clip3 = 0.0f, clip4 = 0.0f, clip5 = 0.0f;\n";
    } else {
        for (int i = 0; i < planes; i++) parameter("out float clip" + std::to_string(i) + " : CLP" + std::to_string(i));
    }

    std::string from[16];
    uint64_t map = key.inputs[1] | uint64_t(key.inputs[2]) << 32;
    for (uint32_t i = 0; i <= (key.inputs[0] & 0xF); i++)
        if (i < key.attribute_count) from[map >> (4 * i) & 0xF] = "in" + std::to_string(i);
    const std::string zero = "float4(0.0f, 0.0f, 0.0f, 0.0f)";
    auto uses = [&](const std::string &name) { // as a whole word
        for (size_t at = t.out.find(name); at != std::string::npos; at = t.out.find(name, at + 1))
            if (t.out[at + name.size()] == '.' && (at == 0 || !std::isalnum(uint8_t(t.out[at - 1])))) return true;
        return false;
    };
    for (int i = 0; i < 16; i++) {
        std::string n = std::to_string(i);
        if (uses("v" + n)) body += "    float4 v" + n + " = " + (from[i].empty() ? zero : from[i]) + ";\n";
        if (uses("r" + n)) body += "    float4 r" + n + " = " + zero + ";\n";
        body += "    float4 o" + n + " = " + zero + ";\n";
    }
    body += "    float ax = 0.0f, ay = 0.0f;\n    bool c0 = false, c1 = false;\n" + t.out;

    // the output map: which component of which register is what
    std::string is[32];
    for (auto &x : is) x = "0.0f";
    uint32_t reg = 0, mask = key.outputs[0] & 0xFFFF, given = 0;
    for (uint32_t k = 0; k < (key.outputs[1] & 7); k++, reg++) {
        while (reg < 16 && !(mask >> reg & 1)) reg++;
        if (reg >= 16) break;
        for (int c = 0; c < 4; c++) {
            const uint32_t semantic = key.outputs[2 + k] >> (8 * c) & 0x1F;
            is[semantic] = "o" + std::to_string(reg) + "." + "xyzw"[c];
            for (uint32_t i = 0; reach && i < 3; i++)
                if (semantic == (i ? TEX0 + i - 1 : COLOR + 3)) reach->outputs[i][0] = uint8_t(reg), reach->outputs[i][1] = uint8_t(c), given |= 1u << i;
            if (place && semantic < 4) place->outputs[semantic][0] = uint8_t(reg), place->outputs[semantic][1] = uint8_t(c), given |= 8u << semantic;
        }
    }
    if (reach) reach->outputs[3][0] = reach->outputs[2][0], reach->outputs[3][1] = reach->outputs[2][1];
    for (Reach *r : {(given & 7) == 7 ? reach : nullptr, given >> 3 == 15 ? place : nullptr}) {
        if (!r) continue;
        for (int i = 0; i < 16; i++) r->attribute_of[i] = from[i].empty() ? int8_t(-1) : int8_t(std::stoi(from[i].substr(2)));
        trace(r, t.steps);
    }
    auto pack = [&](std::initializer_list<int> semantics) {
        std::string r = "float" + std::to_string(semantics.size()) + "(";
        bool comma = false;
        for (int i : semantics) r += (comma ? ", " : "") + is[i], comma = true;
        return r + ")";
    };
    body += "    float4 p = " + pack({POS, POS + 1, POS + 2, POS + 3}) + ";\n";
    body += "    oPosition = float4(p.x * view.x + p.w * view.y, p.y * view.z + p.w * view.w, p.z * range.x + p.w * range.y, p.w);\n";
    if (key.options & DEPTH_CLAMP) body += "    if (p.w > 0.0f) oPosition.z = clamp(oPosition.z, 0.0f, p.w);\n";
    body += "    oDepth = oPosition.zw;\n";
    body += "    clip0 = -p.z;\n    clip1 = p.z + p.w;\n"; // the PICA's near and far
    if (key.options & BOUNDS)
        body += "    clip2 = oPosition.x - bounds.x * p.w;\n    clip3 = bounds.y * p.w - oPosition.x;\n    clip4 = oPosition.y - bounds.z * p.w;\n"
                "    clip5 = bounds.w * p.w - oPosition.y;\n";
    if (hlsl) body += "    cuts0 = float4(clip0, clip1, clip2, clip3);\n    cuts1 = float4(clip4, clip5, 0.0f, 0.0f);\n";
    for (int v : {TEX0 + 1, TEX1 + 1, TEX2 + 1}) is[v] = "1.0f - " + is[v]; // see fragment_source
    body += "    oColor = min(abs(" + pack({COLOR, COLOR + 1, COLOR + 2, COLOR + 3}) + "), 1.0f);\n    oTex0 = " + pack({TEX0, TEX0 + 1, TEX0_W}) +
            ";\n    oTex1 = " + pack({TEX1, TEX1 + 1}) + ";\n    oTex2 = " + pack({TEX2, TEX2 + 1}) + ";\n    oQuat = " + pack({QUAT, QUAT + 1, QUAT + 2, QUAT + 3}) +
            ";\n    oView = " + pack({VIEW, VIEW + 1, VIEW + 2}) + ";\n" + NORMAL_FROM_QUAT;
    return "void main(" + head + ") {\n" + body + "}\n";
}

} // namespace pica::gpu

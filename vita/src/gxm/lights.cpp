#include "lights.h"

#include "video/internal.h"

#include <cstring>

namespace pica::gpu {
namespace {

// The tables, in the order of the uniforms lut0 to lut6
enum Table { D0, D1, SPOT, FRESNEL, RED, GREEN, BLUE, TABLES };
constexpr int SHIFT[TABLES] = {0, 4, 8, 12, 24, 20, 16}, DISABLE[TABLES] = {16, 17, -1, 19, 20, 21, 22}, NUMBER[TABLES] = {0, 1, 8, 3, 6, 5, 4};

// word 0: on (bit 0), lights less one (1-3), shadow: on, primary, secondary, inverted, alpha (4-8), Fresnel
// into primary and secondary alpha (9, 10), clamped highlights (11), relief (12-13) and its z kept (14),
// relief's and shadow's texture units (16-17, 18-19), configuration 8 (20)
bool bit(uint32_t v, int b) { return v >> b & 1; }
int count(const Lights &l) { return int(l[0] >> 1 & 7) + 1; }

// words 1 and 2: 5 bits a table: used, unsigned input, which input
uint32_t table_use(const Lights &l, int t) { return l[size_t(1 + t / 4)] >> (5 * (t % 4)) & 31; }

// words 3 and 4: 8 bits a light: directional, two-sided, geometric factors 0 and 1, distance, spot, shadowed
enum LightBit { DIRECTIONAL, TWO_SIDED, GEOMETRIC0, GEOMETRIC1, DISTANCE, SPOTLIGHT, SHADOWED };
uint32_t light_bits(const Lights &l, int i) { return l[size_t(3 + i / 4)] >> (8 * (i % 4)) & 0xFF; }

float small_float(uint32_t v, int exponent, int mantissa) { // the registers' 16 and 20-bit floats
    uint32_t size = uint32_t(1 + exponent + mantissa);
    if (!(v & ((1u << (size - 1)) - 1))) return 0;
    uint32_t bits = (v >> (size - 1) & 1) << 31 | ((v >> mantissa & ((1u << exponent) - 1)) + 128u - (1u << (exponent - 1))) << 23 |
                    (v & ((1u << mantissa) - 1)) << (23 - mantissa);
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

std::string at(int light, int uniform) { return "l" + std::to_string(light) + "_" + std::to_string(uniform); }

} // namespace

Lights latch_lights() {
    Lights l{};
    if (regs[LIGHTING_OFF] & 1) return l;
    uint32_t c0 = regs[LIGHTING_CONFIG0], c1 = regs[LIGHTING_CONFIG1], config = c0 >> 4 & 15, lights = regs[LIGHTING_NUM_LIGHTS] & 7;
    l[0] = 1 | lights << 1 | uint32_t(config == 8) << 20;
    if (c0 & 1) // shadows
        l[0] |= 1 << 4 | (c0 >> 16 & 1) << 5 | (c0 >> 17 & 1) << 6 | (c0 >> 18 & 1) << 7 | (c0 >> 19 & 1) << 8 | (c0 >> 24 & 3) << 18;
    l[0] |= (c0 >> 2 & 1) << 9 | (c0 >> 3 & 1) << 10 | (c0 >> 27 & 1) << 11;
    if (uint32_t relief = c0 >> 28 & 3; relief == 1 || relief == 2) l[0] |= relief << 12 | (c0 >> 30 & 1) << 14 | (c0 >> 22 & 3) << 16;
    bool rgb = config == 4 || config == 5 || config == 8;
    const bool provided[TABLES] = {config != 1, config != 0 && config != 1 && config != 5, config != 2 && config != 3,
                                   config != 0 && config != 2 && config != 4, config != 3, rgb, rgb};
    for (int t = 0; t < TABLES; t++) {
        if (!provided[t] || (DISABLE[t] >= 0 && bit(c1, DISABLE[t]))) continue;
        uint32_t use = 1 | uint32_t(!bit(regs[LIGHTING_LUT_ABS], SHIFT[t] + 1)) << 1 | (regs[LIGHTING_LUT_INPUT] >> SHIFT[t] & 7) << 2;
        l[size_t(1 + t / 4)] |= use << (5 * (t % 4));
    }
    for (uint32_t i = 0; i <= lights; i++) {
        uint32_t number = regs[LIGHTING_PERMUTATION] >> (4 * i) & 7, r = regs[LIGHT0 + 0x10 * number + 9];
        uint32_t b = (r & 15) | uint32_t(!bit(c1, int(24 + number))) << DISTANCE | uint32_t(!bit(c1, int(8 + number))) << SPOTLIGHT |
                     uint32_t(!bit(c1, int(number))) << SHADOWED;
        l[3 + i / 4] |= b << (8 * (i % 4));
    }
    return l;
}

bool lights_sample(const Lights &l, int unit) {
    return (bit(l[0], 4) && int(l[0] >> 18 & 3) == unit) || ((l[0] >> 12 & 3) && int(l[0] >> 16 & 3) == unit);
}

bool lights_look_up(const Lights &l) {
    if (!l[0]) return false;
    bool used = false;
    for (int t = 0; t < TABLES; t++) used |= table_use(l, t) & 1;
    for (int i = 0; i < count(l); i++) used |= bit(light_bits(l, i), DISTANCE);
    return used;
}

bool lights_are_white(const Lights &l) {
    if (!l[0] || bit(l[0], 9)) return false; // the last: its alpha changes
    for (int c = 0; c < 30; c += 10)
        if ((regs[LIGHTING_AMBIENT] >> c & 0x3FF) < 255) return false;
    for (int i = 0; i < count(l); i++) {
        const uint32_t *r = &regs[LIGHT0 + 0x10 * (regs[LIGHTING_PERMUTATION] >> (4 * i) & 7)];
        if (r[2] & 0x3FFFFFFF || r[3] & 0x3FFFFFFF) return false; // diffuse and ambient
    }
    return true;
}

void latch_light_uniforms(const Lights &l, backend::Uniforms *u, float (*row_of)(int)) {
    if (!l[0]) return;
    auto color = [](uint32_t c, float *o) {
        for (int i = 0; i < 3; i++) o[i] = float(c >> (20 - 10 * i) & 0x3FF) / 255.0f;
        o[3] = 1;
    };
    static constexpr float SCALES[8] = {1, 2, 4, 8, 0, 0, 0.25f, 0.5f};
    color(regs[LIGHTING_AMBIENT], u->ambient);
    for (int t = 0; t < TABLES; t++) {
        if (!(table_use(l, t) & 1)) continue;
        u->lut[t][0] = SCALES[regs[LIGHTING_LUT_SCALE] >> SHIFT[t] & 7];
        if (t != SPOT) u->lut[t][1] = row_of(NUMBER[t]);
    }
    for (int i = 0; i < count(l); i++) {
        int number = int(regs[LIGHTING_PERMUTATION] >> (4 * i) & 7);
        const uint32_t *r = &regs[LIGHT0 + 0x10 * number];
        float(*o)[4] = u->light[i];
        for (int c = 0; c < 4; c++) color(r[c], o[c]); // specular 0 and 1, diffuse, ambient
        o[4][0] = small_float(r[4] & 0xFFFF, 5, 10), o[4][1] = small_float(r[4] >> 16, 5, 10), o[4][2] = small_float(r[5] & 0xFFFF, 5, 10);
        auto fixed = [](uint32_t v) { return float(int32_t(v << 19) >> 19) / 2047.0f; };
        o[5][0] = fixed(r[6] & 0x1FFF), o[5][1] = fixed(r[6] >> 16 & 0x1FFF), o[5][2] = fixed(r[7] & 0x1FFF);
        o[6][0] = small_float(r[10] & 0xFFFFF, 7, 12), o[6][1] = small_float(r[11] & 0xFFFFF, 7, 12);
        uint32_t b = light_bits(l, i);
        if (bit(b, SPOTLIGHT) && (table_use(l, SPOT) & 1)) o[6][2] = row_of(8 + number);
        if (bit(b, DISTANCE)) o[6][3] = row_of(16 + number);
    }
}

void light_source(const Lights &l, std::string *body, std::string *uniforms) {
    std::string &s = *body, used;
    auto need = [&](const std::string &name) {
        if ((used + " ").find(" " + name + " ") == std::string::npos) used += " " + name;
        return name;
    };
    auto turned = [](const std::string &v) { return v + " + 2.0f * cross(q.xyz, cross(q.xyz, " + v + ") + q.w * " + v + ")"; };
    s += "    float3 eye = view / max(length(view), 0.000001f);\n";
    // The PICA goes from one vertex's quaternion to the next's, after giving the three of a triangle the same
    // sign: q and -q turn alike, but half way between them is another direction altogether. A vertex program
    // doesn't know the other two. The normals it makes out of them have no such sign, and do as well where
    // nothing else is turned
    bool turns = (l[0] >> 12 & 3) || bit(l[0], 20);
    if (turns) s += "    float4 q = quat / max(length(quat), 0.000001f);\n";
    s += "    float3 flat_n = float3(0.0f, 0.0f, 1.0f), flat_t = float3(1.0f, 0.0f, 0.0f);\n";
    if (uint32_t relief = l[0] >> 12 & 3) {
        std::string unit = std::to_string(l[0] >> 16 & 3);
        s += "    float3 relief = " + (unit == "3" ? std::string("float3(0.0f, 0.0f, 0.0f)") : "t" + unit + ".rgb") + " * 2.0f - 1.0f;\n";
        if (relief == 1 && !bit(l[0], 14)) s += "    relief.z = sqrt(max(1.0f - dot(relief.xy, relief.xy), 0.0f));\n";
        s += relief == 1 ? "    flat_n = relief;\n" : "    flat_t = relief;\n";
    }
    s += "    float3 n = " + (turns ? turned("flat_n") : "normal / max(length(normal), 0.000001f)") + ";\n";
    if (bit(l[0], 20)) s += "    float3 tangent = " + turned("flat_t") + ";\n";
    bool shadow = bit(l[0], 4);
    if (shadow) {
        std::string unit = std::to_string(l[0] >> 18 & 3), t = unit == "3" ? "float4(0.0f, 0.0f, 0.0f, 0.0f)" : "t" + unit;
        s += "    float4 shadow = " + (bit(l[0], 7) ? "1.0f - " + t : t) + ";\n";
    }
    s += "    float3 diffuse = float3(0.0f, 0.0f, 0.0f), specular = diffuse;\n    float alpha0 = 1.0f, alpha1 = 1.0f;\n";

    int unique = 0;
    for (int i = 0; i < count(l); i++) {
        uint32_t b = light_bits(l, i);
        std::string I = std::to_string(i), L = "L" + I, H = "H" + I;
        s += "    float3 " + L + " = " + need(at(i, 4)) + ".xyz" + (bit(b, DIRECTIONAL) ? "" : " + view") + ";\n";
        s += "    float far" + I + " = length(" + L + ");\n    " + L + " = " + L + " / max(far" + I + ", 0.000001f);\n";
        s += "    float3 " + H + " = eye + " + L + ", h" + I + " = " + H + " / max(length(" + H + "), 0.000001f);\n";
        std::string dim = "1.0f";
        // reads a table: 256 entries of a value and what to add on the way to the next
        auto table = [&](const std::string &name, const std::string &x, const std::string &row, bool is_unsigned, const std::string &scale) {
            std::string v = "x" + std::to_string(unique), e = "e" + std::to_string(unique), k = "i" + std::to_string(unique);
            unique++;
            need("luts");
            s += "    float " + v + " = " + x + " * " + (is_unsigned ? "256.0f" : "128.0f") + ";\n";
            s += "    float " + k + " = clamp(floor(" + v + "), " + (is_unsigned ? "0.0f, 255.0f" : "-128.0f, 127.0f") + ");\n";
            s += "    float2 " + e + " = tex2D(luts, float2((" + k + (is_unsigned ? "" : " + (" + k + " < 0.0f ? 256.0f : 0.0f)") + " + 0.5f) / 256.0f, " + row + ")).rg;\n";
            s += "    float " + name + " = " + scale + "(" + e + ".x + " + e + ".y * (" + v + " - " + k + "));\n";
        };
        if (bit(b, DISTANCE)) {
            table("away" + I, "saturate(" + need(at(i, 6)) + ".y * far" + I + " + " + at(i, 6) + ".x)", at(i, 6) + ".w", true, "");
            dim += " * away" + I;
        }
        auto lookup = [&](int t, const std::string &name) { // false: not used
            uint32_t use = table_use(l, t);
            if (!(use & 1)) return false;
            std::string x;
            switch (use >> 2) {
            case 0: x = "dot(n, h" + I + ")"; break;
            case 1: x = "dot(eye, h" + I + ")"; break;
            case 2: x = "dot(n, eye)"; break;
            case 3: x = "dot(" + L + ", n)"; break;
            case 4: x = "dot(" + L + ", " + need(at(i, 5)) + ".xyz)"; break;
            case 5: x = bit(l[0], 20) ? "dot(h" + I + " - n * dot(n, h" + I + "), tangent)" : "0.0f"; break;
            default: x = "0.0f";
            }
            bool is_unsigned = use & 2;
            if (is_unsigned) x = bit(b, TWO_SIDED) ? "abs(" + x + ")" : "max(" + x + ", 0.0f)";
            std::string u = need("lut" + std::to_string(t));
            table(name + I, x, t == SPOT ? need(at(i, 6)) + ".z" : u + ".y", is_unsigned, u + ".x * ");
            return true;
        };
        if (bit(b, SPOTLIGHT) && lookup(SPOT, "spot")) dim += " * spot" + I;
        std::string s0 = need(at(i, 0)) + ".rgb", s1 = need(at(i, 1)) + ".rgb";
        if (lookup(D0, "d0_")) s0 += " * d0_" + I;
        std::string red = lookup(RED, "red") ? "red" + I : "1.0f", green = lookup(GREEN, "green") ? "green" + I : red, blue = lookup(BLUE, "blue") ? "blue" + I : red;
        if (red != "1.0f" || green != red || blue != red) s1 += " * float3(" + red + ", " + green + ", " + blue + ")";
        if (lookup(D1, "d1_")) s1 += " * d1_" + I;
        if (i == count(l) - 1 && (bit(l[0], 9) || bit(l[0], 10)) && lookup(FRESNEL, "fresnel")) {
            if (bit(l[0], 9)) s += "    alpha0 = fresnel" + I + ";\n";
            if (bit(l[0], 10)) s += "    alpha1 = fresnel" + I + ";\n";
        }
        std::string N = "nl" + I;
        s += "    float " + N + " = " + (bit(b, TWO_SIDED) ? "abs(dot(" + L + ", n))" : "max(dot(" + L + ", n), 0.0f)") + ";\n";
        if (bit(b, GEOMETRIC0) || bit(b, GEOMETRIC1)) {
            s += "    float g" + I + " = min(" + N + " / max(dot(" + H + ", " + H + "), 0.000001f), 1.0f);\n";
            if (bit(b, GEOMETRIC0)) s0 += " * g" + I;
            if (bit(b, GEOMETRIC1)) s1 += " * g" + I;
        }
        bool shadowed = shadow && bit(b, SHADOWED);
        s += "    diffuse += (" + need(at(i, 2)) + ".rgb * " + N + (shadowed && bit(l[0], 5) ? " * shadow.rgb" : "") + " + " + need(at(i, 3)) + ".rgb) * (" + dim + ");\n";
        s += "    specular += (" + s0 + " + " + s1 + ")" + (shadowed && bit(l[0], 6) ? " * shadow.rgb" : "") + " * (" + dim +
             (bit(l[0], 11) ? " * (" + N + " == 0.0f ? 0.0f : 1.0f)" : "") + ");\n";
    }
    if (shadow && bit(l[0], 8)) {
        if (bit(l[0], 9)) s += "    alpha0 *= shadow.a;\n";
        if (bit(l[0], 10)) s += "    alpha1 *= shadow.a;\n";
    }
    s += "    half4 lit0 = saturate(float4(diffuse + " + need("ambient") + ".rgb, alpha0)), lit1 = saturate(float4(specular, alpha1));\n";
    *uniforms += used;
}

} // namespace pica::gpu

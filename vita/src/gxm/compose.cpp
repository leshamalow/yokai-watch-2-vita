#include "compose.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace compose {

int build(const Piece *pieces, int count, const backend::Image *const pictures[SOURCES], backend::Vertex *to, Batch batches[PIECES]) {
    int draws = 0;
    uint32_t at = 0;
    for (int i = 0; i < count && i < PIECES; i++) {
        const Piece &p = pieces[i];
        const backend::Image *image = pictures[p.source];
        if (!image || p.to.w <= 0 || p.to.h <= 0 || p.alpha <= 0) continue;
        const bool above = p.source == TOP || p.source == CARDS || p.source == UNDER_TOP, below = p.source == BOTTOM || (p.source >= UNDER_BOTTOM && p.source <= BARS);
        bool whole = !i && (p.source == TOP || p.source == UNDER_TOP || p.source == UNDER_BOTTOM) && p.to.w >= WIDTH && p.to.h >= HEIGHT && p.radius == 0 && p.ring == 0 && p.alpha == 1 && p.turn == 0;
        if (!draws || batches[draws - 1].source != p.source || batches[draws - 1].whole) batches[draws++] = {p.source, at, 0, whole};
        batches[draws - 1].flat &= p.radius == 0 && p.ring == 0 && p.rim == 0 && p.tint[0] == 1 && p.tint[1] == 1 && p.tint[2] == 1;
        // pieces are given for the game's 400 or 320 by 240, whatever size the picture was drawn at
        float w = above ? 400 : below ? 320 : float(backend::width(image)), h = p.source == MARKS || p.source == OWN ? float(backend::height(image)) : 240;
        // The game's pictures lie on their side, unless they have been copied: the console's right is their first row, its upper edge their last column
        const bool on_side = (above || below) && backend::height(image) > backend::width(image);
        const float columns = float(on_side ? backend::height(image) : backend::width(image));
        float scale = std::max(p.to.w / std::max(p.from.w, 1e-3f) * w / columns, 1.0f);
        batches[draws - 1].fine = columns >= 600;
        for (int c = 0; c < 6; c++) {
            int corner = "012213"[c] - '0';
            float right = float(corner & 1), low = float(corner >> 1);
            backend::Vertex v{};
            v.position[0] = 2 * (p.to.x + right * p.to.w) / WIDTH - 1, v.position[1] = 1 - 2 * (p.to.y + low * p.to.h) / HEIGHT;
            v.position[2] = 0.5f, v.position[3] = 1;
            float x = (right - 0.5f) * p.from.w, y = (low - 0.5f) * p.from.h, cs = std::cos(p.turn), sn = std::sin(p.turn);
            v.tex0[0] = (p.from.x + p.from.w / 2 + x * cs - y * sn) / w, v.tex0[1] = (p.from.y + p.from.h / 2 + x * sn + y * cs) / h, v.tex0[2] = scale;
            if (on_side) std::swap(v.tex0[0], v.tex0[1]), v.tex0[0] = 1 - v.tex0[0], v.tex0[1] = 1 - v.tex0[1];
            v.tex1[0] = (right - 0.5f) * p.to.w, v.tex1[1] = (low - 0.5f) * p.to.h;
            v.tex2[0] = p.to.w / 2, v.tex2[1] = p.to.h / 2;
            for (int k = 0; k < 3; k++) v.color[k] = p.tint[k];
            v.color[3] = p.alpha;
            v.quat[0] = std::min({p.radius, p.to.w / 2, p.to.h / 2}), v.quat[1] = p.ring, v.quat[2] = p.light, v.quat[3] = p.rim;
            to[at++] = v;
        }
        batches[draws - 1].count += 6;
    }
    return draws;
}

// Enlarged, a pixel stays one, and only its edge is mixed with the next. k0: the picture's size, and 1 over it
static const char *const PLACE = "    float2 place = at0.xy * k0.xy - 0.5f, whole = floor(place);\n"
                                 "    place = (whole + saturate((place - whole - 0.5f) * at0.z + 0.5f) + 0.5f) * k0.zw;\n";

backend::Program *plain_program() {
    std::string sampler = backend::HLSL ? " : register(s0)" : " : TEXUNIT0", result = backend::HLSL ? "SV_Target" : "COLOR";
    static backend::Program *made = backend::program("float4 main(float4 color : TEXCOORD0, float3 at0 : TEXCOORD1, uniform sampler2D tex0" + sampler + ", uniform float4 k0) : " + result + " {\n" + PLACE +
                                                     "    return float4(tex2D(tex0, place).rgb, 1.0f);\n}\n", {});
    return made;
}

// Read where the vertices say, which the GPU can do ahead: the cheapest there is for all of the console's screen
backend::Program *fine_program() {
    std::string sampler = backend::HLSL ? " : register(s0)" : " : TEXUNIT0", result = backend::HLSL ? "SV_Target" : "COLOR";
    static backend::Program *made = backend::program("float4 main(float4 color : TEXCOORD0, float3 at0 : TEXCOORD1, uniform sampler2D tex0" + sampler + ") : " + result + " {\n"
                                                     "    return float4(tex2D(tex0, at0.xy).rgb, 1.0f);\n}\n", {});
    return made;
}

backend::Program *flat_program() {
    std::string sampler = backend::HLSL ? " : register(s0)" : " : TEXUNIT0", result = backend::HLSL ? "SV_Target" : "COLOR";
    static backend::Program *made = backend::program("float4 main(float4 color : TEXCOORD0, float3 at0 : TEXCOORD1, uniform sampler2D tex0" + sampler + ", uniform float4 k0) : " + result + " {\n" + PLACE +
                                                     "    return tex2D(tex0, place) * color.a;\n}\n", {true, 0x71710000});
    return made;
}

// Colors come multiplied by their alpha
backend::Program *program() {
    static backend::Program *made = nullptr;
    static bool tried = false;
    if (tried) return made;
    tried = true;
    std::string sampler = backend::HLSL ? " : register(s0)" : " : TEXUNIT0", result = backend::HLSL ? "SV_Target" : "COLOR";
    made = backend::program("float4 main(float4 color : TEXCOORD0, float3 at0 : TEXCOORD1, float2 at : TEXCOORD2, float2 reach : TEXCOORD3, float4 edge : TEXCOORD4,\n"
                            "    uniform sampler2D tex0" + sampler + ", uniform float4 k0) : " + result + " {\n"
                            + PLACE +
                            "    float4 t = tex2D(tex0, place);\n"
                            "    float2 q = abs(at) - reach + edge.x;\n"
                            "    float outside = length(max(q, float2(0.0f, 0.0f))) + min(max(q.x, q.y), 0.0f) - edge.x;\n" // how far, in pixels
                            "    float line_ = saturate(outside + edge.y + edge.w + 0.5f) * saturate(edge.y * 100.0f);\n"
                            "    float rim = saturate(outside + edge.w + 0.5f) * saturate(edge.w * 100.0f);\n"
                            "    float4 c = lerp(float4(t.rgb * color.rgb, t.a), float4(edge.z, edge.z, edge.z, 1.0f), line_);\n" // the line is whole, whatever is under it
                            "    c = lerp(c, float4(0.06f, 0.07f, 0.11f, 1.0f), rim);\n"
                            "    return c * (color.a * saturate(0.5f - outside));\n}\n",
                            {true, 0x71710000});
    return made;
}

backend::Program *simple_program() {
    std::string sampler = backend::HLSL ? " : register(s0)" : " : TEXUNIT0", result = backend::HLSL ? "SV_Target" : "COLOR";
    static backend::Program *made = backend::program("float4 main(float4 color : TEXCOORD0, float3 at0 : TEXCOORD1, uniform sampler2D tex0" + sampler + ") : " + result + " {\n"
                                                     "    return float4(tex2D(tex0, at0.xy).rgb, 1.0f);\n}\n", {});
    return made;
}

void uniforms(const backend::Image *picture, backend::Uniforms *u) {
    u->k[0][0] = float(backend::width(picture)), u->k[0][1] = float(backend::height(picture));
    u->k[0][2] = 1 / u->k[0][0], u->k[0][3] = 1 / u->k[0][1];
}

} // namespace compose

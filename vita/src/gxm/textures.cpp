#include "textures.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace pica::gpu {
namespace {

constexpr uint32_t pack(Rgba c) { return uint32_t(c.r) | uint32_t(c.g) << 8 | uint32_t(c.b) << 16 | uint32_t(c.a) << 24; }
constexpr uint32_t gray(uint32_t v, uint32_t a) { return v * 0x010101u | a << 24; }

// inside an 8x8 tile: where the texel stored i-th by the 3DS goes, in the GPU's order and as x + 8 y
struct Orders {
    std::array<uint8_t, 64> gpu{}, place{};
};
constexpr Orders ORDERS = [] {
    Orders o;
    for (uint32_t y = 0; y < 8; y++)
        for (uint32_t x = 0; x < 8; x++) {
            uint32_t i = 0, g = 0;
            for (uint32_t b = 0; b < 3; b++) {
                i |= ((x >> b) & 1) << (2 * b) | ((y >> b) & 1) << (2 * b + 1);
                g |= ((y >> b) & 1) << (2 * b) | ((x >> b) & 1) << (2 * b + 1);
            }
            o.gpu[i] = uint8_t(g), o.place[i] = uint8_t(x + 8 * y);
        }
    return o;
}();

// the 16 texels of an ETC1 block as (x, y) = (i / 4, i % 4), without alpha
void etc1_block(uint32_t bits, uint32_t colors, uint32_t out[16]) {
    static constexpr int MODIFIERS[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
    bool flip = colors & 1;
    uint32_t palette[2][4];
    for (int half = 0; half < 2; half++) {
        int base[3];
        for (int c = 0; c < 3; c++) {
            uint32_t v = colors >> (24 - 8 * c) & 0xFF;
            if (colors & 2) { // 5 bits and a signed difference of 3
                int d = int(v & 7);
                base[c] = expand5(uint32_t(int(v >> 3) + (half ? d - (d >= 4 ? 8 : 0) : 0)) & 31);
            } else {
                base[c] = expand4(half ? v & 15 : v >> 4);
            }
        }
        const int *m = MODIFIERS[colors >> (half ? 2 : 5) & 7];
        for (int i = 0; i < 4; i++) {
            int d = i & 2 ? -m[i & 1] : m[i & 1];
            auto channel = [&](int c) { return uint32_t(std::clamp(base[c] + d, 0, 255)); };
            palette[half][i] = channel(0) | channel(1) << 8 | channel(2) << 16;
        }
    }
    for (uint32_t i = 0; i < 16; i++) {
        uint32_t half = flip ? (i & 3) >> 1 : i >> 3;
        out[i] = palette[half][(bits >> i & 1) | (bits >> (i + 16) & 1) << 1];
    }
}

// calls put(i, color) for the 64 texels of a tile, i as the 3DS numbers them
template <typename Put> void decode_tile(uint32_t format, const uint8_t *d, Put put) {
    switch (format) {
    case 0:
        for (uint32_t i = 0; i < 64; i++) {
            uint32_t v;
            std::memcpy(&v, d + 4 * i, 4);
            put(i, v >> 24 | (v >> 8 & 0xFF00) | (v << 8 & 0xFF0000) | v << 24); // A, B, G, R in memory
        }
        break;
    case 1:
        for (uint32_t i = 0; i < 64; i++) put(i, pack(fb_decode(FB_RGB8, d + 3 * i)));
        break;
    case 2:
        for (uint32_t i = 0; i < 64; i++) put(i, pack(fb_decode(FB_RGB5A1, d + 2 * i)));
        break;
    case 3:
        for (uint32_t i = 0; i < 64; i++) put(i, pack(fb_decode(FB_RGB565, d + 2 * i)));
        break;
    case 4:
        for (uint32_t i = 0; i < 64; i++) put(i, pack(fb_decode(FB_RGBA4, d + 2 * i)));
        break;
    case 5: // intensity and alpha
        for (uint32_t i = 0; i < 64; i++) put(i, gray(d[2 * i + 1], d[2 * i]));
        break;
    case 6: // red and green
        for (uint32_t i = 0; i < 64; i++) put(i, uint32_t(d[2 * i + 1]) | uint32_t(d[2 * i]) << 8 | 0xFF000000u);
        break;
    case 7:
        for (uint32_t i = 0; i < 64; i++) put(i, gray(d[i], 255));
        break;
    case 8:
        for (uint32_t i = 0; i < 64; i++) put(i, uint32_t(d[i]) << 24);
        break;
    case 9:
        for (uint32_t i = 0; i < 64; i++) put(i, gray(expand4(d[i] >> 4), expand4(d[i] & 15)));
        break;
    case 10:
        for (uint32_t i = 0; i < 64; i++) put(i, gray(expand4((i & 1 ? d[i / 2] >> 4 : d[i / 2]) & 15), 255));
        break;
    case 11:
        for (uint32_t i = 0; i < 64; i++) put(i, uint32_t(expand4((i & 1 ? d[i / 2] >> 4 : d[i / 2]) & 15)) << 24);
        break;
    case 12:
    case 13: { // four blocks of 4x4, in the order of the bits of i above the lowest four
        for (uint32_t block = 0; block < 4; block++) {
            uint32_t alpha[2] = {~0u, ~0u}, word[2], texels[16];
            if (format == 13) std::memcpy(alpha, d, 8), d += 8;
            std::memcpy(word, d, 8), d += 8;
            etc1_block(word[0], word[1], texels);
            for (uint32_t i = 0; i < 16; i++) {
                uint32_t x = (i & 1) | (i >> 1 & 2), y = (i >> 1 & 1) | (i >> 2 & 2), n = 4 * x + y;
                put(16 * block + i, texels[n] | uint32_t(expand4(alpha[n / 8] >> (4 * (n % 8)) & 15)) << 24);
            }
        }
        break;
    }
    default:
        for (uint32_t i = 0; i < 64; i++) put(i, 0);
    }
}
constexpr uint32_t TILE_BYTES[16] = {256, 192, 128, 128, 128, 128, 128, 64, 64, 64, 32, 32, 32, 64, 0, 0};

uint32_t encode(uint32_t format, uint32_t c, uint8_t *to) {
    fb_encode(format, {uint8_t(c), uint8_t(c >> 8), uint8_t(c >> 16), uint8_t(c >> 24)}, to);
    return fb_bpp(format);
}

} // namespace

uint32_t gpu_order(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    uint32_t r = 0, shift = 0, side = std::min(w, h);
    for (uint32_t bit = 1; bit < side; bit <<= 1, shift += 2)
        r |= (y & bit ? 1u : 0u) << shift | (x & bit ? 1u : 0u) << (shift + 1);
    // the longer side's other bits: squares one after another
    uint32_t rest = (w > h ? x : y) & ~(side - 1);
    return r | rest * side;
}

bool power_of_two(uint32_t w, uint32_t h) { return w && h && !(w & (w - 1)) && !(h & (h - 1)); }

void texture_to_gpu(const Texture &t, uint32_t *out) {
    uint32_t tw = t.width / 8, th = t.height / 8, bytes = TILE_BYTES[t.format & 15];
    const uint8_t *d = t.data;
    for (uint32_t y = 0; y < th; y++)
        for (uint32_t x = 0; x < tw; x++, d += bytes) {
            uint32_t tile[64]; // in order, then written in one go: `out` may be memory that is slow to reach
            decode_tile(t.format, d, [&](uint32_t i, uint32_t c) { tile[ORDERS.gpu[i]] = c; });
            std::memcpy(out + 64 * gpu_order(x, y, tw, th), tile, sizeof tile);
        }
}

void texture_to_rows(const Texture &t, uint32_t *out, uint32_t stride) {
    const uint8_t *d = t.data;
    for (uint32_t y = 0; y < t.height; y += 8)
        for (uint32_t x = 0; x < t.width; x += 8, d += TILE_BYTES[t.format & 15]) {
            uint32_t tile[64];
            decode_tile(t.format, d, [&](uint32_t i, uint32_t c) { tile[ORDERS.place[i]] = c; });
            for (uint32_t row = 0; row < 8; row++) std::memcpy(out + (y + row) * stride + x, tile + 8 * row, 32);
        }
}

void etc1_to_gpu(const Texture &t, uint32_t *out) {
    uint32_t tw = t.width / 8, th = t.height / 8;
    const uint8_t *d = t.data;
    for (uint32_t y = 0; y < th; y++)
        for (uint32_t x = 0; x < tw; x++, d += 32) {
            uint32_t from[8], *to = out + 8 * gpu_order(x, y, tw, th);
            std::memcpy(from, d, 32);
            // blocks 1 (right) and 2 (below) change places, and each block's two words too
            for (uint32_t b = 0; b < 4; b++) {
                uint32_t s = b == 1 ? 2 : b == 2 ? 1 : b;
                to[2 * b] = from[2 * s + 1], to[2 * b + 1] = from[2 * s];
            }
        }
}

bool covers(const Texture &t) {
    const uint8_t *d = t.data;
    auto all = [&](uint32_t step, uint8_t bits, uint32_t at = 0) {
        for (uint32_t i = at; i < t.bytes; i += step)
            if ((d[i] & bits) != bits) return false;
        return true;
    };
    switch (t.format) {
    case 0: return all(4, 0xFF);
    case 2: return all(2, 1);
    case 4: return all(2, 0xF);
    case 5: return all(2, 0xFF);
    case 9: return all(1, 0xF);
    case 13: // half of each block
        for (uint32_t i = 0; i + 16 <= t.bytes; i += 16)
            for (uint32_t k = 0; k < 8; k++)
                if (d[i + k] != 0xFF) return false;
        return true;
    case 1:
    case 3:
    case 6:
    case 7:
    case 10:
    case 12: return true; // they have none
    default: return false;
    }
}

void tiles_to_rows(uint32_t format, const uint8_t *guest, uint32_t w, uint32_t h, uint32_t *rows, uint32_t stride) {
    static constexpr uint32_t TEXTURE_FORMAT[5] = {0, 1, 3, 2, 4}; // the same formats, numbered differently
    Texture t;
    t.data = guest, t.width = w, t.height = h, t.format = TEXTURE_FORMAT[format < 5 ? format : 0];
    texture_to_rows(t, rows, stride);
}

void rows_to_tiles(uint32_t format, const uint32_t *rows, uint32_t stride, uint32_t w, uint32_t h, uint8_t *guest) {
    for (uint32_t y = 0; y < h; y += 8)
        for (uint32_t x = 0; x < w; x += 8) {
            const uint32_t *corner = rows + y * stride + x;
            for (uint32_t i = 0; i < 64; i++) guest += encode(format, corner[(ORDERS.place[i] >> 3) * stride + (ORDERS.place[i] & 7)], guest);
        }
}

uint32_t hash_bytes(const uint8_t *p, uint32_t size) {
    uint32_t lane[4] = {0x9E3779B1u, 0x85EBCA77u, 0xC2B2AE3Du, 0x27D4EB2Fu ^ size};
    for (; size >= 16; size -= 16, p += 16) {
        uint32_t v[4];
        std::memcpy(v, p, 16);
        for (int i = 0; i < 4; i++) lane[i] = (lane[i] ^ v[i]) * 0x9E3779B1u, lane[i] ^= lane[i] >> 15;
    }
    uint32_t h = lane[0] ^ (lane[1] << 7 | lane[1] >> 25) ^ (lane[2] << 13 | lane[2] >> 19) ^ (lane[3] << 21 | lane[3] >> 11);
    for (; size; size--) h = (h ^ *p++) * 16777619u;
    return h ^ h >> 16;
}

} // namespace pica::gpu

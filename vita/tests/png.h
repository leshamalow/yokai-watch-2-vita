#pragma once
// writes rows of RGBA as a .png, without compressing them
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

inline void write_png(const std::string &path, const uint32_t *rows, int w, int h) {
    static uint32_t table[256];
    if (!table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1;
            table[i] = c;
        }
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    auto put32 = [](std::vector<uint8_t> &to, uint32_t v) { for (int s = 24; s >= 0; s -= 8) to.push_back(uint8_t(v >> s)); };
    auto chunk = [&](const char *type, const std::vector<uint8_t> &data) {
        put32(out, uint32_t(data.size()));
        size_t from = out.size();
        out.insert(out.end(), type, type + 4), out.insert(out.end(), data.begin(), data.end());
        uint32_t c = ~0u;
        for (size_t i = from; i < out.size(); i++) c = table[(c ^ out[i]) & 255] ^ c >> 8;
        put32(out, ~c);
    };
    std::vector<uint8_t> head;
    put32(head, uint32_t(w)), put32(head, uint32_t(h));
    head.insert(head.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", head);
    std::vector<uint8_t> raw;
    for (int y = 0; y < h; y++) {
        raw.push_back(0);
        for (int x = 0; x < w; x++) for (int s = 0; s < 24; s += 8) raw.push_back(uint8_t(rows[y * w + x] >> s));
    }
    std::vector<uint8_t> z = {0x78, 1};
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) a = (a + v) % 65521, b = (b + a) % 65521;
    for (size_t at = 0; at < raw.size(); at += 65535) {
        size_t n = raw.size() - at < 65535 ? raw.size() - at : 65535;
        z.insert(z.end(), {uint8_t(at + n == raw.size()), uint8_t(n), uint8_t(n >> 8), uint8_t(~n), uint8_t(~n >> 8)});
        z.insert(z.end(), raw.begin() + long(at), raw.begin() + long(at + n));
    }
    put32(z, b << 16 | a);
    chunk("IDAT", z), chunk("IEND", {});
    if (std::FILE *f = std::fopen(path.c_str(), "wb")) std::fwrite(out.data(), 1, out.size(), f), std::fclose(f);
}

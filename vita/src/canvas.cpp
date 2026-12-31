#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace {
struct Letter {
    uint16_t code, step; // its width with the space after it, in sixteenths
    uint8_t wide;        // the picture's, which begins three to the left
    uint16_t at;         // where its runs begin
};
#include "font.inc"

struct Face {
    const Letter *letters, *end;
    const uint8_t *runs;
    int high;
};
constexpr Face FACES[] = {{std::begin(BIG_LETTERS), std::end(BIG_LETTERS), BIG_RUNS, BIG_HIGH}, {std::begin(SMALL_LETTERS), std::end(SMALL_LETTERS), SMALL_RUNS, SMALL_HIGH}};
const Face &face(Font f) { return FACES[f == Font::BIG ? 0 : 1]; }

const Letter *find(const Face &f, uint32_t code) {
    const Letter *l = std::lower_bound(f.letters, f.end, code, [](const Letter &a, uint32_t c) { return a.code < c; });
    return l != f.end && l->code == code ? l : nullptr;
}
uint32_t next(const std::string &s, size_t *at) { // two or three bytes at most: that is all the letters there are
    const uint8_t a = uint8_t(s[(*at)++]);
    auto more = [&] { return *at < s.size() && (uint8_t(s[*at]) & 0xC0) == 0x80 ? uint32_t(uint8_t(s[(*at)++]) & 0x3F) : 0u; };
    if (a < 0x80) return a;
    if ((a & 0xE0) == 0xC0) return (a & 0x1Fu) << 6 | more();
    if ((a & 0xF0) != 0xE0) return 0;
    const uint32_t high = (a & 0xFu) << 12, middle = more() << 6;
    return high | middle | more();
}
} // namespace

void Canvas::clear() const {
    for (int y = 0; y < height; y++) std::fill_n(to + y * stride, width, 0u);
}

void Canvas::mix(int x, int y, Ink c, int much) const {
    if (x < 0 || y < 0 || x >= width || y >= height || much <= 0) return;
    uint32_t &p = to[y * stride + x];
    auto one = [&](int shift, int value) { return uint32_t((int(p >> shift & 255) * (255 - much) + value * much + 127) / 255) << shift; };
    p = one(0, c.r) | one(8, c.g) | one(16, c.b) | one(24, 255);
}

void Canvas::round(float x0, float y0, float w, float h, float r, Ink c, int much) const {
    for (int y = int(y0) - 1; y <= int(y0 + h) + 1; y++)
        for (int x = int(x0) - 1; x <= int(x0 + w) + 1; x++) {
            const float qx = std::fabs(float(x) + 0.5f - x0 - w / 2) - w / 2 + r, qy = std::fabs(float(y) + 0.5f - y0 - h / 2) - h / 2 + r;
            const float d = (qx > 0 && qy > 0 ? std::sqrt(qx * qx + qy * qy) : std::max(qx, qy)) - r;
            mix(x, y, c, int(std::clamp(0.5f - d, 0.0f, 1.0f) * float(much)));
        }
}

void Canvas::ring(float cx, float cy, float r, float thick, Ink c) const {
    for (int y = int(cy - r - thick); y <= int(cy + r + thick) + 1; y++)
        for (int x = int(cx - r - thick); x <= int(cx + r + thick) + 1; x++)
            mix(x, y, c, int(std::clamp(0.5f + thick / 2 - std::fabs(std::hypot(float(x) + 0.5f - cx, float(y) + 0.5f - cy) - r), 0.0f, 1.0f) * 255));
}

void Canvas::line(float ax, float ay, float bx, float by, float thick, Ink c) const {
    const float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy;
    for (int y = int(std::min(ay, by) - thick) - 1; y <= int(std::max(ay, by) + thick) + 1; y++)
        for (int x = int(std::min(ax, bx) - thick) - 1; x <= int(std::max(ax, bx) + thick) + 1; x++) {
            const float px = float(x) + 0.5f, py = float(y) + 0.5f, t = l > 0 ? std::clamp(((px - ax) * dx + (py - ay) * dy) / l, 0.0f, 1.0f) : 0;
            mix(x, y, c, int(std::clamp(0.5f + thick / 2 - std::hypot(px - ax - t * dx, py - ay - t * dy), 0.0f, 1.0f) * 255));
        }
}

float Canvas::measure(Font font, const std::string &text) {
    const Face &f = face(font);
    int all = 0;
    for (size_t at = 0; at < text.size();)
        if (const Letter *l = find(f, next(text, &at))) all += l->step;
    return float(all) / 16;
}

int Canvas::high(Font font) { return face(font).high; }

void Canvas::write(Font font, float x, float y, const std::string &text, Ink c) const {
    const Face &f = face(font);
    int from = int(std::lround(x * 16));
    const int top = int(std::lround(y));
    for (size_t at = 0; at < text.size();) {
        const Letter *l = find(f, next(text, &at));
        if (!l) continue;
        const int left = (from + 8) / 16 - 3, all = l->wide * f.high;
        for (int i = 0, k = l->at; i < all; k++)
            for (int n = (f.runs[k] >> 4) + 1, v = (f.runs[k] & 15) * 17; n > 0; n--, i++) mix(left + i % l->wide, top + i / l->wide, c, v);
        from += l->step;
    }
}

int Canvas::paragraph(Font font, float x, float y, float wide, const std::string &text, Ink c) const {
    std::string line;
    auto out = [&] { write(font, x, y, line, c), y += float(high(font)), line.clear(); };
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find_first_of(" \n", at), text.size());
        const std::string word = text.substr(at, end - at), longer = line.empty() ? word : line + ' ' + word;
        if (!line.empty() && measure(font, longer) > wide) out(), line = word;
        else line = longer;
        if (end < text.size() && text[end] == '\n') out();
        at = end + 1;
    }
    if (!line.empty()) out();
    return int(y);
}

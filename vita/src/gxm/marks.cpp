#include "marks.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace marks {
namespace {
constexpr int CELL = 32, WIDE = 512, HIGH = 64;

float to_line(float x, float y, float ax, float ay, float bx, float by) { // the distance to it
    float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy, t = l > 0 ? std::clamp(((x - ax) * dx + (y - ay) * dy) / l, 0.0f, 1.0f) : 0;
    return std::hypot(x - ax - t * dx, y - ay - t * dy);
}
float to_box(float x, float y, float cx, float cy, float hw, float hh, float r) {
    float qx = std::fabs(x - cx) - hw + r, qy = std::fabs(y - cy) - hh + r;
    return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
}
// letters as strokes, in a box 4 wide and 6 high
struct Stroke {
    char letter;
    float ax, ay, bx, by;
};
constexpr Stroke STROKES[] = {
    {'L', 0, 0, 0, 6}, {'L', 0, 6, 4, 6}, {'R', 0, 0, 0, 6}, {'R', 0, 0, 3, 0}, {'R', 3, 0, 4, 1}, {'R', 4, 1, 4, 2}, {'R', 4, 2, 3, 3}, {'R', 3, 3, 0, 3}, {'R', 2, 3, 4, 6},
    {'S', 4, 0, 1, 0}, {'S', 1, 0, 0, 1.5f}, {'S', 0, 1.5f, 1, 3}, {'S', 1, 3, 3, 3}, {'S', 3, 3, 4, 4.5f}, {'S', 4, 4.5f, 3, 6}, {'S', 3, 6, 0, 6},
    {'E', 0, 0, 0, 6}, {'E', 0, 0, 4, 0}, {'E', 0, 3, 3, 3}, {'E', 0, 6, 4, 6}, {'C', 4, 0, 1, 0}, {'C', 1, 0, 0, 1}, {'C', 0, 1, 0, 5}, {'C', 0, 5, 1, 6}, {'C', 1, 6, 4, 6},
    {'T', 0, 0, 4, 0}, {'T', 2, 0, 2, 6}, {'A', 0, 6, 2, 0}, {'A', 2, 0, 4, 6}, {'A', 0.8f, 4, 3.2f, 4},
    {'O', 1, 0, 3, 0}, {'O', 3, 0, 4, 1.5f}, {'O', 4, 1.5f, 4, 4.5f}, {'O', 4, 4.5f, 3, 6}, {'O', 3, 6, 1, 6}, {'O', 1, 6, 0, 4.5f}, {'O', 0, 4.5f, 0, 1.5f}, {'O', 0, 1.5f, 1, 0},
    {'K', 0, 0, 0, 6}, {'K', 4, 0, 0, 3.4f}, {'K', 1.4f, 2.4f, 4, 6}};
float to_text(float x, float y, const char *text, float left, float top, float size) { // size: of one unit
    float best = 1e9f;
    for (int i = 0; text[i]; i++)
        for (const Stroke &s : STROKES)
            if (s.letter == text[i]) {
                float o = left + float(i) * 5.4f * size;
                best = std::min(best, to_line(x, y, o + s.ax * size, top + s.ay * size, o + s.bx * size, top + s.by * size));
            }
    return best;
}

struct Color {
    float r, g, b, a;
};
struct Canvas { // one point, painted over and over
    float r = 0, g = 0, b = 0, a = 0;
    void paint(float distance, Color c) { // where the distance is under 0
        float k = std::clamp(0.5f - distance, 0.0f, 1.0f) * c.a;
        r = r * (1 - k) + c.r * k, g = g * (1 - k) + c.g * k, b = b * (1 - k) + c.b * k, a = a * (1 - k) + k;
    }
};
constexpr Color DARK = {0.08f, 0.09f, 0.14f, 0.92f}, PALE = {0.95f, 0.95f, 0.97f, 1}, DIM = {0.55f, 0.56f, 0.62f, 1};

Canvas point(Mark m, float x, float y) { // from the middle of its cell
    Canvas c;
    auto disc = [&] { c.paint(std::hypot(x, y) - 14, PALE), c.paint(std::hypot(x, y) - 12.6f, DARK); };
    switch (m) {
    case PLAIN: if (std::max(std::fabs(x), std::fabs(y)) < 12) c = {1, 1, 1, 1}; break; // its neighbors' edges stay clear
    case TRIANGLE:
        disc();
        c.paint(std::min({to_line(x, y, 0, -7, 6.4f, 4.4f), to_line(x, y, 6.4f, 4.4f, -6.4f, 4.4f), to_line(x, y, -6.4f, 4.4f, 0, -7)}) - 1.2f, {0.35f, 0.88f, 0.62f, 1});
        break;
    case CIRCLE: disc(), c.paint(std::fabs(std::hypot(x, y) - 6.2f) - 1.2f, {0.98f, 0.42f, 0.42f, 1}); break;
    case CROSS: disc(), c.paint(std::min(to_line(x, y, -5, -5, 5, 5), to_line(x, y, 5, -5, -5, 5)) - 1.3f, {0.55f, 0.72f, 1.0f, 1}); break;
    case SQUARE: disc(), c.paint(std::fabs(to_box(x, y, 0, 0, 5.4f, 5.4f, 0.5f)) - 1.2f, {0.96f, 0.6f, 0.86f, 1}); break;
    case PAD_UP:
    case PAD_DOWN:
    case PAD_LEFT: {
        disc();
        c.paint(std::min(to_box(x, y, 0, 0, 2.8f, 8.6f, 1), to_box(x, y, 0, 0, 8.6f, 2.8f, 1)), DIM);
        float s = m == PAD_DOWN ? 5.7f : -5.7f;
        c.paint(m == PAD_LEFT ? to_box(x, y, s, 0, 2.9f, 2.8f, 1) : to_box(x, y, 0, s, 2.8f, 2.9f, 1), {1.0f, 0.86f, 0.25f, 1});
        break;
    }
    case ZOOM: { // a magnifying glass with a plus
        float glass = std::hypot(x + 2.5f, y + 2.5f), d = std::min(std::fabs(glass - 8.2f) - 1.6f, to_line(x, y, 4, 4, 11, 11) - 2.2f);
        c.paint(std::min(d, glass - 8.2f) - 1.8f, DARK), c.paint(d, PALE);
        c.paint(std::min(to_line(x, y, -6, -2.5f, 1, -2.5f), to_line(x, y, -2.5f, -6, -2.5f, 1)) - 1.0f, PALE);
        break;
    }
    case KEY_L:
    case KEY_R:
        c.paint(to_box(x, y, 0, 0, 14, 12, 5), DARK), c.paint(to_box(x, y, 0, 0, 12.4f, 10.4f, 4), PALE);
        c.paint(to_text(x, y, m == KEY_L ? "L" : "R", -3.7f, -5.6f, 1.85f) - 1.4f, DARK);
        break;
    case FAST:
        for (float o : {-6.0f, 6.0f}) { // a triangle pointing right, its edge dark
            float d = std::max(-(x - o) - 6, ((x - o) + std::fabs(y) * 1.0f - 7) * 0.7071f);
            c.paint(d - 1.6f, DARK), c.paint(d + 0.4f, PALE);
        }
        break;
    case PAUSE:
        for (float o : {-5.0f, 5.0f}) c.paint(to_box(x, y, o, 0, 4.2f, 10.2f, 1.5f), DARK), c.paint(to_box(x, y, o, 0, 2.6f, 8.6f, 0.8f), PALE);
        break;
    case KEY_SELECT:
    case KEY_START:
        c.paint(to_box(x, y, 0, 0, 30, 11, 11), PALE), c.paint(to_box(x, y, 0, 0, 28.8f, 9.8f, 9.8f), DARK);
        if (m == KEY_SELECT) c.paint(to_text(x, y, "SELECT", -20.2f, -4.0f, 1.32f) - 0.85f, PALE);
        else c.paint(to_text(x, y, "START", -17.0f, -4.0f, 1.36f) - 0.85f, PALE);
        break;
    case KEY_OK: // a yellow button with the console's own for it
        c.paint(to_box(x, y, 0, 0, 31, 15, 9), {0.12f, 0.10f, 0.04f, 1}), c.paint(to_box(x, y, 0, 0, 29, 13, 7.5f), {0.99f, 0.98f, 0.86f, 1}), c.paint(to_box(x, y, 0, 0, 26.5f, 10.8f, 6), {0.98f, 0.86f, 0.33f, 1});
        c.paint(std::hypot(x + 15, y) - 8.5f, DARK), c.paint(std::fabs(std::hypot(x + 15, y) - 4.4f) - 1.1f, {0.98f, 0.42f, 0.42f, 1});
        c.paint(to_text(x, y, "OK", 0.5f, -5.1f, 1.7f) - 1.5f, {0.12f, 0.10f, 0.04f, 1});
        break;
    default: break;
    }
    return c;
}
} // namespace

compose::Box at(Mark m) {
    if (m == PLAIN) return {8, 8, 16, 16}; // away from the others
    if (m >= KEY_SELECT) return {float(m - KEY_SELECT) * 2 * CELL, CELL, 2 * CELL, CELL};
    return {float(m) * CELL, 0, CELL, CELL};
}

backend::Image *picture() {
    static backend::Image *made = nullptr;
    static bool tried = false;
    if (tried) return made;
    tried = true;
    if (!(made = backend::create(backend::Kind::Target, WIDE, HIGH))) return nullptr;
    int stride;
    uint32_t *to = backend::pixels(made, &stride);
    for (int y = 0; y < HIGH; y++)
        for (int x = 0; x < WIDE; x++) {
            int cell = y < CELL ? x / CELL : KEY_SELECT + x / (2 * CELL);
            Canvas c;
            if (cell < (y < CELL ? int(KEY_SELECT) : int(COUNT))) {
                float half = y < CELL ? CELL / 2.0f : float(CELL), left = float(y < CELL ? cell * CELL : (cell - KEY_SELECT) * 2 * CELL);
                c = point(Mark(cell), float(x) + 0.5f - left - half, float(y % CELL) + 0.5f - CELL / 2);
            }
            auto byte = [](float f) { return uint32_t(std::clamp(f, 0.0f, 1.0f) * 255 + 0.5f); };
            to[y * stride + x] = byte(c.r) | byte(c.g) << 8 | byte(c.b) << 16 | byte(c.a) << 24;
        }
    backend::written(made);
    return made;
}

} // namespace marks

#include "languages.h"

#include <algorithm>
#include <cmath>

namespace languages {

const Language ALL[COUNT] = {{"en", 1, 1}, {"fr", 2, 2}, {"de", 3, 4}, {"es", 5, 3}, {"it", 4, 5}, {"nl", 8, 6}, {"ru", 10, 8}};

int from_system(int vita) {
    for (int i = 0; i < COUNT; i++)
        if (ALL[i].vita == vita) return i;
    return 0;
}

int from_file(const std::string &text, int vita) {
    size_t from = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0; // as some editors begin a file
    while (from < text.size() && std::isspace(uint8_t(text[from]))) from++;
    std::string word;
    for (; from < text.size() && std::isalpha(uint8_t(text[from])); from++) word += char(std::tolower(uint8_t(text[from])));
    for (int i = 0; i < COUNT; i++)
        if (word == ALL[i].code) return i;
    return word == "auto" ? from_system(vita) : -1;
}

std::string to_file(int language) {
    return std::string(ALL[std::clamp(language, 0, COUNT - 1)].code) + "\n# en fr de es it nl ru | auto = PS Vita | ask = choose when the game starts\n";
}

// ---- the screen ----

namespace {
struct Word {
    int w, h;
    const uint8_t *runs;
    unsigned size;
};
#include "language_names.inc"

struct Color {
    int r, g, b;
};
constexpr Color INK = {24, 22, 46}, PALE = {244, 243, 250}, DIM = {176, 172, 204}, SUN = {250, 214, 62}, GLASS = {62, 56, 112};
constexpr int ROW_W = 420, ROW_H = 46, STEP = 53, FIRST = 104, LEFT = (WIDTH - ROW_W) / 2;

struct Canvas {
    uint32_t *to;
    int stride;
    void mix(int x, int y, Color c, int much) { // of 255
        if (x < 0 || y < 0 || x >= WIDTH || y >= HEIGHT || much <= 0) return;
        uint32_t &p = to[y * stride + x];
        auto one = [&](int shift, int value) { int was = int(p >> shift & 255); return uint32_t(was + (value - was) * much / 255) << shift; };
        p = one(0, c.r) | one(8, c.g) | one(16, c.b) | 0xFF000000u;
    }
    void round(float x0, float y0, float w, float h, float r, Color c, int much) {
        for (int y = int(y0) - 1; y <= int(y0 + h) + 1; y++)
            for (int x = int(x0) - 1; x <= int(x0 + w) + 1; x++) {
                const float qx = std::fabs(float(x) + 0.5f - x0 - w / 2) - w / 2 + r, qy = std::fabs(float(y) + 0.5f - y0 - h / 2) - h / 2 + r;
                const float d = (qx > 0 && qy > 0 ? std::sqrt(qx * qx + qy * qy) : std::max(qx, qy)) - r;
                mix(x, y, c, int(std::clamp(0.5f - d, 0.0f, 1.0f) * float(much)));
            }
    }
    void word(const Word &w, int left, int top, Color c) {
        int at = 0;
        for (unsigned i = 0; i < w.size; i++)
            for (int n = (w.runs[i] >> 4) + 1, v = (w.runs[i] & 15) * 17; n > 0; n--, at++) mix(left + at % w.w, top + at / w.w, c, v);
    }
};
} // namespace

int Picker::row(float x, float y) {
    const int i = int(std::floor((y - float(FIRST - (STEP - ROW_H) / 2)) / float(STEP)));
    return x >= LEFT && x < LEFT + ROW_W && i >= 0 && i < COUNT ? i : -1;
}

void Picker::press(bool up, bool down, bool take) {
    if (up != down) at = (at + (down ? 1 : COUNT - 1)) % COUNT;
    done |= take;
}

void Picker::finger(bool down, float x, float y) {
    if (down) {
        on_ = row(x, y);
        if (on_ >= 0) at = on_;
    } else if (down_ && on_ >= 0) done = true;
    down_ = down;
}

void Picker::draw(uint32_t *to, int stride) const {
    for (int y = 0; y < HEIGHT; y++) { // dusk, from above
        const int t = y * 255 / HEIGHT;
        const uint32_t c = uint32_t(20 + 52 * t / 255) | uint32_t(18 + 22 * t / 255) << 8 | uint32_t(52 + 62 * t / 255) << 16 | 0xFF000000u;
        std::fill_n(to + y * stride, WIDTH, c);
    }
    Canvas c{to, stride};
    if (done) { // what was chosen, alone, while the game loads
        c.round((WIDTH - 300) / 2, (HEIGHT - ROW_H) / 2, 300, ROW_H, 14, SUN, 255);
        return c.word(NAMES[at], (WIDTH - NAMES[at].w) / 2, (HEIGHT - NAMES[at].h) / 2 + 2, INK);
    }
    c.word(TITLES[at], (WIDTH - TITLES[at].w) / 2, 34, PALE);
    for (int i = 0; i < COUNT; i++) {
        const int y = FIRST + STEP * i;
        const bool lit = i == at;
        if (lit) c.round(LEFT - 5, float(y - 4), ROW_W + 10, ROW_H + 8, 18, PALE, 255);
        c.round(LEFT, float(y), ROW_W, ROW_H, 14, lit ? SUN : GLASS, 255);
        c.word(NAMES[i], (WIDTH - NAMES[i].w) / 2, y + (ROW_H - NAMES[i].h) / 2 + 2, lit ? INK : PALE);
        if (!lit) continue; // the button that takes it: a red ring on dark
        const float x = LEFT + ROW_W - 40, r = 14, up = float(y) + ROW_H / 2.0f;
        c.round(x - r, up - r, 2 * r, 2 * r, r, INK, 255), c.round(x - 8, up - 8, 16, 16, 8, {250, 108, 108}, 255), c.round(x - 5.5f, up - 5.5f, 11, 11, 5.5f, INK, 255);
    }
    c.word(HINTS[at], (WIDTH - HINTS[at].w) / 2, 494, DIM);
}

} // namespace languages

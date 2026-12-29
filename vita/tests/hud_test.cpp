// The HUD without the game: made-up screens, in plain colors but with everything where Yo-kai Watch 2 has it, through hud.cpp and
// compose.cpp on Direct3D. Checks places, touches and shapes, and writes what it looks like to <folder>\hud_*.png.
#include "compose_pc.h"
#include "gxm/marks.h"
#include "png.h"

#include "frontend/frontend.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>
#include <string>

namespace pica { // what the texture code of the runtime asks for, and nothing here uses
uint32_t regs[0x300];
uint8_t *phys(uint32_t, uint32_t) { return nullptr; }
} // namespace pica

static int taken = 0; // how often memory has been asked for
void *operator new(size_t size) {
    taken++;
    if (void *p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, size_t) noexcept { std::free(p); }

static int failures = 0;
static void check(bool good, const char *what) {
    if (!good) failures++, std::printf("wrong: %s\n", what);
}
struct Screen { // premultiplied, as a layer
    int w;
    std::vector<uint32_t> p;
    explicit Screen(int wide) : w(wide), p(size_t(wide) * 240) {}
    void fill(float x0, float y0, float x1, float y1, uint32_t c, const std::function<bool(float, float)> &where = {}) {
        for (int y = std::max(0, int(y0)); y < std::min(240, int(y1)); y++)
            for (int x = std::max(0, int(x0)); x < std::min(w, int(x1)); x++)
                if (!where || where(float(x) + 0.5f, float(y) + 0.5f)) p[size_t(y) * w + x] = c;
    }
    void disc(float cx, float cy, float r, uint32_t c) {
        fill(cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, c, [&](float x, float y) { return std::hypot(x - cx, y - cy) < r; });
    }
    backend::Image *image() {
        auto *i = backend::create(backend::Kind::Target, w, 240);
        int stride;
        uint32_t *to = backend::pixels(i, &stride);
        for (int y = 0; y < 240; y++) std::copy_n(&p[size_t(y) * w], w, to + y * stride);
        backend::written(i);
        return i;
    }
};
constexpr uint32_t rgb(uint32_t c) { return 0xFF000000u | (c & 0xFF) << 16 | (c & 0xFF00) | c >> 16; }

static Screen street() { // the top screen: a road, the radar, the objective, someone in the middle
    Screen s(400);
    s.fill(0, 0, 400, 240, rgb(0x7C8A8C)), s.fill(0, 0, 400, 60, rgb(0x9DB57A)), s.fill(60, 0, 150, 70, rgb(0xC9A184));
    s.fill(180, 60, 200, 240, rgb(0xE8E8E8)), s.disc(200, 118, 9, rgb(0xE0B890)), s.fill(191, 126, 209, 152, rgb(0xD03030));
    s.disc(362, 34, 27, rgb(0xD8E4E8)), s.disc(362, 34, 21, rgb(0x404858)), s.disc(387, 59, 7, rgb(0xF0D050));
    s.fill(0, 211, 400, 240, rgb(0x5A4A70)), s.fill(4, 214, 78, 238, rgb(0x3060C0)), s.fill(92, 222, 243, 234, rgb(0xF4F4F4), [](float x, float) { return std::fmod(x, 9.0f) < 6; });
    return s;
}
static Screen map(int icons) {
    Screen s(320);
    s.fill(0, 0, 320, 240, rgb(0xF2DC62), [](float x, float y) { return std::fmod(x + 7, 46.0f) > 10 && std::fmod(y + 3, 40.0f) > 9; });
    s.fill(0, 0, 320, 240, rgb(0xE8A890), [](float x, float y) { return !(std::fmod(x + 7, 46.0f) > 10 && std::fmod(y + 3, 40.0f) > 9); });
    s.disc(160, 120, 7, rgb(0xE01020)), s.disc(140, 104, 5, rgb(0x2050D0));
    s.fill(0, 0, 320, 32, rgb(0xF6ECD2)), s.fill(0, 32, 8, 198, rgb(0xF6ECD2)), s.fill(312, 32, 320, 198, rgb(0xF6ECD2));
    s.fill(56, 4, 263, 15, rgb(0x20202A), [](float x, float y) { return std::fmod(x, 9.0f) < 6 && y > 5; });
    for (float x : {0.0f, 288.0f}) s.fill(x, 0, x + 32, 23, rgb(0xB8C4DC)), s.fill(x + 10, 5, x + 21, 16, rgb(0x303848));
    s.disc(307, 47, 11, rgb(0x806010)), s.disc(307, 183, 11, rgb(0x503060));
    s.fill(0, 198, 320, 240, 0);
    constexpr struct {
        float x, y, r;
        uint32_t c;
    } D[4] = {{39.5f, 229, 31, 0x7A3CC0}, {112.5f, 228.5f, 22.5f, 0xE050A8}, {176.5f, 228.5f, 22.5f, 0x18A050}, {240.5f, 228.5f, 22.5f, 0x38A8D0}};
    for (int i = 0; i < 4; i++)
        if (icons >> i & 1) {
            s.disc(D[i].x, D[i].y, D[i].r, rgb(0xFFFFFF)), s.disc(D[i].x, D[i].y, D[i].r - 3, rgb(D[i].c));
            s.disc(D[i].x, D[i].y - 6, D[i].r * 0.45f, rgb(0xF0D070)), s.fill(D[i].x - D[i].r * 0.8f, 226, D[i].x + D[i].r * 0.8f, 237, rgb(0xFFFFFF), [](float x, float) { return std::fmod(x, 6.0f) < 4; });
        }
    return s;
}

static Screen fight(float up) { // the top screen: an enemy, three friends, their names and gauges
    Screen s(400);
    s.fill(0, 0, 400, 240, rgb(0x6E7FA6)), s.fill(0, 130, 400, 240, rgb(0xB7A66A)), s.disc(200, 70, 58, rgb(0xE8DCC0)), s.disc(180, 60, 9, rgb(0x6060D0)), s.disc(220, 60, 9, rgb(0x6060D0));
    for (int i = 0; i < 3; i++) {
        float x = 122.0f * float(i), y = -up;
        s.disc(80 + x, 175, 26, rgb(i == 0 ? 0xD84030 : i == 1 ? 0x4050B0 : 0xF0F0F0));
        s.fill(36 + x, 204 + y, 148 + x, 235 + y, rgb(0x50308A)), s.fill(50 + x, 215 + y, 110 + x, 227 + y, rgb(0xFFFFFF), [](float a, float) { return std::fmod(a, 8.0f) < 5; });
        s.fill(22 + x, 229 + y, 127 + x, 238 + y, rgb(0x2A1050)), s.fill(48 + x, 230 + y, 100 + x, 236 + y, rgb(0xF060D0)), s.disc(37 + x, 226 + y, 11, rgb(0x40B0F0));
    }
    return s;
}
static Screen wheel() {
    Screen s(320);
    constexpr uint32_t CORNER[4] = {0x702020, 0x2050E0, 0x3C2060, 0x20A030};
    constexpr float LABEL[4][2] = {{44, 17}, {276, 17}, {40, 214}, {273, 214}};
    for (int i = 0; i < 4; i++) {
        s.fill(i & 1 ? 160.0f : 0, i & 2 ? 120.0f : 0, i & 1 ? 320.0f : 160, i & 2 ? 240.0f : 120, rgb(CORNER[i]));
        s.fill(LABEL[i][0] - 32, LABEL[i][1] - 6, LABEL[i][0] + 32, LABEL[i][1] + 6, rgb(i & 1 ? 0xFFFFFF : 0x909090), [](float x, float) { return std::fmod(x, 8.0f) < 5; });
    }
    s.disc(160, 120, 118, rgb(0x2A2430)), s.fill(97, 30, 160, 63, rgb(0xE84038)), s.disc(160, 120, 46, rgb(0x9080C0)), s.fill(121, 97, 199, 143, rgb(0xFFFFFF), [](float x, float) { return std::fmod(x, 20.0f) < 14; });
    constexpr float FACE[6][2] = {{86, 77}, {160, 34}, {234, 77}, {234, 163}, {160, 206}, {86, 163}}, SOUL[6][2] = {{58, 107}, {118.5f, 24}, {220.5f, 35}, {262, 129}, {201.5f, 212}, {99.5f, 201}};
    constexpr uint32_t COLOR[6] = {0xF08040, 0x5070D0, 0xE8E8F0, 0x60C080, 0xD060B0, 0xD0C050};
    for (int i = 0; i < 6; i++) { // each looks outwards: a dark brow on that side
        float cx = FACE[i][0], cy = FACE[i][1], a = float(i - 1) * 1.0471976f;
        s.disc(cx, cy, 31, rgb(0x806030)), s.disc(cx, cy, 28, rgb(COLOR[i])), s.disc(cx + std::sin(a) * 15, cy - std::cos(a) * 15, 8, rgb(0x202020));
    }
    for (auto &p : SOUL) s.disc(p[0], p[1], 11, rgb(0x40B0F0));
    return s;
}

constexpr float CARD[6][2] = {{18, 46}, {142, 26}, {266, 46}, {266, 142}, {142, 164}, {18, 142}};
static Screen won(bool cards) { // the top screen once a battle is won, in its two parts
    Screen s(400);
    if (!cards) {
        s.fill(0, 0, 400, 120, rgb(0x8CF060)), s.fill(0, 120, 400, 240, rgb(0x30B848)), s.fill(0, 0, 400, 240, rgb(0xA0F080), [](float x, float y) { return std::fmod(x, 50.0f) < 9 && std::fmod(y + x, 40.0f) < 9; });
        s.fill(0, 0, 90, 26, rgb(0x202018)), s.fill(5, 6, 74, 19, rgb(0xF8E020), [](float x, float) { return std::fmod(x, 8.0f) < 6; });
        s.fill(270, 222, 400, 240, rgb(0x104010)), s.fill(306, 223, 382, 239, rgb(0xF8D020), [](float x, float) { return std::fmod(x, 14.0f) < 11; });
        return s;
    }
    for (auto &c : CARD) {
        s.fill(c[0] + 32, c[1] + 26, c[0] + 116, c[1] + 64, rgb(0xF0C030)), s.disc(c[0] + 32, c[1] + 32, 33, rgb(0xF4E8A0)), s.disc(c[0] + 32, c[1] + 32, 27, rgb(0xD06030));
        s.fill(c[0] + 62, c[1] + 44, c[0] + 110, c[1] + 57, rgb(0x806010)), s.fill(c[0] + 62, c[1] + 44, c[0] + 88, c[1] + 57, rgb(0x20A0F0)), s.fill(c[0] + 76, c[1] + 6, c[0] + 98, c[1] + 24, rgb(0xFFFFFF));
    }
    s.fill(139, 94, 267, 147, rgb(0x181818)), s.fill(152, 106, 254, 135, rgb(0xF05020), [](float x, float) { return std::fmod(x, 16.0f) < 12; });
    return s;
}
static Screen brought() {
    Screen s(320);
    s.fill(0, 0, 320, 240, rgb(0xB0F070));
    for (int i = 0; i < 3; i++) {
        float y = 62.0f * float(i);
        s.fill(0, y + 2, 320, y + 27, rgb(0xE0F880)), s.fill(80, y + 6, 240, y + 23, rgb(i == 0 ? 0x40C0E0 : i == 1 ? 0xF07060 : 0x60C040), [](float x, float) { return std::fmod(x, 14.0f) < 11; });
        if (i < 2) s.fill(173, y + 31, 232, y + 60, rgb(0xF8C020), [](float x, float) { return std::fmod(x, 20.0f) < 15; });
    }
    s.disc(85, 168, 12, rgb(0xD08030)), s.fill(100, 164, 217, 176, rgb(0x202020), [](float x, float) { return std::fmod(x, 8.0f) < 5; });
    return s;
}

// the game's pictures as the renderer tells of them, with the places and sizes it really has
using pica::gpu::Flat;
static hud::Tracker tracker;
static int lifted = 0, skipped = 0, thinner = 0;
static void picture(int screen, const std::vector<Flat> &flats) {
    for (const Flat &f : flats) {
        if (!tracker.wants(screen) || !tracker.wants_draw(screen, f.vertices)) continue;
        Flat told = f;
        if (!tracker.wants_texture(screen, f.vertices)) told.texture = 0;
        pica::gpu::Plan p = tracker.draw(told);
        lifted += p.dy < 0, skipped += p.skip, thinner += p.high < 1;
    }
    tracker.done(screen);
}
static void tracks() {
    constexpr uint32_t UI = 0x336EF0F7, FACE = 0x2C6E8100, FRAME = 0xFEB6DB66, SIGNS = 0x2C6CE384;
    std::vector<Flat> wheel = {{1, UI, 24, 0, 0, 320, 240}, {1, UI, 192, 0, 1, 95, 121}, {1, UI, 216, 225, 1, 320, 121}, {1, UI, 192, 225, 121, 320, 241}, {1, UI, 216, 0, 121, 95, 241}, {1, 1, 360, 54.5f, 4, 265.5f, 110.8f}};
    constexpr float AT[6][3] = {{86, 77, -60}, {160, 34, 0}, {234, 77, 60}, {234, 163, 120}, {160, 206, 180}, {86, 163, -120}};
    for (auto &a : AT) {
        float r = a[2] == 0 || a[2] == 180 ? 32.0f : 43.7f;
        wheel.push_back({1, FACE, 6, a[0] - r, a[1] - r, a[0] + r, a[1] + r, a[2] / 57.3f});
    }
    wheel.push_back({1, 1, 24, 97, 30, 223, 62.8f}); // the links between the three in front
    wheel.push_back({1, UI, 102, 110, 70, 210, 170}), wheel.push_back({1, UI, 96, 228, 4, 316, 115}); // the middle; the cursor
    std::vector<Flat> menu = wheel;
    menu.push_back({1, UI, 24, 0, 0, 320, 240});
    std::vector<Flat> bars, won, map = {{1, 5, 6, -144, -61, 879, 962}, {1, SIGNS, 6, 137, 97, 147, 110}, {1, SIGNS, 6, 152, 112, 168, 128}, {1, FRAME, 54, 0, 0, 320, 240}, {1, 7, 174, 56, 3, 263, 17}, {1, FRAME, 24, 8, 198, 81, 240}, {1, FRAME, 30, 296, 172, 319, 195}, {1, FRAME, 30, 296, 36, 319, 59}};
    std::vector<Flat> whole_area = {{1, 5, 6, -144, -61, 879, 962}, {1, FRAME, 54, 0, 0, 320, 240}, {1, FRAME, 30, 296, 36, 319, 59}, {1, FRAME, 6, 3, 208, 79, 240}, {1, FRAME, 24, 139, 22, 181, 41}, {1, FRAME, 30, 296, 172, 319, 195}};
    for (int i = 0; i < 3; i++) bars.push_back({0, 9, 6, 22 + 122.0f * float(i), 229, 127 + 122.0f * float(i), 238});
    constexpr float WON[6][2] = {{18, 46}, {142, 26}, {266, 46}, {266, 142}, {142, 164}, {18, 142}};
    won = {{0, 0, 6, 0, 0, 400, 240}, {0, 3, 270, 16, 24, 384, 114}, {0, 3, 270, 16, 140.1f, 384, 232}};
    for (auto &c : WON) won.push_back({0, FACE, 6, c[0], c[1], c[0] + 64, c[1] + 64});
    // whatever the console shows, the same is seen: else what is shown and what is seen would chase each other
    for (hud::Overlay o : {hud::NONE, hud::EXPLORING, hud::FIGHTING, hud::RESULTS, hud::AIMING, hud::TOUCHING, hud::LENS_OPEN, hud::FIGHTING, hud::NONE}) {
        tracker.show(o), picture(0, {}), picture(1, wheel);
        picture(0, bars), picture(1, wheel);
        hud::Sight s = tracker.sight();
        check(s.orders && !s.ready && s.chosen == 1 && !s.map, "a battle's orders are seen, whatever is shown");
        check(s.zero, "and the Zero Button");
        check(s.unity[0] && s.unity[1], "and a Unity of three");
        check(std::fabs(s.turn[0] * 57.3f + 60) < 1 && std::fabs(s.turn[4] * 57.3f - 180) < 1, "and how the faces are turned");
        picture(1, menu);
        check(!tracker.sight().orders && tracker.sight().task && !tracker.sight().begun, "a menu over them is seen");
        std::vector<Flat> choice = wheel;
        choice.push_back({1, UI, 36, 0, 193, 74, 239}), picture(1, choice);
        check(!tracker.sight().orders && !tracker.sight().aiming && tracker.sight().choosing, "an order that asks whom it is for");
        picture(1, {{1, 3, 186, 0, 0, 320, 240}, {1, 3, 192, 48, 8, 272, 232}, {1, 3, 6, 144, 14, 176, 46}, {1, UI, 36, 0, 193, 74, 239}, {1, 3, 6, 233, 8, 312, 35}});
        check(tracker.sight().charging && !tracker.sight().choosing && !tracker.sight().poking, "and then a game in the round of the watch");
        std::vector<Flat> things = menu;
        things.push_back({1, UI, 72, 7, 0, 313, 45}), picture(1, things);
        check(tracker.sight().task && !tracker.sight().choosing && !tracker.sight().charging, "but the things to use take the bottom screen");
        picture(1, {{1, 4, 6, 2, 208, 78, 240}});
        check(tracker.sight().lens_back && !tracker.sight().map, "the lens has a way back");
        picture(0, {{0, FACE, 42, 123, 62, 193, 132}, {0, FACE, 132, 112, 51, 204, 143}}), picture(1, {{1, 4, 6, 2, 208, 78, 240}});
        check(tracker.sight().gauge && tracker.sight().gauge_box.x == 112, "and a gauge around it, at times");
        picture(0, {{0, FACE, 36, -16, 162, 416, 240}, {0, 6, 60, 28, 209, 100, 224}}), picture(1, wheel);
        check(tracker.sight().message && !tracker.sight().banner && !tracker.sight().bars, "a battle's message is seen");
        picture(0, {{0, FACE, 72, -16, -8, 416, 30}, {0, FACE, 6, 350, 26, 385, 46}}), picture(1, wheel);
        check(!tracker.sight().message && tracker.sight().banner && tracker.sight().fast, "and a line above, and that it goes faster");
        picture(1, {{1, 2, 552, 51, 11, 268, 229}, {1, UI, 42, 0, 0, 320, 240}, {1, UI, 36, 0, 193, 74, 239}, {1, UI, 30, 83, 193, 237, 239}});
        check(!tracker.sight().orders && tracker.sight().aiming && !tracker.sight().poking, "aiming doesn't");
        std::vector<Flat> poke;
        for (int i = 0; i < 6; i++) poke.push_back({1, 2, 48, 51 + 27.0f * float(i), 11, 131 + 27.0f * float(i), 229});
        poke.push_back({1, UI, 42, 0, 0, 320, 240}), poke.push_back({1, UI, 36, 0, 193, 74, 239}), picture(1, poke);
        check(tracker.sight().poking && !tracker.sight().aiming && !tracker.sight().task, "nor does aiming a poke, which has one button");
        picture(1, {{1, UI, 42, 0, 0, 320, 240}, {1, UI, 36, 0, 193, 74, 239}});
        check(tracker.sight().poking, "with the dial or without");
        poke.push_back({1, UI, 24, 100, 80, 220, 160}), picture(1, poke);
        check(!tracker.sight().poking && tracker.sight().task, "but whatever has more to it does");
        picture(1, map), s = tracker.sight();
        check(s.map && s.icons == 1 && s.arrow[0] == 160 && s.title[0] == 56 && s.title[1] == 263 && s.layer == (o == hud::EXPLORING) && !s.shaded, "the map is");
        check(s.names && s.area && !s.area_open, "with its two switches");
        picture(1, whole_area), s = tracker.sight();
        check(s.map && s.area_open && !s.icons, "the whole area's map is something else");
        std::vector<Flat> shade = map;
        shade.push_back({1, UI, 6, 0, 0, 320, 240}), picture(1, shade);
        check(tracker.sight().map && tracker.sight().shaded, "and a shade over it, on the way to something else");
        picture(0, {{0, 9, 18, 14, 163, 386, 238}}), picture(1, map);
        check(tracker.sight().talking, "someone talking is");
        picture(0, {{0, 9, 18, 0, 211, 400, 243}}), picture(1, map);
        check(!tracker.sight().talking, "which the objective isn't");
        for (int i = 0; i < 3; i++) picture(0, won), picture(1, {}), check(tracker.sight().results && !tracker.sight().talking, "and what it brought is, in each picture");
    }
    lifted = 0, tracker.show(hud::FIGHTING), picture(0, {}), picture(0, bars), picture(1, wheel);
    check(lifted == 3 && tracker.sight().bars == 7, "the three gauges go up");
    lifted = 0, picture(0, {{0, FACE, 36, -16, 162, 416, 240}, {0, 6, 60, 28, 209, 100, 224}});
    check(!lifted, "a message's text doesn't"), picture(1, wheel);
    thinner = 0, picture(0, {{0, 8, 24, 0, 211, 400, 243}, {0, 6, 108, 92, 221, 243, 236}, {0, 6, 108, 92, 100, 243, 120}});
    check(thinner == 2, "what the player is to do is on a thinner band, with its text"), picture(1, wheel);
    skipped = 0, picture(0, {{0, 9, 18, 14, 163, 386, 238}}), picture(0, {{0, 8, 24, 0, 211, 400, 243}, {0, 6, 108, 92, 221, 243, 236}});
    check(skipped == 2, "and not over what someone says"), picture(0, bars), picture(1, wheel);
    for (const Flat &f : bars) tracker.wants(0), tracker.draw(f); // the two screens' pictures, one within the other
    picture(1, wheel), tracker.done(0);
    check(tracker.sight().bars == 7, "in whatever order the screens are drawn");
    tracker.show(hud::RESULTS), picture(0, {}), skipped = 0, picture(0, won);
    int one = skipped;
    picture(0, won);
    check(one + (skipped - one) == int(won.size()) && one && skipped > one, "each part of the results is in one picture of two");
}

int main(int argc, char **argv) {
    tracks();
    std::string folder = argc > 1 ? argv[1] : ".";
    if (!backend::init()) return std::puts("no Direct3D"), 1;
    backend::Image *pictures[compose::SOURCES] = {street().image(), map(15).image(), marks::picture(), nullptr};
    hud::Sight sight;
    sight.map = sight.names = sight.area = true, sight.icons = 15, sight.title[0] = 56, sight.title[1] = 263;
    static hud::Arrangement a;
    hud::Player player;
    std::vector<uint32_t> rows;
    auto at = [&](float x, float y) { return rows[size_t(y) * compose::WIDTH + size_t(x)] & 0xFFFFFF; };

    hud::arrange(hud::EXPLORING, sight, player, &a);
    int draws = compose_pc(a, pictures, &rows);
    write_png(folder + "/hud_exploring.png", rows.data(), compose::WIDTH, compose::HEIGHT);
    std::printf("exploring: %d pieces in %d draws, %d places for a finger\n", a.piece_count, draws, a.spot_count);
    check(draws > 0 && draws <= 4, "few draws");
    hud::Player near_, far_;
    near_.zoom = 2.1f, far_.zoom = 0.78f;
    for (hud::Player *p : {&near_, &far_}) {
        hud::arrange(hud::EXPLORING, sight, *p, &a), compose_pc(a, pictures, &rows);
        write_png(folder + (p == &near_ ? "/hud_near.png" : "/hud_far.png"), rows.data(), compose::WIDTH, compose::HEIGHT);
        const compose::Piece &m = a.pieces[2];
        check(m.from.x >= 0 && m.from.y >= 30 && m.from.x + m.from.w <= 312 && m.from.y + m.from.h <= 199, "the map at every size is the map alone");
    }
    hud::arrange(hud::EXPLORING, sight, player, &a), compose_pc(a, pictures, &rows);
    check(at(2, 100) == (street().p[size_t(100 / 2.267f) * 400] & 0xFFFFFF) && at(957, 300) != 0, "the game fills the whole screen");
    check(at(480, 272) == at(480, 270), "nothing over the middle");
    sight.shaded = true, hud::arrange(hud::EXPLORING, sight, player, &a), sight.shaded = false;
    check(a.piece_count == 1 && !a.spot_count, "nothing over the game while its map is in the shade");
    hud::arrange(hud::EXPLORING, sight, player, &a, 0.5f);
    check(a.pieces[0].alpha == 1 && a.piece_count > 1 && a.pieces[1].alpha < 0.5f, "halfway back, the signs are faint and the game isn't");
    hud::arrange(hud::NONE, sight, player, &a);
    check(a.piece_count == 1 && !a.spot_count, "nothing over the game when nothing is wanted");
    std::vector<uint32_t> bare;
    compose_pc(a, pictures, &bare);
    hud::arrange(hud::EXPLORING, sight, player, &a), compose_pc(a, pictures, &rows);
    int covered = 0;
    for (int y = 100; y < 440; y++)
        for (int x = 260; x < 850; x++) covered += rows[size_t(y) * compose::WIDTH + x] != bare[size_t(y) * compose::WIDTH + x];
    check(!covered, "the middle is the game's alone");
    auto apart = [&] {
      for (int i = 0; i < a.spot_count; i++) {
        const compose::Box &p = a.spots[i].place;
        check(p.x >= 0 && p.y >= 0 && p.x + p.w <= compose::WIDTH && p.y + p.h <= compose::HEIGHT, "places for a finger are on the screen");
        for (int k = 0; k < i; k++) {
            const compose::Box &q = a.spots[k].place;
            bool apart = p.x >= q.x + q.w || q.x >= p.x + p.w || p.y >= q.y + q.h || q.y >= p.y + p.h;
            check(apart, "and apart from each other");
            if (!apart) std::printf("   %g,%g %gx%g and %g,%g %gx%g\n", p.x, p.y, p.w, p.h, q.x, q.y, q.w, q.h);
        }
      }
    };
    apart();

    // the whole area's map above
    sight.area_open = true, hud::arrange(hud::EXPLORING, sight, player, &a), sight.area_open = false, apart();
    compose_pc(a, pictures, &rows), write_png(folder + "/hud_area.png", rows.data(), compose::WIDTH, compose::HEIGHT);
    // the start of the game: one icon only
    sight.icons = 1u << hud::PAD, sight.title[0] = 76, sight.title[1] = 245, sight.arrow[0] = 187, sight.arrow[1] = 148;
    pictures[compose::BOTTOM] = map(1).image();
    hud::arrange(hud::EXPLORING, sight, player, &a), compose_pc(a, pictures, &rows);
    write_png(folder + "/hud_start.png", rows.data(), compose::WIDTH, compose::HEIGHT);
    check(rows[208u * compose::WIDTH + 736] == bare[208u * compose::WIDTH + 736], "an icon the game doesn't have isn't there");
    // through the lens
    hud::Sight glass;
    glass.lens_back = true, hud::arrange(hud::LENS_OPEN, glass, player, &a), apart();
    int bare_pieces = a.piece_count;
    player.gauge = 1, player.gauge_box = {112, 51, 92, 92}, hud::arrange(hud::LENS_OPEN, glass, player, &a), player.gauge = 0;
    check(a.piece_count == bare_pieces + 1 && a.pieces[1].source == compose::TOP && a.pieces[1].to.x > 800 && a.pieces[1].to.y < 20, "the gauge, where the radar is otherwise");
    hud::arrange(hud::LENS_OPEN, glass, player, &a);
    check(a.spot_count == 1 && a.pieces[1].to.x < 60 && a.pieces[1].to.y > 440, "the way back from the lens, in the lower corner");
    // a battle
    hud::Sight battle;
    battle.orders = battle.zero = battle.unity[0] = true, battle.bars = 7, battle.chosen = 1;
    for (int i = 0; i < 3; i++) battle.turn[i] = float(i - 1) * 1.0471976f, battle.turn[3 + i] = float(i == 0 ? 4 : i == 1 ? 3 : 2) * 1.0471976f;
    pictures[compose::TOP] = fight(22).image(), pictures[compose::BOTTOM] = wheel().image();
    hud::arrange(hud::FIGHTING, battle, player, &a);
    draws = compose_pc(a, pictures, &rows);
    write_png(folder + "/hud_fighting.png", rows.data(), compose::WIDTH, compose::HEIGHT);
    std::printf("fighting: %d pieces in %d draws, %d places for a finger\n", a.piece_count, draws, a.spot_count);
    check(draws <= 4, "few draws in a battle too"), apart();
    auto zeros = [&] {
        int n = 0;
        for (int i = 0; i < a.spot_count; i++) n += a.spots[i].order == hud::ZERO && a.spots[i].touches.x == 150 && a.spots[i].touches.y == 110;
        return n;
    };
    check(zeros() == 1, "the Zero Button has its place");
    battle.zero = false, hud::arrange(hud::FIGHTING, battle, player, &a), battle.zero = true;
    check(!zeros(), "and none before the watch has it");
    // over the whole fight, but for the sides and what the game itself has along the lower edge
    hud::arrange(hud::NONE, battle, player, &a), compose_pc(a, pictures, &bare), hud::arrange(hud::FIGHTING, battle, player, &a), compose_pc(a, pictures, &rows), covered = 0;
    for (int y = 60; y < 400; y++)
        for (int x = 180; x < 940; x++) covered += rows[size_t(y) * compose::WIDTH + x] != bare[size_t(y) * compose::WIDTH + x];
    check(!covered, "a battle's middle and right side are the game's alone");
    for (int i = 0; i < hud::ORDERS; i++) { // the one picked is told from the others
        player.pick = i, hud::arrange(hud::FIGHTING, battle, player, &a), apart();
        int rings = 0;
        for (int k = 0; k < a.piece_count; k++) rings += a.pieces[k].ring == 3.5f;
        check(rings == 1, "one of the orders is picked");
    }
    player.pick = hud::TARGET, battle.fast = battle.banner = true, player.drop = 62;
    hud::arrange(hud::FIGHTING, battle, player, &a), apart(), compose_pc(a, pictures, &rows);
    write_png(folder + "/hud_fast.png", rows.data(), compose::WIDTH, compose::HEIGHT);
    for (int i = 1; i < a.piece_count; i++) check(a.pieces[i].to.y >= 68 || a.pieces[i].to.x < 160 || a.pieces[i].alpha == 0, "nothing over a line of text above");
    player = {}, battle.fast = battle.banner = false;
    battle.ready = battle.message = true, battle.bars = 0, hud::arrange(hud::FIGHTING, battle, player, &a), apart(), compose_pc(a, pictures, &rows);
    write_png(folder + "/hud_ready.png", rows.data(), compose::WIDTH, compose::HEIGHT);
    for (int i = 1; i < a.piece_count; i++) check(a.pieces[i].to.y + a.pieces[i].to.h < 367, "nor over a message");
    battle.ready = battle.message = false, battle.bars = 7;
    for (int game = 0; game < 2; game++) {
        battle.choosing = !game, battle.charging = game, hud::arrange(hud::TOUCHING, battle, player, &a), compose_pc(a, pictures, &rows);
        write_png(folder + (game ? "/hud_charging.png" : "/hud_choosing.png"), rows.data(), compose::WIDTH, compose::HEIGHT);
        const hud::Spot &round_ = a.spots[a.spot_count - 1];
        check(round_.place.w == round_.place.h && round_.touches.w == round_.touches.h && std::fabs(round_.touches.x + round_.touches.w / 2 - 160) < 0.01f, "the round of the watch, in proportion");
        check(round_.place.x + round_.place.w < 340, "and at the side");
    }
    battle.choosing = battle.charging = false;
    battle.orders = false;
    hud::arrange(hud::FIGHTING, battle, player, &a);
    check(a.piece_count == 1 && !a.spot_count, "nothing when the orders aren't there");
    // each picture's work, from what is seen to the vertices, asks for no memory
    {
        static backend::Vertex to[compose::VERTICES];
        static compose::Batch batches[compose::PIECES];
        hud::Sight all = battle;
        all.map = all.choosing = all.charging = all.aiming = all.lens_back = all.names = all.area = all.orders = true, all.icons = 15;
        const Flat flat = {1, 0x336EF0F7, 192, 0, 1, 95, 121};
        int before = taken;
        for (int o = 0; o < hud::OVERLAYS; o++) {
            tracker.show(hud::Overlay(o));
            for (int k = 0; k < 2; k++) tracker.wants(k), tracker.draw(flat), tracker.done(k);
            hud::arrange(hud::Overlay(o), all, player, &a), compose::build(a.pieces, a.piece_count, pictures, to, batches);
        }
        check(taken == before, "no memory is asked for while pictures follow each other");
    }
    // what it brought
    hud::Sight after;
    after.results = after.ok = true;
    pictures[compose::TOP] = won(false).image(), pictures[compose::CARDS] = won(true).image(), pictures[compose::BOTTOM] = brought().image();
    hud::arrange(hud::RESULTS, after, player, &a);
    draws = compose_pc(a, pictures, &rows);
    write_png(folder + "/hud_results.png", rows.data(), compose::WIDTH, compose::HEIGHT);
    std::printf("results: %d pieces in %d draws\n", a.piece_count, draws);
    check(draws <= 5 && a.spot_count == 1, "the results in few draws, with a button"), apart();
    std::printf("hud: %d wrong\n", failures);
    return failures != 0;
}

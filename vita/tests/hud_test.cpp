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
#include <memory>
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
static std::vector<pica::gpu::Plan> signed_; // those with a sign of the port's own
static void picture(int screen, const std::vector<Flat> &flats) {
    for (const Flat &f : flats) {
        if (!tracker.wants(screen) || !tracker.wants_draw(screen, f.vertices)) continue;
        Flat told = f;
        if (!tracker.wants_texture(screen, f.vertices)) told.texture = 0;
        pica::gpu::Plan p = tracker.draw(told);
        lifted += p.dy < 0, skipped += p.skip, thinner += p.high < 1;
        if (p.sign) signed_.push_back(p);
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
    for (hud::Overlay o : {hud::NONE, hud::EXPLORING, hud::FIGHTING, hud::RESULTS, hud::AIMING, hud::TOUCHING, hud::PANEL, hud::LENS_OPEN, hud::FIGHTING, hud::NONE}) {
        tracker.show(o), picture(0, {}), picture(1, wheel);
        picture(0, bars), picture(1, wheel);
        hud::Sight s = tracker.sight();
        check(s.orders && !s.ready && s.chosen == 1 && !s.map, "a battle's orders are seen, whatever is shown");
        check(s.zero, "and the Zero Button");
        check(s.unity[0] && s.unity[1], "and a Unity of three");
        check(std::fabs(s.turn[0] * 57.3f + 60) < 1 && std::fabs(s.turn[4] * 57.3f - 180) < 1, "and how the faces are turned");
        std::vector<Flat> ends = wheel;
        ends.push_back({1, 0, 3, 0, 0, 640, 480}), picture(1, ends);
        check(!tracker.sight().task && !tracker.sight().busy, "black over a battle's end is no menu");
        picture(1, menu);
        check(!tracker.sight().orders && tracker.sight().task && !tracker.sight().begun, "a menu over them is seen");
        std::vector<Flat> choice = wheel;
        choice.push_back({1, UI, 36, 0, 193, 74, 239}), picture(1, choice);
        check(!tracker.sight().orders && !tracker.sight().aiming && tracker.sight().choosing, "an order that asks whom it is for");
        picture(1, {{1, 3, 186, 0, 0, 320, 240}, {1, 3, 192, 48, 8, 272, 232}, {1, 3, 6, 144, 14, 176, 46}, {1, UI, 36, 0, 193, 74, 239}, {1, 3, 6, 233, 8, 312, 35}});
        check(tracker.sight().charging && !tracker.sight().choosing && !tracker.sight().poking, "and then a game in the round of the watch"), check(tracker.sight().told, "and what to do in it");
        for (bool leaving : {false, true}) { // it comes over the wheel, and leaves so: still the same game, never a menu
            std::vector<Flat> both = leaving ? wheel : choice;
            both.push_back({1, 3, 186, 0, 0, 320, 240}), both.push_back({1, 3, 192, 48, 8, 272, 232}), both.push_back({1, 3, 6, 0, 0, 320, 240}), both.push_back({1, UI, 36, 0, 193, 74, 239}), picture(1, both);
            check(tracker.sight().charging && !tracker.sight().task && !tracker.sight().orders, "also while it comes over the wheel or leaves");
        }
        check(!tracker.sight().told, "with nothing left to do");
        { // done: the rings go away outwards, then there is what came of it, over the wheel, for three seconds
            std::vector<Flat> end = wheel;
            end.push_back({1, UI, 36, 0, 193, 74, 239}), end.push_back({1, 3, 186, 0, 0, 320, 240}), end.push_back({1, UI, 54, 0, 193, 74, 239}), end.push_back({1, 3, 6, 74, 130, 249, 178}), picture(1, end);
            check(tracker.sight().charging && !tracker.sight().task && !tracker.sight().choosing, "and for as long as it tells what came of it");
        }
        {
            std::vector<Flat> stopped = wheel; // START: the shade and the band are one draw, and the first answer may be higher
            stopped.push_back({1, 0x63740802, 24, 0, 0, 320, 240}), stopped.push_back({1, 0x7D447076, 6, 0, 40, 320, 184});
            for (float y : {50.0f, 93.0f, 136.0f}) stopped.push_back({1, 0x63740802, 72, 78, y, 242, y + 41}), stopped.push_back({1, 9, 54, 121, y + 14, 199, y + 27});
            picture(1, stopped);
            check(tracker.sight().ask.there && tracker.sight().ask.count == 3 && !tracker.sight().orders, "a battle that is stopped asks how to go on: three answers");
            static hud::Arrangement a;
            hud::arrange(hud::ASKING, tracker.sight(), {}, &a);
            const compose::Box &box = a.pieces[a.piece_count > 2 ? 2 : 0].to;
            check(a.spot_count == 3 && std::fabs(box.x + box.w / 2 - compose::WIDTH / 2) < 2 && std::fabs(box.y + box.h / 2 - compose::HEIGHT / 2) < 2, "in the very middle, with a place for a finger on each");
            std::vector<Flat> street = {{1, SIGNS, 6, 152, 112, 168, 128}, {1, FRAME, 54, 0, 0, 320, 240}, {1, 0x63740802, 24, 0, 0, 320, 240}, {1, 0x7D447076, 6, 0, 40, 320, 184}, {1, 0x63740802, 72, 78, 62, 242, 116}, {1, 0x63740802, 72, 78, 124, 242, 165}};
            picture(1, street);
            check(tracker.sight().ask.there && tracker.sight().ask.count == 2 && tracker.sight().ask.answers[0].h == 54, "and so does the street: two, the first one higher");
            std::vector<Flat> after = {street.begin() + 2, street.end()}; // no map, and the fog of the battle still on
            for (Flat &f : after) f.fog = true;
            picture(1, after);
            check(tracker.sight().ask.there && tracker.sight().ask.count == 2, "and what is asked with a fog left on");
            // after a battle, whether a new friend gets a name: a band and two answers, without any shade. As the game has it
            picture(1, {{1, 0x63740802, 18, 0, 38, 320, 186}, {1, 0x7D447076, 6, 0, 40, 320, 184}, {1, 0x63740802, 72, 78, 71, 242, 112}, {1, 9, 18, 147, 83, 173, 96}, {1, 0x63740802, 72, 78, 114, 242, 155}, {1, 9, 18, 145, 126, 175, 139}});
            check(tracker.sight().ask.there && tracker.sight().ask.count == 2 && !tracker.sight().ask.loose && tracker.sight().ask.window.h > 140, "and what is asked after a battle, where there is no shade");
            for (int i = 0; i < 3; i++) picture(0, bars);
            check(tracker.sight().ask.there, "it stays between two pictures of that screen");
            for (int i = 0; i < 3; i++) picture(0, bars);
            check(!tracker.sight().ask.there, "but not once nothing is drawn there any more");
            for (bool fight : {false, true}) { // whether the player is sure: a frame and its paper, with something written on it
                std::vector<Flat> sure = fight ? wheel : std::vector<Flat>{{1, SIGNS, 6, 152, 112, 168, 128}, {1, FRAME, 54, 0, 0, 320, 240}};
                for (const Flat &f : {Flat{1, 0x63740802, 60, 0, 0, 320, 240}, Flat{1, 0x7D447076, 864, 8, 48, 312, 176}, Flat{1, 0x63740802, 162, 13, 52, 252, 173}, Flat{1, 9, 426, 34, 66, 287, 120}}) sure.push_back(f);
                picture(1, sure);
                check(tracker.sight().ask.there && tracker.sight().ask.dialog && !tracker.sight().ask.count, "and then whether they are sure");
                hud::Sight whole = tracker.sight();
                whole.layer = false, hud::arrange(hud::ASKING, whole, {}, &a);
                const compose::Box &p = a.spots[0].place, &t = a.spots[0].touches;
                check(a.spot_count == 1 && !a.spots[0].button && t.y == 48 && t.y + t.h == 176 && t.x <= 8 && std::fabs(p.w / t.w - p.h / t.h) < 0.01f && p.w / t.w > 1.6f, "a finger touches what it is on there, and says nothing by itself");
            }
        }
        { // what a mission of Blasters brought, as the game draws it: how much, and a gauge below that; then a machine to turn
            const std::vector<Flat> brought = {{1, 3, 18, 0, 0, 320, 240}, {1, 4, 6, 0, 0, 320, 240}, {1, 5, 24, 24, 127, 298, 179}, {1, 5, 6, 80, 140, 80, 170}, {1, 3, 66, 0, 45, 320, 121}, {1, 3, 6, 189, 91, 219, 121}};
            picture(1, brought);
            check(tracker.sight().ask.there && !tracker.sight().ask.count && tracker.sight().ask.beside.h == 52 && tracker.sight().busy, "what a mission brought has more to it than its window");
            std::vector<Flat> machine = {{1, 3, 18, 0, 0, 320, 240}, {1, 4, 6, 0, 0, 320, 240}, {1, 5, 24, 24, 97, 298, 149}, {1, 5, 6, 80, 110, 80, 140}, {1, 3, 66, 0, 15, 320, 91}, {1, 3, 6, 189, 61, 219, 91}, {1, 3, 126, 32, 165, 288, 219}};
            picture(1, machine);
            check(tracker.sight().ask.beside.y == 165 && tracker.sight().busy, "and so has the machine");
            picture(1, {{1, SIGNS, 6, 152, 112, 168, 128}, {1, FRAME, 54, 0, 0, 320, 240}, {1, 0x63740802, 24, 0, 0, 320, 240}, {1, 0x7D447076, 6, 0, 40, 320, 184}, {1, 0x63740802, 72, 78, 62, 242, 116}, {1, 9, 90, 40, 70, 280, 110}});
            check(tracker.sight().ask.there && !tracker.sight().ask.beside.w, "a question has nothing beside it, however much is written there");
        }
        std::vector<Flat> things = menu;
        things.push_back({1, UI, 72, 7, 0, 313, 45}), picture(1, things);
        check(tracker.sight().task && !tracker.sight().choosing && !tracker.sight().charging, "but the things to use take the bottom screen"), check(tracker.sight().busy, "which there is something on");
        std::vector<Flat> over = {{1, UI, 240, 42, 2, 278, 238}};
        for (int i = 0; i < 9; i++) over.push_back({1, UI, 72, 54, 45, 120, 111});
        picture(1, over), check(!tracker.sight().busy && !tracker.sight().task, "a wheel without its orders, once a battle is over, has nothing to do");
        picture(0, {{0, FACE, 6, 14, 22, 23, 108}, {0, 9, 6, 22, 229, 127, 238}}), picture(1, wheel);
        check(tracker.sight().boss, "the gauge of a large one, upright on the left");
        picture(0, bars), picture(1, wheel);
        check(!tracker.sight().boss, "which isn't there otherwise");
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
        if (o != hud::RESULTS) { // Blasters, as the game draws it: one's own gauge; what three buttons do, the first of them not now
            const std::vector<Flat> blasters = {{0, 3, 132, 347, 19, 381, 53}, {0, 3, 12, 12, 190, 114, 214}, {0, 3, 6, 43, 206, 103, 212}, {0, 3, 24, 322, 188, 356, 214}, {0, 3, 30, 347, 177, 395, 225}, {0, 3, 6, 363, 193, 379, 209}, {0, 3, 30, 329, 149, 377, 197}, {0, 3, 24, 43, 186, 103, 206}};
            signed_.clear(), picture(0, blasters), picture(1, map);
            check(tracker.sight().life && tracker.sight().map, "one's own gauge is seen in Blasters");
            check(signed_.size() == 3, "and the letters of three buttons get the console's own");
            constexpr marks::Mark KEYS[3] = {marks::SQUARE, marks::CIRCLE, marks::TRIANGLE};
            constexpr float LETTERS[3][2] = {{344, 202}, {380, 202}, {362, 174}}; // 12 by 12
            for (size_t i = 0; i < signed_.size() && i < 3; i++) {
                const auto &p = signed_[i];
                const float x = (p.sign_to[0] + p.sign_to[2]) / 2, y = (p.sign_to[1] + p.sign_to[3]) / 2, r = (p.sign_to[2] - p.sign_to[0]) / 2 * 14 / 16;
                check(p.sign == marks::picture() && p.sign_from[0] == marks::at(KEYS[i]).x && p.sign_from[1] == marks::at(KEYS[i]).y, "Y is SQUARE, A is CIRCLE, X is TRIANGLE");
                check(std::fabs(x - LETTERS[i][0] - 6) < 0.1f && std::fabs(y - LETTERS[i][1] - 6) < 0.1f && r > 6, "each over its letter, all of it");
                check(std::fabs((p.sign_to[2] - p.sign_to[0]) * 2.4f - (p.sign_to[3] - p.sign_to[1]) * 544 / 240) < 0.1f, "and round on the console");
                check((p.sign_light < 1) == (i == 0), "a dark one where the letter is dark");
                check(!p.skip && !p.dy && p.high == 1, "the game's own is drawn all the same");
            }
            std::vector<Flat> without = {blasters.begin() + 3, blasters.end()};
            signed_.clear(), picture(0, without), picture(1, map);
            check(signed_.empty() && !tracker.sight().life, "nowhere but in Blasters");
        }
        picture(0, won), picture(1, {{1, 3, 6, 0, 0, 320, 240}, {1, 3, 18, 0, 2, 320, 27}, {1, 3, 30, 80, 6, 240, 23}, {1, 3, 18, 0, 64, 320, 89}});
        check(tracker.sight().menu == hud::NONE, "what a battle brought isn't a menu"), picture(1, wheel), check(tracker.sight().menu == hud::NONE, "nor is a battle"), picture(1, map), check(tracker.sight().menu == hud::NONE, "nor the map");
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
    for (int i = 0; i < 3; i++) {
        Flat far_ = bars[size_t(i)];
        far_.fog = true, tracker.wants(0);
        pica::gpu::Plan p = tracker.draw(far_);
        check(!p.skip && !p.dy && !p.layer && p.high == 1, "something of the scene, in fog, stays as it is");
    }
    tracker.done(0);
    for (const Flat &f : bars) tracker.wants(0), tracker.draw(f); // the two screens' pictures, one within the other
    picture(1, wheel), tracker.done(0);
    check(tracker.sight().bars == 7, "in whatever order the screens are drawn");
    tracker.show(hud::RESULTS), picture(0, {}), skipped = 0, picture(0, won);
    int one = skipped;
    picture(0, won);
    check(one + (skipped - one) == int(won.size()) && one && skipped > one, "each part of the results is in one picture of two");
}

// ---- menus ----

// One of a menu's draws, where the game has it, and what is to be seen of it here
struct Drawn {
    uint32_t vertices;
    float x0, y0, x1, y1;
    uint32_t color;
    enum { PLAIN, TEXT, DISC, SHADES, STARS, DARK } how = PLAIN; // DARK: over the rest, half of it goes through
    uint32_t texture = 1, color2 = 0;
    bool fog = false;
};
using Drawns = std::vector<Drawn>;
static void paint(Screen &s, const Drawn &d) {
    auto mix = [](uint32_t a, uint32_t b, float t) {
        uint32_t c = 0;
        for (int k = 0; k < 32; k += 8) c |= uint32_t(float(a >> k & 255) * (1 - t) + float(b >> k & 255) * t) << k;
        return c;
    };
    const uint32_t c = rgb(d.color);
    switch (d.how) {
    case Drawn::PLAIN: s.fill(d.x0, d.y0, d.x1, d.y1, c, [&](float x, float y) { float r = d.x1 - d.x0 > 60 && d.y1 - d.y0 > 20 && d.x1 - d.x0 < 310 ? 5.0f : 0, qx = std::max(std::fabs(x - (d.x0 + d.x1) / 2) - (d.x1 - d.x0) / 2 + r, 0.0f), qy = std::max(std::fabs(y - (d.y0 + d.y1) / 2) - (d.y1 - d.y0) / 2 + r, 0.0f); return std::hypot(qx, qy) <= r; }); break;
    case Drawn::TEXT: s.fill(d.x0, d.y0 + 2, d.x1, d.y1 - 2, c, [&](float x, float) { return std::fmod(x - d.x0, 8.0f) < 5.5f; }); break;
    case Drawn::DISC: s.disc((d.x0 + d.x1) / 2, (d.y0 + d.y1) / 2, (d.x1 - d.x0) / 2, c); break;
    case Drawn::SHADES:
        for (int y = 0; y < 240; y++) s.fill(d.x0, float(y), d.x1, float(y + 1), mix(c, rgb(d.color2), float(y) / 240));
        break;
    case Drawn::STARS: // the same every 128 pixels
        for (int y = -1; y < 3; y++)
            for (int x = -1; x < 5; x++) s.disc(float(x) * 128 + 40, float(y) * 128 + 50, 12, 0x40404040), s.disc(float(x) * 128 + 100, float(y) * 128 + 100, 6, 0x40404040);
        break;
    case Drawn::DARK:
        for (auto &p : s.p) p = mix(p, rgb(0), 0.5f);
    }
}
static Drawns button(int place, uint32_t color) { // below, with a disc for the 3DS's own sign, a dark one
    float x = 2 + 80 * float(place);
    return {{6, x, 208, x + 76, 240, color}, {0, x + 3, 217, x + 22, 236, 0x181818, Drawn::DISC}, {0, x + 26, 220, x + 72, 234, 0x202030, Drawn::TEXT}};
}
static void add(Drawns &to, const Drawns &more) { to.insert(to.end(), more.begin(), more.end()); }

// Draws both screens as the renderer does, for as many pictures as it takes, and puts the console's together. 0 vertices: a part of the one before
struct Shown {
    std::unique_ptr<Screen> kept[pica::gpu::KEPT], layers[2];
    hud::Sight sight;
    int pictures = 0;
    void draw(hud::Overlay overlay, const Drawns (&screens)[2], int most = 12) {
        tracker.show(overlay);
        for (int n = 0; n < most; n++, pictures++) {
            for (int screen = 0; screen < 2; screen++) {
                Screen s(screen ? 320 : 400);
                std::fill(s.p.begin(), s.p.end(), rgb(0xFF00FF)); // what the last picture has left
                pica::gpu::Plan p;
                for (const Drawn &d : screens[screen]) {
                    if (d.vertices) {
                        tracker.wants(screen);
                        p = tracker.draw({screen, tracker.wants_texture(screen, d.vertices) ? d.texture : 0, d.vertices, d.x0, d.y0, d.x1, d.y1, 0, d.color, d.fog});
                        if (p.clear) s.fill(p.area[0], p.area[1], p.area[2], p.area[3], 0);
                    }
                    if (!p.skip) paint(s, d);
                }
                if (screens[screen].empty()) tracker.wants(screen);
                pica::gpu::Picture is = tracker.done(screen);
                (is.kept >= 0 ? kept[is.kept] : layers[screen]) = std::make_unique<Screen>(s);
            }
            sight = tracker.sight();
        }
    }
};

static void menus(const std::string &folder) {
    constexpr uint32_t BG = 11, PATTERN = 12, PAGE = 13, UNDER = 14, WHITE = 0xF4F4FA, INK = 0x202028, LILAC = 0xC8A8F0, ORANGE = 0xF09828, YELLOW = 0xF0D020, BLUE = 0x2040B0;
    const Drawns above = {{12, -32, 0, 432, 240, 0xF05040, Drawn::SHADES, BG, 0x3060D0}, {6, -40, 0, 440, 240, 0, Drawn::STARS, PATTERN}};
    const Drawns below = {{36, 0, 0, 320, 240, 0x2050C0, Drawn::SHADES, UNDER, 0x5080F0}, {6, 0, 0, 320, 240, 0, Drawn::STARS, PATTERN}};
    auto name = [&](bool money) {
        Drawns d = {{money ? 48u : 18u, 0, 0, 320, 24, 0xF8D870}, {6, 8, 0, 136, 22, BLUE, Drawn::TEXT}};
        if (money) add(d, {{30, 227, 1, 303, 17, YELLOW, Drawn::TEXT}});
        return d;
    };
    const Drawns help = {{18, 0, 173, 320, 216, BLUE}, {0, 14, 185, 34, 205, YELLOW, Drawn::DISC}, {120, 88, 188, 231, 201, WHITE, Drawn::TEXT}};
    auto team = [&] {
        Drawns d;
        for (auto &c : CARD) add(d, {{6, c[0], c[1], c[0] + 64, c[1] + 64, 0xF4E8A0, Drawn::DISC}, {30, c[0] + 62, c[1] + 34, c[0] + 116, c[1] + 62, 0xF0B030}, {30, c[0], c[1] - 22, c[0] + 112, c[1] - 6, 0xF0C8C8}, {30, c[0] + 26, c[1] - 21, c[0] + 86, c[1] - 7, INK, Drawn::TEXT}});
        add(d, {{30, 150, 92, 250, 140, 0x181818}});
        return d;
    };
    auto stats = [&] { // the band of a Yo-kai's name, its card, and itself
        return Drawns{{42, 0, 0, 400, 40, YELLOW}, {42, 41, 7, 130, 21, INK, Drawn::TEXT}, {66, 192, 40, 394, 234, 0xE8D8F0}, {90, 200, 60, 380, 74, 0xA02020, Drawn::TEXT}, {90, 200, 90, 380, 104, INK, Drawn::TEXT},
                      {90, 200, 137, 328, 151, INK, Drawn::TEXT}, {90, 208, 189, 351, 203, INK, Drawn::TEXT}, {18, 348, 224, 392, 238, WHITE}, {0, 60, 110, 150, 200, 0xE8DCC0, Drawn::DISC}};
    };
    struct Case {
        const char *file;
        hud::Overlay overlay;
        Drawns screens[2];
        int spots;
    };
    std::vector<Case> cases;
    { // the title
        Drawns top = {{24, -17, 0, 417, 240, 0x603018, Drawn::SHADES, BG, 0x3080D0}, {600, -15, 0, 409, 45, 0xF0C040, Drawn::TEXT}, {6, 112, 215, 288, 232, WHITE, Drawn::TEXT}, {24, 44, 22, 356, 214, 0xF0A010}, {0, 60, 60, 340, 130, 0xD02020, Drawn::TEXT}, {0, 80, 160, 320, 200, 0x40C0C0, Drawn::TEXT}, {6, -2, -2, 402, 242, 0, Drawn::STARS}};
        Drawns bottom = {{6, 0, 0, 320, 240, 0x808080, Drawn::PLAIN, BG}, {192, 0, 0, 320, 240, 0x909090, Drawn::TEXT, PATTERN}, {42, 80, 28, 240, 78, LILAC}, {0, 96, 44, 224, 62, INK, Drawn::TEXT}, {42, 76, 84, 244, 142, 0xC0A820}, {0, 100, 102, 220, 124, INK, Drawn::TEXT}, {30, 60, 154, 260, 189, LILAC}, {0, 72, 164, 248, 178, INK, Drawn::TEXT}, {24, 60, 193, 260, 228, LILAC}, {0, 72, 203, 248, 217, INK, Drawn::TEXT}};
        cases.push_back({"title", hud::TITLE, {top, bottom}, 1});
    }
    const Drawns page = {{48, -16, 0, 416, 240, 0xF8F4E8, Drawn::PLAIN, PAGE}, {0, 0, 0, 400, 8, 0x803830}, {0, 0, 37, 400, 39, 0x2080A0}, {0, 0, 62, 400, 63, 0xA0B0C0}, {0, 0, 88, 400, 89, 0xA0B0C0}, {0, 0, 114, 400, 115, 0xA0B0C0}, {0, 0, 140, 400, 141, 0xA0B0C0}, {0, 0, 166, 400, 167, 0xA0B0C0},
                         {0, 0, 192, 400, 193, 0xA0B0C0}, {0, 0, 218, 400, 219, 0xA0B0C0}, {30, 222, 32, 362, 69, 0x202020}, {0, 230, 44, 320, 58, WHITE, Drawn::TEXT}, {48, 41, 23, 121, 36, INK, Drawn::TEXT}, {24, 42, 49, 73, 62, 0x408080, Drawn::TEXT}, {174, 41, 74, 279, 90, INK, Drawn::TEXT},
                         {78, 42, 98, 151, 116, 0x408080, Drawn::TEXT}, {4, 58, 124, 102, 168, 0xE08080, Drawn::DISC}, {4, 106, 124, 150, 168, 0x606080, Drawn::DISC}, {4, 154, 124, 198, 168, 0x40A060, Drawn::DISC}, {4, 202, 124, 246, 168, 0xE04040, Drawn::DISC}, {4, 250, 124, 294, 168, 0x90A040, Drawn::DISC}, {4, 298, 124, 342, 168, 0x4090A0, Drawn::DISC},
                         {72, 41, 179, 146, 194, 0x408080, Drawn::TEXT}, {36, 304, 179, 356, 192, INK, Drawn::TEXT}, {90, 42, 205, 162, 220, 0x408080, Drawn::TEXT}, {96, 217, 205, 359, 220, INK, Drawn::TEXT}};
    { // the choice of a diary, then a message over it
        Drawns bottom = {{18, 0, 0, 320, 240, 0x7050F0, Drawn::SHADES, UNDER, 0xF0E8C0}, {6, 0, 0, 320, 240, 0, Drawn::STARS, PATTERN}, {24, 0, 0, 320, 24, 0xF0E080}, {0, 22, 4, 246, 20, 0x3020A0, Drawn::TEXT}};
        add(bottom, help);
        for (int i = 0; i < 3; i++) {
            float y = 50.0f * float(i);
            add(bottom, {{78, 14, 24 + y, 306, 74 + y, i ? LILAC : YELLOW}, {42, 21, 31 + y, 66, 42 + y, INK, Drawn::TEXT}, {6, 35, 46 + y, 55, 64 + y, INK}, {48, 136, 47 + y, 216, 60 + y, INK, Drawn::TEXT}, {36, 224, 32 + y, 283, 43 + y, INK, Drawn::TEXT}});
        }
        add(bottom, button(0, LILAC)), add(bottom, button(3, ORANGE));
        cases.push_back({"diary", hud::SHEET, {page, bottom}, 5});
        add(bottom, {{60, -40, 0, 360, 240, 0, Drawn::DARK, 0x63740802}, {864, 8, 12, 312, 228, 0xF8F0E0}, {1182, 22, 36, 299, 52, INK, Drawn::TEXT}, {0, 22, 70, 280, 86, INK, Drawn::TEXT}, {6, 291, 211, 311, 230, 0xD04040}});
        cases.push_back({"diary_message", hud::SHEET, {page, bottom}, 1});
    }
    { // whether to save: no name above, no buttons below
        Drawns bottom = {{36, 0, 0, 320, 240, 0x7050F0, Drawn::SHADES, UNDER, 0xF0E8C0}, {6, 0, 0, 320, 240, 0, Drawn::STARS, PATTERN}, {6, 0, 22, 320, 118, 0xF0E080, Drawn::TEXT}, {54, 6, 106, 314, 238, 0xF8F0E0}, {6, 13, 112, 24, 129, 0xD04040},
                         {0, 40, 120, 280, 136, INK, Drawn::TEXT}, {78, 68, 192, 144, 233, YELLOW}, {0, 90, 206, 122, 220, INK, Drawn::TEXT}, {78, 176, 192, 252, 233, LILAC}, {0, 198, 206, 230, 220, INK, Drawn::TEXT}};
        cases.push_back({"save", hud::SHEET, {page, bottom}, 1});
    }
    { // the Yo-kai Pad
        Drawns top = above, bottom = below;
        add(top, team());
        for (int i = 0; i < 10; i++) {
            float x = 26 + 68 * float(i / 2), y = i & 1 ? 106.0f : 34.0f;
            add(bottom, {{i ? 6u : 30u, x - (i ? 0 : 4), y - (i ? 0 : 4), x + 64 + (i ? 0 : 4), y + 72, i ? 0xE0E0F0u : 0xA0A020u}, {0, x + 10, y + 8, x + 54, y + 48, i & 1 ? 0xC05050u : 0x8050C0u, Drawn::DISC}, {0, x + 4, y + 54, x + 60, y + 68, YELLOW, Drawn::TEXT}});
        }
        add(bottom, name(true));
        add(bottom, {{42, 2, 18, 318, 34, 0, Drawn::STARS}, {0, 20, 25, 300, 27, WHITE}, {0, 2, 19, 14, 33, 0x404040}, {0, 306, 19, 318, 33, 0x404040}, {0, 152, 18, 168, 34, WHITE, Drawn::DISC}, {36, 295, 78, 318, 130, WHITE}});
        add(bottom, help), add(bottom, button(3, ORANGE)), add(bottom, button(0, LILAC)), add(bottom, button(1, LILAC));
        add(bottom, {{6, 162, 214, 238, 240, WHITE}, {18, 195, 228, 222, 238, INK, Drawn::TEXT}});
        cases.push_back({"pad", hud::SHEET, {top, bottom}, 4});
    }
    { // the medals: the list, and the wheel
        Drawns top = above, list = below, wheel = below;
        add(top, stats());
        for (int i = 0; i < 6; i++) {
            float y = 62 + 25 * float(i);
            add(list, {{30, 38, y, 290, y + 23, i ? 0xE8E0F0u : YELLOW}, {6, 44, y + 1, 64, y + 21, 0xE08040, Drawn::DISC}, {48, 68, y + 4, 150, y + 18, INK, Drawn::TEXT}, {30, 180, y + 4, 226, y + 18, BLUE, Drawn::TEXT}, {30, 234, y + 4, 284, y + 18, 0x8030A0, Drawn::TEXT}});
        }
        add(list, name(false)), add(list, {{30, 190, 28, 318, 44, BLUE}, {30, 158, 28, 186, 44, WHITE, Drawn::TEXT}, {18, 306, 62, 310, 206, YELLOW}}), add(list, button(0, LILAC)), add(list, button(2, LILAC)), add(list, button(3, ORANGE));
        cases.push_back({"medals", hud::SHEET, {top, list}, 4});
        add(wheel, {{150, 56, 10, 264, 218, 0x302840, Drawn::DISC}, {42, 127, 81, 193, 147, 0x9080C0, Drawn::DISC}});
        constexpr float AT[6][2] = {{88, 64}, {138, 35}, {188, 64}, {88, 120}, {138, 149}, {188, 120}};
        for (auto &m : AT) wheel.push_back({4, m[0], m[1], m[0] + 44, m[1] + 44, 0xF0D080, Drawn::DISC});
        add(wheel, name(false));
        for (int i = 0; i < 4; i++) add(wheel, button(i, i == 3 ? ORANGE : LILAC));
        cases.push_back({"wheel", hud::SHEET, {top, wheel}, 5});
    }
    { // the inventory; whom a thing is for; a question over it
        Drawns top = above, bottom = below;
        add(top, {{24, 48, 16, 354, 42, 0xF0E0A0}, {54, 32, 63, 370, 226, 0xF8F0E0}, {6, 44, 76, 108, 140, 0xC08040, Drawn::DISC}, {48, 121, 78, 260, 93, INK, Drawn::TEXT}, {90, 121, 104, 350, 118, 0x606060, Drawn::TEXT}, {90, 50, 175, 340, 189, INK, Drawn::TEXT}});
        add(bottom, {{108, 25, 64, 297, 193, 0xE8E0F8}});
        for (int i = 0; i < 24; i++) bottom.push_back({6, 30 + 43 * float(i % 6), 68 + 42 * float(i / 6 % 3), 66 + 43 * float(i % 6), 104 + 42 * float(i / 6 % 3), 0xD0A060, Drawn::DISC});
        add(bottom, name(false)), add(bottom, {{30, -292, 20, 372, 80, 0, Drawn::STARS}, {42, 29, 21, 291, 52, 0x9070D0}, {12, 2, 33, 318, 44, 0, Drawn::STARS}, {0, 2, 33, 14, 44, WHITE}, {0, 306, 33, 318, 44, WHITE}, {18, 24, 200, 296, 204, YELLOW}});
        add(bottom, button(0, LILAC)), add(bottom, button(3, ORANGE));
        cases.push_back({"inventory", hud::SHEET, {top, bottom}, 3});
        Drawns whom = bottom; // its shade is one of the page's own pictures, and it has other buttons
        add(whom, {{6, 0, 0, 320, 240, 0, Drawn::DARK}, {72, 6, 2, 314, 206, 0xF0E8D0}, {60, 20, 8, 200, 22, INK, Drawn::TEXT}});
        for (int i = 0; i < 6; i++) add(whom, {{18, 22, 32 + 28 * float(i), 298, 60 + 28 * float(i), i ? LILAC : YELLOW}, {30, 30, 40 + 28 * float(i), 140, 54 + 28 * float(i), INK, Drawn::TEXT}});
        add(whom, button(0, LILAC)), add(whom, button(3, ORANGE)), add(whom, button(2, LILAC));
        cases.push_back({"inventory_whom", hud::SHEET, {top, whom}, 4});
        add(bottom, {{6, 0, 0, 320, 240, 0, Drawn::DARK, 0x63740802}, {54, 6, 70, 314, 178, 0xF8F0E0}, {60, 30, 84, 290, 98, INK, Drawn::TEXT}, {30, 60, 130, 140, 162, YELLOW}, {30, 180, 130, 260, 162, LILAC}});
        cases.push_back({"inventory_question", hud::SHEET, {top, bottom}, 1});
    }
    { // the settings: rows that go on under the band and the buttons
        Drawns top = above, bottom = below;
        add(top, {{36, 180, 94, 342, 208, 0xE0E0E8}});
        for (int i = 0; i < 7; i++) add(bottom, {{18, 22, 24 + 30 * float(i), 298, 52 + 30 * float(i), i ? LILAC : YELLOW}, {48, 32, 31 + 30 * float(i), 132, 45 + 30 * float(i), INK, Drawn::TEXT}});
        add(bottom, help), add(bottom, name(false)), add(bottom, button(0, LILAC)), add(bottom, button(3, ORANGE));
        cases.push_back({"settings", hud::SHEET, {top, bottom}, 3});
    }
    { // the map of the trains: a list as large as a window, but under the bars; its own pattern
        Drawns top = {{12, -16, 0, 416, 240, 0x40A0C0, Drawn::SHADES, BG, 0xF0F0C0}, {6, -16, 0, 416, 240, 0, Drawn::STARS, PATTERN}, {6, -254, -263, 546, 537, 0x80C080}, {126, -129, -20, 583, 309, 0xE04040, Drawn::TEXT}, {42, 0, 181, 400, 243, 0xF8F8F0}, {96, 142, 223, 258, 236, INK, Drawn::TEXT}};
        Drawns bottom = {{18, 0, 0, 320, 240, 0x40A0C0, Drawn::SHADES, UNDER, 0xF0F0C0}, {6, 0, 0, 320, 240, 0, Drawn::STARS, PATTERN}, {216, 10, 20, 304, 240, 0xE0F0F0}, {0, 20, 30, 200, 44, INK, Drawn::TEXT}, {0, 20, 60, 200, 74, INK, Drawn::TEXT}, {18, 306, 26, 310, 170, YELLOW}};
        add(bottom, help), add(bottom, {{24, 0, 0, 320, 24, 0xF0E080}}), add(bottom, button(0, LILAC)), add(bottom, button(3, ORANGE));
        cases.push_back({"trains", hud::SHEET, {top, bottom}, 3});
    }
    static backend::Image *pictures[compose::SOURCES] = {nullptr, nullptr, marks::picture()};
    static hud::Arrangement a;
    std::vector<uint32_t> rows;
    hud::Player player;
    player.drift = 37;
    int hazy = 0;
    for (Case &c : cases) {
        for (Drawns &screen : c.screens)
            for (Drawn &d : screen) d.fog = hazy % 2; // the game leaves the street's fog on in some
        hazy++;
        const std::string what = std::string("menu ") + c.file;
        auto good = [&](bool is, const char *why) { check(is, (what + ": " + why).c_str()); };
        Shown shown;
        shown.draw(hud::NONE, c.screens, 2);
        good(shown.sight.menu == c.overlay && !shown.sight.layer, "seen while the bottom screen is shown whole");
        shown.draw(c.overlay, c.screens, 1), good(!shown.sight.composed, "not ready at once");
        shown.draw(c.overlay, c.screens, 4), good(shown.sight.composed && shown.sight.menu == c.overlay, "ready after a few pictures");
        for (int k = 0; k < pica::gpu::KEPT; k++) pictures[compose::UNDER_TOP + k] = shown.kept[k] ? shown.kept[k]->image() : nullptr;
        pictures[compose::CARDS] = shown.layers[0]->image(), pictures[compose::BOTTOM] = shown.layers[1]->image();
        hud::arrange(c.overlay, shown.sight, player, &a);
        int draws = compose_pc(a, pictures, &rows);
        write_png(folder + "/menu_" + c.file + ".png", rows.data(), compose::WIDTH, compose::HEIGHT);
        int pink = 0;
        for (uint32_t p : rows) pink += (p & 0xFFFFFF) == 0xFF00FF || (p & 0xFFFFFF) == 0;
        std::printf("menu %s: %d pieces in %d draws, %d places for a finger, %d of another picture\n", c.file, a.piece_count, draws, a.spot_count, pink);
        good(!pink, "nothing left of another picture, and no holes");
        good(draws <= 10 && a.piece_count < compose::PIECES, "few draws");
        good(a.spot_count == c.spots, "its places for a finger");
        // a finger ends where the game has drawn what is under it: the bottom screen's pieces and places go the same way
        for (int i = 0; i < a.spot_count; i++) {
            const compose::Box &p = a.spots[i].place, &t = a.spots[i].touches;
            float x = p.x + p.w / 2, y = p.y + p.h / 2, tx = t.x + t.w / 2, ty = t.y + t.h / 2;
            const compose::Piece *under = nullptr;
            for (int k = 0; k < a.piece_count; k++) {
                const compose::Piece &q = a.pieces[k];
                if (q.source == compose::BOTTOM && x >= q.to.x && x < q.to.x + q.to.w && y >= q.to.y && y < q.to.y + q.to.h) under = &q;
            }
            good(under, "something under each of them");
            if (!under) continue;
            float gx = under->from.x + (x - under->to.x) * under->from.w / under->to.w, gy = under->from.y + (y - under->to.y) * under->from.h / under->to.h;
            good(std::fabs(gx - tx) < 9 && std::fabs(gy - ty) < 6, "which is what it touches");
            if (std::fabs(gx - tx) >= 9 || std::fabs(gy - ty) >= 6) std::printf("   %.0f,%.0f is over %.0f,%.0f but touches %.0f,%.0f\n", x, y, gx, gy, tx, ty);
        }
        // once it is there, no picture is lost
        int content = 0;
        for (int n = 0; n < 60; n++) {
            shown.layers[1].reset(), shown.draw(c.overlay, c.screens, 1), content += shown.layers[1] != nullptr;
        }
        good(content == 60, "every picture of the bottom screen is shown");
        Drawns other[2] = {c.screens[0], c.screens[1]};
        other[0][0].texture = 99, shown.draw(c.overlay, other, 1);
        if (c.overlay == hud::SHEET) good(!shown.sight.composed, "another page isn't shown on the ground of this one");
        shown.draw(c.overlay, other, 5), good(shown.sight.composed, "but on its own");
        if (c.overlay != hud::SHEET || !std::strcmp(c.file, "save")) continue; // which has no bar
        { // the bars slide in: kept where they come to rest, not on their way
            Drawns still[2] = {other[0], other[1]};
            for (float y : {-20.0f, -12.0f, -6.0f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}) {
                Drawns moving[2] = {still[0], still[1]};
                for (Drawn &d : moving[1])
                    if (d.y0 < 5 && d.y1 < 25) d.y0 += y, d.y1 += y;
                shown.draw(c.overlay, moving, 1);
            }
            good(shown.kept[compose::BARS - compose::UNDER_TOP]->p[size_t(23) * 320 + 300] != 0, "the bar above, once it has come to rest");
        }
        bool named = false; // on its own, over the bar
        for (Drawn &d : other[1])
            if (d.y0 == 0 && d.y1 == 22) d.color ^= 0xFF00, named = true; // another name in the bar
        uint32_t before = shown.kept[compose::BARS - compose::UNDER_TOP]->p[size_t(10) * 320 + 12];
        shown.draw(c.overlay, other, 8);
        good(!named || shown.kept[compose::BARS - compose::UNDER_TOP]->p[size_t(10) * 320 + 12] != before, "another name comes at once");
    }
    tracker.show(hud::NONE);
}

// From an answer to the menu it opens: the black between isn't drawn, and what has nothing on it isn't shown
static void between() {
    Flat ground{0, 1, 6, -32, 0, 432, 240}, below{1, 1, 18, 0, 0, 320, 240}, name{1, 1, 18, 0, 0, 320, 24}, thing{1, 1, 18, 23, 86, 297, 114}, black[2] = {{0, 0, 3, 0, 0, 800, 480}, {1, 0, 3, 0, 0, 640, 480}},
        veil{1, 1, 6, 0, 0, 320, 240}, band{1, 1, 18, 0, 38, 320, 186}, answer{1, 1, 72, 78, 50, 242, 91}, dot{0, 1, 6, 10, 10, 30, 30}, low{1, 1, 6, 10, 10, 30, 30};
    int blacks = 0;
    auto draw = [&](int screen, const std::vector<Flat> &flats, bool deep) {
        tracker.wants(screen);
        if (deep) tracker.deep(screen);
        for (const Flat &f : flats) {
            tracker.wants(screen);
            const bool skip = tracker.draw(f).skip;
            blacks += f.vertices == 3 && !skip;
        }
        return tracker.done(screen);
    };
    auto pair = [&](const std::vector<Flat> &top, const std::vector<Flat> &bottom, bool deep) { bool hold = draw(0, top, deep).hold; return draw(1, bottom, false).hold && hold; };
    for (int turn = 0; turn < 3; turn++) {
        tracker.show(hud::NONE);
        for (int i = 0; i < 200; i++) check(!pair({dot}, {low}, true), "the street is shown"); // whatever was before is over
        blacks = 0, pair({dot, black[0]}, {black[1]}, true), check(blacks == 2, "a street that turns black does");
        pair({dot}, {veil, band, answer}, true), blacks = 0;
        check(tracker.sight().ask.there, "a question");
        for (int i = 0; i < 10; i++) check(!pair({dot, black[0]}, {low, black[1]}, true), "after its answer the street is still shown");
        check(!blacks, "and doesn't turn black");
        for (int i = 0; i < 8; i++) check(pair({black[0]}, {black[1]}, false), "nothing is there: the street stays");
        check(tracker.sight().nothing, "which is known");
        blacks = 0;
        if (turn == 0) { // a menu
            check(pair({ground, black[0]}, {below, name, thing, black[1]}, false), "nor is a menu's first picture shown whole");
            tracker.show(hud::SHEET);
            int pictures = 0;
            while (!tracker.sight().composed && pictures < 20) pair({ground, dot}, {below, name, thing}, false), pictures++;
            check(pictures <= 5, "which is there a few pictures later");
        } else if (turn == 1) { // another street
            check(!pair({dot, black[0]}, {low, black[1]}, true) && !blacks, "another street is there at once");
            pair({dot}, {low}, true), pair({dot, black[0]}, {black[1]}, true), check(blacks == 2, "and may turn black later");
        } else {
            blacks = 0, check(!pair({black[0], dot}, {black[1]}, false) && blacks == 2, "something written on black has its black"), pair({dot}, {veil, band, answer}, true);
            int held = 0;
            while (held < 200 && pair({black[0]}, {black[1]}, false)) held++;
            check(held <= 60, "something that takes long");
            blacks = 0, pair({black[0]}, {black[1]}, false), check(blacks == 2, "is black");
        }
    }
    // the same for a menu the player opens, but for a shorter time
    for (int i = 0; i < 200; i++) pair({dot}, {low}, true);
    tracker.expect(), pair({dot}, {low}, true), blacks = 0;
    for (int i = 0; i < 10; i++) pair({dot, black[0]}, {low, black[1]}, true);
    check(!blacks && pair({black[0]}, {black[1]}, false), "a menu the player opens: no black either");
    for (int i = 0; i < 200; i++) pair({dot}, {low}, true);
    tracker.expect();
    for (int i = 0; i < 90; i++) pair({dot}, {low}, true);
    blacks = 0, pair({dot, black[0]}, {black[1]}, true), check(blacks == 2, "if it doesn't come, the street may turn black again");
    tracker.show(hud::NONE), pair({dot}, {low}, true);
}

// Something to answer in the street: the places are those of a shop's question. Only its window is to be seen of the bottom screen
static void questions(const std::string &folder) {
    constexpr uint32_t PAPER = 0xE4D8F4, LILAC = 0xB8A0E8, YELLOW = 0xF0D020, INK = 0x202028;
    const Drawns top = {{12, 0, 0, 400, 240, 0x9DB57A, Drawn::SHADES, 21, 0x7C8A8C}, {18, 14, 163, 386, 238, 0xF4F4FA}, {198, 40, 182, 320, 196, INK, Drawn::TEXT}};
    const Drawns map = {{6, 0, 20, 512, 276, 0xFF00FF, Drawn::PLAIN, 0x2C6CE384}, {6, 93, 136, 109, 152, 0xFF00FF, Drawn::DISC, 0x2C6CE384}, {54, 0, 0, 320, 240, 0xFF00FF, Drawn::PLAIN, 0xFEB6DB66}, {144, 74, 4, 246, 17, 0xFF00FF, Drawn::TEXT, 9},
                        {18, 8, 198, 81, 240, 0xFF00FF, Drawn::DISC, 0xFEB6DB66}, {12, 288, -2, 320, 23, 0xFF00FF, Drawn::PLAIN, 0xFEB6DB66}, {6, 0, 0, 320, 240, 0, Drawn::DARK, 0x63740802}};
    struct {
        const char *file;
        std::vector<float> answers; // their upper edges
        float from, to;             // the band
    } cases[] = {{"three", {50, 93, 136}, 38, 186}, {"two", {71, 114}, 38, 186}, {"read", {}, 60, 160}, {"five", {5, 48, 91, 134, 177}, 0, 230}};
    static backend::Image *pictures[compose::SOURCES] = {nullptr, nullptr, marks::picture()};
    static hud::Arrangement a;
    std::vector<uint32_t> rows;
    for (auto &c : cases) {
        const std::string what = std::string("question ") + c.file;
        auto good = [&](bool is, const char *why) { check(is, (what + ": " + why).c_str()); };
        Drawns below = map;
        add(below, {{18, 0, c.from, 320, c.to, PAPER, Drawn::PLAIN, 0x63740802}, {6, 0, c.from + 2, 320, c.to - 2, PAPER, Drawn::PLAIN, 0x63740802}});
        for (size_t i = 0; i < c.answers.size(); i++) add(below, {{72, 78, c.answers[i], 242, c.answers[i] + 41, i ? LILAC : YELLOW, Drawn::PLAIN, 0x7D447076}, {42, 128, c.answers[i] + 12, 192, c.answers[i] + 25, INK, Drawn::TEXT, 9}});
        if (c.answers.empty()) add(below, {{240, 40, 84, 280, 98, INK, Drawn::TEXT, 9}, {180, 40, 106, 210, 120, INK, Drawn::TEXT, 9}});
        const Drawns screens[2] = {top, below}, before[2] = {top, map};
        Shown shown;
        shown.draw(hud::EXPLORING, before, 2), good(!shown.sight.ask.there, "a shade alone asks nothing");
        shown.draw(hud::EXPLORING, screens, 1), good(shown.sight.ask.there && shown.sight.ask.count == int(c.answers.size()), "it is seen, with its answers");
        hud::arrange(hud::ASKING, shown.sight, {}, &a), good(a.piece_count == 1, "nothing goes over the scene while the picture still is of signs");
        shown.draw(hud::ASKING, screens, 2), good(!shown.sight.layer, "then it is whole");
        pictures[compose::TOP] = shown.layers[0]->image(), pictures[compose::BOTTOM] = shown.layers[1]->image();
        hud::arrange(hud::ASKING, shown.sight, {}, &a);
        int draws = compose_pc(a, pictures, &rows), pink = 0;
        write_png(folder + "/question_" + c.file + ".png", rows.data(), compose::WIDTH, compose::HEIGHT);
        for (uint32_t p : rows) pink += (p & 0xFFFFFF) == 0xFF00FF;
        std::printf("question %s: %d pieces in %d draws, %d places for a finger, %d of the map\n", c.file, a.piece_count, draws, a.spot_count, pink);
        good(!pink, "nothing of the map and its icons");
        good(a.spot_count == int(std::max(c.answers.size(), size_t(1))), "a place for a finger on each answer, or on all that is to be read");
        for (int i = 0; i < a.spot_count; i++) {
            const compose::Box &p = a.spots[i].place, &t = a.spots[i].touches;
            good(p.x >= 0 && p.y >= 0 && p.x + p.w <= compose::WIDTH && p.y + p.h <= 372, "above what is being said");
            if (c.answers.empty()) good(a.spots[i].button == 1, "a finger goes on, as A does");
            else good(t.y > c.answers[size_t(i)] && t.y + t.h < c.answers[size_t(i)] + 41 && t.x > 78 && t.x + t.w < 242, "a finger ends on that answer");
            if (i) good(p.y >= a.spots[i - 1].place.y + a.spots[i - 1].place.h - 1, "apart from each other");
        }
        float middle = 0;
        for (int i = 1; i < a.piece_count; i++)
            if (a.pieces[i].source == compose::BOTTOM) middle = a.pieces[i].to.x + a.pieces[i].to.w / 2;
        good(std::fabs(middle - compose::WIDTH / 2) < 2, "in the middle");
    }
    auto loose = [&](Drawns more) {
        Drawns below = map;
        add(below, more);
        const Drawns screens[2] = {top, below};
        Shown shown;
        shown.draw(hud::ASKING, screens, 3);
        return shown.sight.ask;
    };
    { // the map alone, at its largest and as large as the screen, with all its signs and the black that comes over it
        for (float by : {339.0f, 0.0f}) {
            const Drawns street[2] = {top, {{6, -by, -by, by ? 685.0f : 320, by ? 612.0f : 240, PAPER}, {54, -8, -8, 8, 8, INK}, {42, -389, -427, -289, -393, INK}, {6, 149, 109, 171, 131, INK}, {54, 0, 0, 320, 240, PAPER, Drawn::PLAIN, 0xFEB6DB66}, {168, 57, 4, 262, 17, INK, Drawn::TEXT},
                                            {18, 8, 198, 81, 240, PAPER}, {18, 90, 208, 144, 240, PAPER}, {18, 303, 66, 311, 162, PAPER}, {12, 288, -2, 320, 23, PAPER}, {3, 0, 0, 640, 480, INK}}};
            Shown shown;
            shown.draw(hud::EXPLORING, street, 3);
            check(!shown.sight.ask.there, "the map asks nothing");
        }
    }
    check(!loose({{6, 0, 0, 120, 78, PAPER, Drawn::PLAIN, 5}}).there, "the face of someone who talks above is no window");
    check(loose({{72, 78, 71, 242, 112, YELLOW, Drawn::PLAIN, 5}}).there && loose({{54, 30, 50, 290, 170, PAPER, Drawn::PLAIN, 5}}).there, "a window of another shape is one, or answers without any");
}

int main(int argc, char **argv) {
    std::string folder = argc > 1 ? argv[1] : ".";
    if (!backend::init()) return std::puts("no Direct3D"), 1;
    tracks();
    menus(folder);
    questions(folder);
    between();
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

    { // Blasters: the same map, but above the player's own gauge, which goes from line 186 to 214 and from column 4 to 114
        hud::Arrangement street_ = a;
        player.raised = true, hud::arrange(hud::EXPLORING, sight, player, &a), player.raised = false, apart();
        check(a.piece_count == street_.piece_count && a.spot_count == street_.spot_count, "in Blasters, all of the same signs");
        for (int i = 1; i < a.piece_count; i++) {
            const compose::Box &p = a.pieces[i].to;
            check(p.x >= 114 * 2.4f || p.y + p.h <= 186 * 544 / 240.0f - 4 || p.y >= 214 * 544 / 240.0f, "none of them over one's own gauge");
            check(p.y >= 107 * 544 / 240.0f || p.x > 400, "nor as high as that of a large one may be");
        }
        for (int i = 0; i < a.spot_count; i++) check(a.spots[i].place.x >= 114 * 2.4f || a.spots[i].place.y + a.spots[i].place.h <= 186 * 544 / 240.0f, "nor a place for a finger");
        compose_pc(a, pictures, &rows), write_png(folder + "/hud_blasters.png", rows.data(), compose::WIDTH, compose::HEIGHT);
    }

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
    { // with a large one's gauge on the left all of it goes to the right, in the fight, in a game and with a window over it
        hud::Arrangement left = {}, right = {};
        for (hud::Overlay o : {hud::FIGHTING, hud::TOUCHING, hud::PANEL}) {
            hud::Sight s = battle;
            s.choosing = o == hud::TOUCHING, s.busy = o == hud::PANEL;
            player.right = false, hud::arrange(o, s, player, &left), player.right = true, hud::arrange(o, s, player, &right);
            check(left.piece_count == right.piece_count && left.spot_count == right.spot_count, "the same things on either side");
            bool same = true, clear = true;
            int moved = 0;
            for (int i = 0; i < left.piece_count; i++) {
                const compose::Box &l = left.pieces[i].to, &r = right.pieces[i].to;
                const bool stays = l.x == r.x, over = std::fabs(r.x + r.w - (compose::WIDTH - l.x)) < 0.01f;
                same &= (stays || over) && l.y == r.y && l.w == r.w && l.h == r.h, moved += !stays;
                clear &= i == 0 || r.x > 62 || r.y > 250 || r.x + r.w < 24;
            }
            for (int i = 0; i < left.spot_count; i++) same &= left.spots[i].touches.x == right.spots[i].touches.x && left.spots[i].order == right.spots[i].order && left.spots[i].button == right.spots[i].button;
            check(same && moved > 0, "as far from that edge as from the other");
            check(clear, "and nothing over the gauge");
            if (a = right; o == hud::FIGHTING) apart();
            compose_pc(a, pictures, &rows);
            write_png(folder + "/hud_right_" + hud::OVERLAY_NAMES[o] + ".png", rows.data(), compose::WIDTH, compose::HEIGHT);
        }
        player.right = false;
    }
    for (int i = 0; i < hud::ORDERS; i++) { // the one picked is told from the others
        player.pick = i, hud::arrange(hud::FIGHTING, battle, player, &a), apart();
        int rings = 0;
        for (int k = 0; k < a.piece_count; k++) rings += a.pieces[k].ring == 3.5f;
        check(rings == 1, "one of the orders is picked");
    }
    player.pick = hud::TARGET, battle.fast = battle.banner = true;
    hud::arrange(hud::FIGHTING, battle, player, &a), apart(), compose_pc(a, pictures, &rows);
    write_png(folder + "/hud_fast.png", rows.data(), compose::WIDTH, compose::HEIGHT);
    for (int i = 1; i < a.piece_count; i++) check(a.pieces[i].to.y >= 68 || a.pieces[i].to.x < 160 || a.pieces[i].alpha == 0, "nothing over a line of text above");
    player = {}, battle.fast = battle.banner = false;
    battle.ready = battle.message = true, battle.bars = 0, hud::arrange(hud::FIGHTING, battle, player, &a), apart(), compose_pc(a, pictures, &rows);
    write_png(folder + "/hud_ready.png", rows.data(), compose::WIDTH, compose::HEIGHT);
    for (int i = 1; i < a.piece_count; i++) check(a.pieces[i].to.y + a.pieces[i].to.h < 367, "nor over a message");
    battle.ready = battle.message = false, battle.bars = 7;
    for (int game = 0; game < 2; game++) {
        battle.choosing = !game, battle.charging = battle.told = game, hud::arrange(hud::TOUCHING, battle, player, &a), compose_pc(a, pictures, &rows);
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
        all.header_right = all.band = all.spare = all.shade = true, all.slots = 15, all.leads = 2, all.window = {6, 6, 300, 200};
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

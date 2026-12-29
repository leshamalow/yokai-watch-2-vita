// The arrangements of vita/src/layout.cpp, on a PC: nothing off the screen, touches land where they are
// aimed at, and scenes change when they should. Needs nothing else of the port.
#include "layout.h"

#include <cmath>
#include <cstdio>

using namespace layout;

static int failures = 0;
static void check(bool good, const char *what) {
    if (!good) failures++, std::printf("wrong: %s\n", what);
}

static uint64_t serial = 0;
static bool pad = false, map = false, window = false; // what is known by its textures
static pica::SceneInfo scene(int top, int top3d, int bottom, int textures) {
    pica::SceneInfo s;
    s.top_draws = top, s.top_3d_draws = top3d, s.bottom_draws = bottom;
    for (int i = 0; i < textures; i++) s.bottom_textures.push_back(uint64_t(i));
    if (pad) s.bottom_textures.push_back(0x5325A30E), s.bottom_textures.push_back(0x100000000ull | (0x5D13C3EC ^ 1));
    if (map) s.bottom_textures.push_back(0x2C6CE384), s.bottom_textures.push_back(0xFEB6DB66);
    if (window) s.bottom_textures.push_back(0x63740802), s.bottom_textures.push_back(0x7D447076);
    s.serial = ++serial;
    return s;
}
static double now = 0;
static void play(Director &d, int top, int top3d, int bottom, int textures, double seconds) { // 30 frames a second
    for (double end = now + seconds; now < end; now += 1.0 / 60) d.follow(scene(top, top3d, bottom, textures), now);
}
static void explore(Director &d, double seconds) {
    map = true;
    play(d, 40, 38, 13, 2, seconds);
    map = false;
}

int main() {
    for (int k = 0; k < KINDS; k++) {
        View v = view_of(Kind(k));
        for (const Rect &r : v.screen) check(!r.w || (r.x >= 0 && r.y >= 0 && r.x + r.w <= WIDTH + 0.5f && r.y + r.h <= HEIGHT + 0.5f), "on the screen");
        check(std::abs(v.screen[0].w / v.screen[0].h - 5.0f / 3) < 0.01f, "the top screen's proportions");
        check(!v.screen[1].w || std::abs(v.screen[1].w / v.screen[1].h - 4.0f / 3) < 0.01f, "the bottom screen's proportions");
    }

    Director d;
    explore(d, 1);
    check(d.scene() == FIELD && d.kind() == MAP, "exploring: the map");
    play(d, 40, 38, 1, 1, 0.1);
    check(d.scene() == FIELD, "a moment of something else changes nothing");
    explore(d, 0.1);
    play(d, 40, 38, 1, 1, 1);
    check(d.scene() == CUTSCENE && !d.view(now).screen[1].w, "a scene: the top screen alone");
    play(d, 1, 0, 1, 0, 1);
    check(d.scene() == CUTSCENE, "nothing at all, for a moment");
    play(d, 1, 0, 1, 0, 3);
    check(d.scene() == CUTSCENE, "or for long: a film");
    pad = true;
    play(d, 30, 14, 26, 8, 1);
    check(d.scene() == MENU && d.kind() == SIDE, "the Yo-kai Pad: side by side, although it has 3D and as many draws as a battle");
    play(d, 1, 0, 1, 0, 1);
    check(d.scene() == MENU, "nothing in between changes nothing");
    play(d, 13, 0, 28, 8, 1);
    check(d.scene() == MENU, "nor does its next page");
    pad = false;
    play(d, 2, 0, 25, 9, 1);
    check(d.scene() == BACKDROP && d.kind() == LARGE, "a menu with nothing above: large");
    // every point of a large bottom screen, there and back
    Rect r = d.view(now).screen[1];
    for (int x = 0; x < 320; x += 7)
        for (int y = 0; y < 240; y += 7) {
            Touch t = d.touch({true, r.x + (float(x) + 0.5f) * r.w / 320, r.y + (float(y) + 0.5f) * r.h / 240}, now);
            check(t.down && t.x == x && t.y == y, "a touch lands where it is aimed at");
            d.touch({}, now);
        }
    d.touch({true, r.x + 10, 100}, now);
    Touch t = d.touch({true, 5, 100}, now);
    check(t.down && t.x == 0, "a finger that slides off keeps the edge");
    explore(d, 1);
    check(d.scene() == BACKDROP, "nothing moves under the finger");
    d.touch({}, now);
    explore(d, 1);
    check(d.scene() == FIELD, "and then it does");

    r = d.view(now).screen[1];
    t = d.touch({true, r.x + 20, r.y + 20}, now);
    check(!t.down && d.kind() == LARGE, "touching the map makes it large, and is not for the game");
    now += 0.5;
    t = d.touch({true, r.x + 20, r.y + 20}, now);
    check(!t.down, "not even while it lasts");
    d.touch({}, now);
    t = d.touch({true, 480, 272}, now);
    check(t.down && t.x == 160 && t.y == 120, "then the game gets it");
    d.touch({}, now);
    t = d.touch({true, 20, 272}, now);
    check(!t.down && d.kind() == MAP, "beside it: small again");
    d.touch({}, now);

    check(!d.flick(Flick::Down, now) && d.kind() == LARGE, "stick down: large");
    check(!d.flick(Flick::Down, now) && d.kind() == MAP, "and back");
    check(!d.flick(Flick::Up, now) && d.kind() == TOP_ONLY, "stick up: away");
    now += 0.08;
    View half = d.view(now);
    check(half.screen[1].w > 0 && half.alpha > 0 && half.alpha < 0.92f, "it fades");
    now += 1;
    check(!d.view(now).screen[1].w, "and is gone");
    check(!d.flick(Flick::Up, now) && d.kind() == MAP, "and back again");
    check(d.flick(Flick::Right, now) && d.kind() == CONTROLS, "stick right: the next one, to be kept");
    check(d.flick(Flick::Left, now) && d.kind() == MAP, "and left");
    d.flick(Flick::Left, now);

    play(d, 41, 17, 57, 7, 1); // as counted in the game
    check(d.scene() == BATTLE && d.kind() == CONTROLS, "a battle: the controls, for the fingers");
    play(d, 28, 6, 4, 3, 1);
    check(d.scene() == BATTLE, "what it brought: still readable");
    explore(d, 1);
    check(d.scene() == BATTLE, "a battle isn't left at once");
    explore(d, 1);
    check(d.scene() == FIELD, "but it is left");
    window = true;
    explore(d, 1);
    check(d.kind() == CONTROLS, "a question in front of the map: large enough to be answered");
    window = false;
    explore(d, 2.5);
    check(d.scene() == FIELD, "and the map again");

    Director other;
    other.choose("field=side\r\nbattle=nonsense\nhello\n" + std::string("menu=controls"));
    check(other.chosen(FIELD) == SIDE && other.chosen(BATTLE) == CONTROLS && other.chosen(MENU) == CONTROLS, "choices are read");
    Director again;
    again.choose(other.choices());
    check(again.choices() == other.choices(), "and written");
    std::printf("layout: %d wrong\n", failures);
    return failures != 0;
}

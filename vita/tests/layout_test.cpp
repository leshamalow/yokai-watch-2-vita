// vita/src/layout.cpp, on a PC: one screen at a time, the right one for what the game shows; SELECT shows the
// other at once; and nothing the player does reaches the screen that is hidden. Needs nothing else of the port.
#include "layout.h"

#include "frontend/frontend.h"

#include <cmath>
#include <cstdio>

using namespace layout;
using namespace frontend;

static int failures = 0;
static void check(bool good, const char *what) {
    if (!good) failures++, std::printf("wrong: %s\n", what);
}

static uint64_t serial = 0;
static bool pad = false, map = false, window = false, watch = false, message = false; // what is known by its textures
static pica::SceneInfo scene(int top, int top3d, int bottom, int textures) {
    pica::SceneInfo s;
    s.top_draws = top, s.top_3d_draws = top3d, s.bottom_draws = bottom;
    for (int i = 0; i < textures; i++) s.bottom_textures.push_back(uint64_t(i));
    if (pad) s.bottom_textures.push_back(0x5325A30E), s.bottom_textures.push_back(0x100000000ull | (0x5D13C3EC ^ 1));
    if (map) s.bottom_textures.push_back(0x2C6CE384), s.bottom_textures.push_back(0xFEB6DB66);
    if (window) s.bottom_textures.push_back(0x63740802), s.bottom_textures.push_back(0x7D447076);
    if (watch) s.bottom_textures.push_back(0x171B7A65);
    if (message) s.bottom_textures.push_back(0x63740802);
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
static void select(Director &d) { d.buttons(BTN_SELECT), d.buttons(0); }

int main() {
    for (int s = 0; s < 2; s++) {
        View v = view_of(Screen(s));
        const Rect &r = v.place;
        check(v.screen == s && r.x >= 0 && r.y == 0 && r.x + r.w <= WIDTH + 0.5f && r.h == HEIGHT, "as high as the console's screen, and on it");
        check(std::abs(r.w / r.h - (s ? 4.0f / 3 : 5.0f / 3)) < 0.01f, "in proportion");
        check(std::abs(r.x + r.w / 2 - WIDTH / 2) < 0.01f, "in the middle");
    }

    // what starts with which screen
    Director d;
    explore(d, 1);
    check(d.scene() == FIELD && d.shown() == TOP, "exploring: the top screen");
    play(d, 40, 38, 1, 1, 0.1);
    check(d.scene() == FIELD, "a moment of something else changes nothing");
    explore(d, 0.1);
    play(d, 40, 38, 1, 1, 1);
    check(d.scene() == CUTSCENE && d.shown() == TOP, "a scene: the top screen");
    play(d, 1, 0, 1, 0, 4);
    check(d.scene() == CUTSCENE && d.shown() == TOP, "a film: the top screen");
    watch = true;
    play(d, 19, 16, 3, 0, 1); // as counted in the game, these three
    check(d.scene() == LENS && d.shown() == TOP && d.stick() && d.buttons(BTN_A) == BTN_A, "the Yo-kai Lens: the top screen, where it is, with stick and buttons");
    d.buttons(0), message = true;
    play(d, 12, 8, 6, 1, 0.4);
    check(d.scene() == QUESTION && d.shown() == BOTTOM, "something is hidden here: the message about it, which the game waits for");
    check(d.buttons(BTN_A) == BTN_A && d.touch({true, 480, 272}).down, "to be closed by button or finger");
    d.buttons(0), d.touch({}), message = false;
    play(d, 10, 8, 2, 0, 0.4);
    check(d.scene() == LENS && d.shown() == TOP && d.stick(), "then the lens again, at once");
    message = true;
    play(d, 13, 7, 3, 1, 0.4);
    check(d.shown() == BOTTOM, "it got away: the message");
    message = false;
    play(d, 10, 8, 2, 0, 0.4);
    select(d);
    check(d.shown() == BOTTOM && d.touch({true, 480, 272}).down && !d.stick(), "SELECT in the lens: the watch, by finger");
    d.touch({}), watch = false;
    play(d, 40, 38, 1, 1, 1);
    check(d.shown() == TOP, "and what follows starts above");
    pad = true;
    play(d, 30, 14, 26, 8, 1);
    check(d.scene() == MENU && d.shown() == BOTTOM, "the Yo-kai Pad: the bottom screen, although it has 3D above");
    play(d, 1, 0, 1, 0, 1);
    check(d.scene() == MENU, "nothing in between changes nothing");
    play(d, 13, 0, 28, 8, 1);
    check(d.scene() == MENU, "nor does its next page");
    pad = false;
    play(d, 2, 0, 25, 9, 1);
    check(d.scene() == BACKDROP && d.shown() == BOTTOM, "a menu with nothing above: the bottom screen");
    play(d, 16, 0, 23, 4, 1);
    check(d.scene() == DUAL && d.shown() == BOTTOM, "the title's menus: the bottom screen");

    // touches, on the bottom screen
    Rect r = d.view().place;
    for (int x = 0; x < 320; x += 7)
        for (int y = 0; y < 240; y += 7) {
            Touch t = d.touch({true, r.x + (float(x) + 0.5f) * r.w / 320, r.y + (float(y) + 0.5f) * r.h / 240});
            check(t.down && t.x == x && t.y == y, "a touch lands where it is aimed at");
            d.touch({});
        }
    check(!d.touch({true, 5, 100}).down, "a touch beside the picture is nobody's");
    check(!d.touch({true, 480, 272}).down, "even when it slides onto it");
    d.touch({});
    d.touch({true, r.x + 10, 100});
    Touch t = d.touch({true, 5, 100});
    check(t.down && t.x == 0, "one that slides off keeps the edge");
    explore(d, 1);
    check(d.scene() == DUAL, "nothing moves under the finger");
    d.touch({});
    explore(d, 1);
    check(d.scene() == FIELD && d.shown() == TOP, "and then it does");

    // exploring: the player's hands
    constexpr uint32_t ALL = BTN_A | BTN_B | BTN_X | BTN_Y | BTN_L | BTN_R | BTN_START | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT;
    check(d.buttons(ALL) == ALL && d.stick(), "the game gets every button and the stick");
    check(!d.touch({true, 480, 272}).down, "but no touch: the map is hidden");
    d.touch({}), d.buttons(0);
    check(d.buttons(BTN_SELECT) == 0 && d.shown() == BOTTOM, "SELECT: the map, at once, and nothing for the game");
    check(d.buttons(BTN_SELECT) == 0 && d.shown() == BOTTOM, "held: nothing more");
    check(d.buttons(0) == 0 && d.shown() == BOTTOM, "released: nothing more");
    check(d.buttons(ALL) == 0 && !d.stick(), "the hidden hero doesn't move");
    d.buttons(0);
    t = d.touch({true, 480, 272});
    check(t.down && t.x == 160 && t.y == 120, "the map gets the touches");
    d.buttons(BTN_SELECT);
    check(d.shown() == TOP && !d.touch({true, 480, 272}).down, "SELECT under the finger: it lets go");
    d.touch({}), d.buttons(0);
    select(d);
    d.buttons(BTN_A);
    check(d.buttons(BTN_A | BTN_SELECT) == 0 && d.shown() == TOP, "a button held while SELECT brings the game back");
    check(d.buttons(BTN_A) == 0, "isn't pressed in it");
    d.buttons(0);
    check(d.buttons(BTN_A) == BTN_A, "until it is pressed again");
    d.buttons(0);

    // SELECT lasts as long as the scene
    select(d);
    explore(d, 5);
    check(d.shown() == BOTTOM, "the map stays");
    pad = true;
    play(d, 30, 14, 26, 8, 1);
    check(d.shown() == BOTTOM && d.buttons(BTN_A) == BTN_A, "its menu opens on the bottom screen, with the buttons");
    d.buttons(0), select(d);
    check(d.shown() == TOP && d.buttons(ALL) == 0 && !d.touch({true, 480, 272}).down, "SELECT: the top screen, and the hidden menu gets nothing");
    d.buttons(0), d.touch({});
    pad = false;
    explore(d, 1);
    check(d.shown() == TOP, "closing it: exploring, on the top screen");

    // a battle
    play(d, 41, 17, 57, 7, 1); // as counted in the game
    check(d.scene() == BATTLE && d.shown() == BOTTOM, "a battle: the orders open by themselves");
    check(d.buttons(ALL) == ALL && d.stick(), "with every button");
    d.buttons(0), select(d);
    check(d.shown() == TOP && d.buttons(ALL) == (BTN_L | BTN_R | BTN_X) && !d.stick(), "SELECT: the fight, with only what is seen there");
    d.buttons(0);
    play(d, 40, 38, 1, 1, 2);
    play(d, 60, 37, 57, 7, 1);
    check(d.scene() == BATTLE && d.shown() == TOP, "and it stays so after a great blow");
    select(d);
    play(d, 45, 35, 3, 2, 4);
    check(d.scene() == BATTLE && d.shown() == BOTTOM, "an order with little to see but something to touch");
    play(d, 28, 6, 4, 3, 2);
    check(d.scene() == RESULT && d.shown() == TOP && d.buttons(BTN_A) == BTN_A, "what it brought: the top screen, and A goes on");
    d.buttons(0);
    play(d, 41, 17, 57, 7, 1);
    select(d), explore(d, 1);
    check(d.scene() == BATTLE, "a battle isn't left at once");
    explore(d, 1);
    check(d.scene() == FIELD && d.shown() == TOP, "but it is left");
    play(d, 41, 17, 57, 7, 1);
    check(d.shown() == BOTTOM, "the next one starts with the orders again");
    explore(d, 2);

    // a question in front of the map
    window = true;
    explore(d, 0.4);
    check(d.scene() == QUESTION && d.shown() == BOTTOM && d.buttons(BTN_A) == BTN_A, "a question: its answers, by finger or button");
    d.buttons(0), window = false;
    explore(d, 0.4);
    check(d.scene() == FIELD && d.shown() == TOP, "and the street again");

    Director other;
    other.choose("field=map\r\nbattle=top\nhello\n" + std::string("menu=side"));
    explore(other, 1);
    check(other.shown() == TOP, "last version's choices are ignored");
    play(other, 41, 17, 57, 7, 1);
    check(other.shown() == TOP && other.buttons(BTN_A) == 0, "a battle may start with the fight");
    other.buttons(0), select(other);
    check(other.shown() == BOTTOM && other.buttons(BTN_A) == BTN_A, "and SELECT brings the orders");
    std::printf("layout: %d wrong\n", failures);
    return failures != 0;
}

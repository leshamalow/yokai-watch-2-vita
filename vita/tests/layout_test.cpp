// vita/src/layout.cpp, on a PC: the right screen for what the game shows, with the other one's signs over it where there are any;
// SELECT shows the other at once; and nothing the player does reaches what is hidden. Needs nothing else of the port.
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
// what the game gets
struct Touch {
    bool down;
    int x, y;
};
static uint32_t buttons(Director &d, uint32_t held) {
    Input in;
    in.buttons = held, in.circle_x = 100;
    d.act(&in, {});
    return in.buttons;
}
static bool stick(Director &d) {
    Input in;
    in.circle_x = 100;
    d.act(&in, {});
    return in.circle_x > 90; // the lens takes it in its own way
}
static Touch touch(Director &d, Finger f) {
    Input in;
    d.act(&in, f);
    return {in.touching, in.touch_x, in.touch_y};
}
static void select(Director &d) { buttons(d, BTN_SELECT), buttons(d, 0); }

int main() {
    for (int s = 0; s < 2; s++) {
        View v = view_of(Screen(s));
        const Rect &r = v.place;
        check(v.screen == s && r.x >= 0 && r.y == 0 && r.x + r.w <= WIDTH + 0.5f && r.h == HEIGHT, "as high as the console's screen, and on it");
        check(s ? std::abs(r.w / r.h - 4.0f / 3) < 0.01f : r.w == WIDTH, "the bottom one in proportion, the top one all over");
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
    check(d.scene() == LENS && d.shown() == TOP && stick(d) && buttons(d, BTN_A) == BTN_A, "the Yo-kai Lens: the top screen, where it is, with stick and buttons");
    buttons(d, 0), message = true;
    play(d, 12, 8, 6, 1, 0.4);
    check(d.scene() == QUESTION && d.shown() == TOP, "something is hidden here: it is said on the top screen, and the game waits");
    check(buttons(d, BTN_A) == BTN_A, "to be closed by a button");
    buttons(d, 0);
    {
        Input in;
        d.act(&in, {true, 480, 272}, now);
        check(in.buttons == BTN_A && !in.touching, "or a finger, which is one then");
        d.act(&in, {}, now);
    }
    buttons(d, 0), touch(d, {}), message = false;
    play(d, 10, 8, 2, 0, 0.4);
    check(d.scene() == LENS && d.shown() == TOP && stick(d), "then the lens again, at once");
    message = true;
    play(d, 13, 7, 3, 1, 0.4);
    check(d.scene() == QUESTION && d.shown() == TOP, "it got away: the message, on the top screen too");
    message = false;
    play(d, 10, 8, 2, 0, 0.4);
    select(d);
    check(d.shown() == BOTTOM && touch(d, {true, 480, 272}).down && !stick(d), "SELECT in the lens: the watch, by finger");
    touch(d, {}), watch = false;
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
            Touch t = touch(d, {true, r.x + (float(x) + 0.5f) * r.w / 320, r.y + (float(y) + 0.5f) * r.h / 240});
            check(t.down && t.x == x && t.y == y, "a touch lands where it is aimed at");
            touch(d, {});
        }
    check(!touch(d, {true, 5, 100}).down, "a touch beside the picture is nobody's");
    check(!touch(d, {true, 480, 272}).down, "even when it slides onto it");
    touch(d, {});
    touch(d, {true, r.x + 10, 100});
    Touch t = touch(d, {true, 5, 100});
    check(t.down && t.x == 0, "one that slides off keeps the edge");
    explore(d, 1);
    check(d.scene() == DUAL, "nothing moves under the finger");
    touch(d, {});
    explore(d, 1);
    check(d.scene() == FIELD && d.shown() == TOP, "and then it does");

    // exploring: the player's hands
    constexpr uint32_t ALL = BTN_A | BTN_B | BTN_X | BTN_Y | BTN_L | BTN_R | BTN_START | BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT;
    check(buttons(d, ALL) == ALL && stick(d), "the game gets every button and the stick");
    check(!touch(d, {true, 480, 272}).down, "but no touch: the map is hidden");
    touch(d, {}), buttons(d, 0);
    check(buttons(d, BTN_SELECT) == 0 && d.shown() == BOTTOM, "SELECT: the map, at once, and nothing for the game");
    check(buttons(d, BTN_SELECT) == 0 && d.shown() == BOTTOM, "held: nothing more");
    check(buttons(d, 0) == 0 && d.shown() == BOTTOM, "released: nothing more");
    check(buttons(d, ALL) == 0 && !stick(d), "the hidden hero doesn't move");
    buttons(d, 0);
    t = touch(d, {true, 480, 272});
    check(t.down && t.x == 160 && t.y == 120, "the map gets the touches");
    buttons(d, BTN_SELECT);
    check(d.shown() == TOP && !touch(d, {true, 480, 272}).down, "SELECT under the finger: it lets go");
    touch(d, {}), buttons(d, 0);
    select(d);
    buttons(d, BTN_A);
    check(buttons(d, BTN_A | BTN_SELECT) == 0 && d.shown() == TOP, "a button held while SELECT brings the game back");
    check(buttons(d, BTN_A) == 0, "isn't pressed in it");
    buttons(d, 0);
    check(buttons(d, BTN_A) == BTN_A, "until it is pressed again");
    buttons(d, 0);

    // SELECT lasts as long as the scene
    select(d);
    explore(d, 5);
    check(d.shown() == BOTTOM, "the map stays");
    pad = true;
    play(d, 30, 14, 26, 8, 1);
    check(d.shown() == BOTTOM && buttons(d, BTN_A) == BTN_A, "its menu opens on the bottom screen, with the buttons");
    buttons(d, 0), select(d);
    check(d.shown() == TOP && buttons(d, ALL) == 0 && !touch(d, {true, 480, 272}).down, "SELECT: the top screen, and the hidden menu gets nothing");
    buttons(d, 0), touch(d, {});
    pad = false;
    explore(d, 1);
    check(d.shown() == TOP, "closing it: exploring, on the top screen");

    // a battle
    play(d, 41, 17, 57, 7, 1); // as counted in the game
    check(d.scene() == BATTLE && d.shown() == BOTTOM, "a battle: the orders open by themselves");
    check(buttons(d, ALL) == ALL && stick(d), "with every button");
    buttons(d, 0), select(d);
    check(d.shown() == TOP && buttons(d, ALL) == (BTN_L | BTN_R | BTN_X) && !stick(d), "SELECT: the fight, with only what is seen there");
    buttons(d, 0);
    play(d, 40, 38, 1, 1, 2);
    play(d, 60, 37, 57, 7, 1);
    check(d.scene() == BATTLE && d.shown() == TOP, "and it stays so after a great blow");
    select(d);
    play(d, 45, 35, 3, 2, 4);
    check(d.scene() == BATTLE && d.shown() == BOTTOM, "an order with little to see but something to touch");
    play(d, 28, 6, 4, 3, 2);
    check(d.scene() == RESULT && d.shown() == TOP && buttons(d, BTN_A) == BTN_A, "what it brought: the top screen, and A goes on");
    buttons(d, 0), buttons(d, BTN_SELECT), buttons(d, 0);
    check(d.shown() == BOTTOM && buttons(d, BTN_A) == BTN_A, "from the bottom screen too: that is its OK");
    buttons(d, 0), buttons(d, BTN_SELECT), buttons(d, 0);
    buttons(d, 0);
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
    check(d.scene() == QUESTION && d.shown() == TOP && buttons(d, BTN_A) == BTN_A, "a question: over the scene, never the whole bottom screen");
    buttons(d, 0), window = false;
    explore(d, 0.4);
    check(d.scene() == FIELD && d.shown() == TOP, "and the street again");

    // with the signs of the other screen over the top one
    Director h;
    hud::Sight sight;
    sight.map = true, sight.icons = 15;
    auto see = [&](double seconds) {
        for (double end = now + seconds; now < end; now += 1.0 / 60) h.see(sight, now);
    };
    see(0.1), explore(h, 1);
    check(h.shown() == TOP && h.overlay() == hud::EXPLORING && h.view().overlay == hud::EXPLORING, "exploring: map and icons over the street");
    check(buttons(h, ALL) == (ALL & ~(BTN_LEFT | BTN_RIGHT)) && stick(h), "with every button the game has a use for, and the stick");
    buttons(h, 0), buttons(h, BTN_LEFT), buttons(h, 0), buttons(h, BTN_LEFT), buttons(h, 0), see(0.5); // left was one of them
    check(buttons(h, BTN_RIGHT) == BTN_Y, "right is the lens, as SQUARE is"), buttons(h, 0);
    float size = h.view().player.zoom, sizes[3];
    for (float &z : sizes) check(!buttons(h, BTN_LEFT), "left isn't the game's"), buttons(h, 0), see(0.5), z = h.view().player.zoom;
    check(std::fabs(sizes[0] - 2.1f) < 0.02f && std::fabs(sizes[1] - 0.78f) < 0.02f && std::fabs(sizes[2] - size) < 0.02f, "but the map's three sizes, in turn");
    buttons(h, BTN_LEFT), buttons(h, 0), see(0.02);
    check(h.view().player.zoom > size && h.view().player.zoom < 1.9f, "one after the other, not at once");
    buttons(h, BTN_LEFT), buttons(h, 0), buttons(h, BTN_LEFT), buttons(h, 0), see(0.5);
    buttons(h, 0);
    static hud::Arrangement a;
    sight.names = sight.area = true, see(0.1);
    hud::arrange(hud::EXPLORING, sight, h.view().player, &a);
    int opens = 0, touches = 0;
    for (int i = 0; i < a.spot_count; i++) {
        const hud::Spot &p = a.spots[i];
        Finger f = {true, p.place.x + p.place.w / 2, p.place.y + p.place.h / 2};
        t = touch(h, f);
        if (p.zoom) opens++, check(!t.down && h.shown() == TOP, "a finger on the map isn't the game's"), touch(h, {}), see(0.5), check(h.view().player.zoom > 2, "it has the map larger");
        else {
            touches++;
            check(t.down && std::abs(t.x - (p.touches.x + p.touches.w / 2)) <= 1 && std::abs(t.y - (p.touches.y + p.touches.h / 2)) <= 1, "each icon is touched where the game has it");
            t = touch(h, {true, 470, 200});
            check(t.down && t.x >= int(p.touches.x) && t.x < p.touches.x + p.touches.w, "a finger that slides off stays with it");
            touch(h, {});
        }
    }
    check(opens == 1 && touches == 8, "the map, its two switches, L, R and four icons");
    buttons(h, BTN_LEFT), buttons(h, 0), buttons(h, BTN_LEFT), buttons(h, 0), see(0.5);
    sight.area_open = true, map = true, play(h, 2, 0, 15, 2, 0.6), map = false, see(0.1);
    check(h.scene() == FIELD && h.shown() == TOP, "the whole area's map comes up on the top screen, without a glimpse of the bottom one");
    t = touch(h, {true, 480, 140});
    check(t.down && t.x > 140 && t.x < 180, "a finger slides it"), touch(h, {});
    check(buttons(h, BTN_B) == BTN_B, "and CROSS closes it"), buttons(h, 0), sight.area_open = false, explore(h, 0.5), see(0.3);
    check(!touch(h, {true, 480, 272}).down, "the middle is no place for a finger");
    touch(h, {});
    select(h);
    check(h.shown() == BOTTOM && h.overlay() == hud::NONE && !stick(h), "SELECT: the whole map, and the hero stays");
    select(h);

    see(0.2);
    check(h.view().strength == 1, "the signs are all there");
    sight.shaded = true, see(0.05);
    check(h.view().strength == 0, "not with a shade over the map");
    sight.shaded = false, see(0.08);
    check(h.view().strength > 0.2f && h.view().strength < 0.8f, "then they come back"), see(0.2);
    check(h.view().strength == 1, "for good");
    sight.talking = true, see(0.05);
    check(h.shown() == TOP && h.overlay() == hud::NONE && buttons(h, BTN_A) == BTN_A, "someone talks: nothing over it, and A goes on");
    buttons(h, 0), sight.talking = false, see(0.2);
    check(h.overlay() == hud::NONE, "nor between two lines");
    see(0.4);
    check(h.overlay() == hud::EXPLORING, "then the signs again");

    // Blasters
    frontend::Input deed;
    deed.buttons = BTN_X;
    check(h.opens(deed) && !h.view().player.raised, "X opens the Yo-kai Pad in the street, where the map is in the corner");
    sight.life = true, see(0.05);
    check(h.view().player.raised && h.overlay() == hud::EXPLORING && !h.opens(deed), "with the player's own gauge the map is above it, and X opens nothing");
    sight.life = false, see(1);
    check(h.view().player.raised, "also while that is hidden for a moment"), see(1.2);
    check(!h.view().player.raised && h.opens(deed), "and then the street is as it was");

    // a machine to turn, as after a mission that has been won: 3D above and something to touch below, like a battle, but no orders ever come
    {
        Director m;
        hud::Sight machine;
        auto turn = [&](double seconds) { // both, as the game draws them
            for (double stop = now + seconds; now < stop; now += 1.0 / 60) m.follow(scene(60, 37, 57, 7), now), m.see(machine, now);
        };
        explore(m, 1), machine.busy = true, turn(0.25);
        check(m.scene() == BATTLE && m.overlay() != hud::PANEL, "what has just come is looked at first");
        turn(0.15);
        check(m.shown() == TOP && m.overlay() == hud::PANEL && m.waited() < 0.2, "then it is there, without waiting for orders");
        machine.busy = false, turn(0.05);
        check(m.overlay() == hud::NONE, "and goes with it");
        // before it, what the mission brought: with much in 3D above it looks like a battle, with little like what one brought. All of it is in the same place
        Director end;
        hud::Sight sum;
        sum.busy = sum.ask.there = true, sum.ask.window = {0, 45, 320, 76}, sum.ask.content = {189, 91, 30, 30}, sum.ask.beside = {24, 127, 274, 52};
        auto count = [&](int top, int top3d, int bottom, double seconds) {
            bool all = true;
            for (double stop = now + seconds; now < stop; now += 1.0 / 60) end.follow(scene(top, top3d, bottom, 3), now), end.see(sum, now), all &= end.overlay() == hud::PANEL;
            return all;
        };
        explore(end, 1), count(36, 16, 7, 0.2);
        check(end.scene() == BATTLE && count(36, 16, 7, 1), "what a mission brought is in the panel, whole, from the start");
        check(count(33, 12, 7, 1.8) && end.scene() == RESULT, "and stays there, whatever else it looks like");
        const hud::Ask all = sum.ask;
        sum.ask = {}, check(count(33, 12, 8, 0.3), "also while a shade comes over it");
        sum.ask.there = true, sum.ask.window = {0, 80, 320, 80}, check(count(33, 12, 9, 0.5), "with a message on that");
        sum.ask = all, check(count(60, 37, 8, 1) && end.scene() == BATTLE, "up to the machine");
        check(touch(end, {true, 238, 300}).down, "where a finger is the game's"), touch(end, {});
        sum.ask.count = 2, count(60, 37, 8, 0.1), check(end.overlay() == hud::ASKING, "but a question is asked as ever"), sum.ask.count = 0;
        explore(end, 1), check(end.overlay() != hud::PANEL, "nothing of it is left in the street");
        // what a battle brought may look so for a moment
        Director won;
        explore(won, 1), machine.busy = machine.results = true;
        for (double stop = now + 0.27; now < stop; now += 1.0 / 60) won.follow(scene(60, 37, 57, 7), now), check((won.see(machine, now), won.overlay() != hud::PANEL), "never for the results");
        // and a battle that has had its orders waits as before
        Director b;
        machine = {}, machine.orders = true, machine.bars = 7;
        auto fight = [&](double seconds) {
            for (double stop = now + seconds; now < stop; now += 1.0 / 60) b.follow(scene(60, 37, 57, 7), now), b.see(machine, now);
        };
        explore(b, 1), fight(1), check(b.overlay() == hud::FIGHTING, "a battle has its orders from the start");
        machine.orders = false, machine.busy = true, fight(2);
        check(b.overlay() == hud::FIGHTING, "when they go, something may be on its way"), fight(0.7), check(b.overlay() == hud::PANEL, "until it is clear that it stays");
    }

    play(h, 60, 37, 57, 7, 1);
    check(h.scene() == BATTLE && h.shown() == TOP, "a battle without its orders yet: the fight");
    sight = {}, see(2.8);
    check(h.shown() == TOP && h.overlay() == hud::NONE && buttons(h, BTN_A) == BTN_A && stick(h), "if they don't come, the fight all the same, with every button"), buttons(h, 0);
    sight.busy = true, see(0.1);
    check(h.shown() == TOP && h.overlay() == hud::PANEL, "and what else there is on the bottom screen in a window over it"), sight.busy = false;
    sight = {}, sight.orders = true, sight.bars = 7, see(0.3);
    check(h.shown() == TOP && h.overlay() == hud::FIGHTING && buttons(h, ALL) == (BTN_B | BTN_X | BTN_Y | BTN_L | BTN_R | BTN_START) && !stick(h), "with them: the fight, orders at its side. What picks and gives them isn't the game's");
    buttons(h, 0);
    hud::arrange(hud::FIGHTING, sight, h.view().player, &a);
    uint32_t keys = 0;
    touches = 0;
    for (int i = 0; i < a.spot_count; i++) {
        const hud::Spot &p = a.spots[i];
        Input in;
        h.act(&in, {true, p.place.x + p.place.w / 2, p.place.y + p.place.h / 2});
        keys |= in.buttons, touches += in.touching;
        check(in.touching == !p.button && in.buttons == p.button, "a finger on a sign does what it says");
        h.act(&in, {});
    }
    check(keys == (BTN_L | BTN_R | BTN_X | BTN_START) && touches == 10, "six faces, four orders, and four buttons");
    // up and down pick an order, CIRCLE gives it: a touch where the game has it
    auto give = [&](uint32_t held, int stick_up = 0) {
        Input in;
        in.buttons = held, in.circle_y = int16_t(stick_up);
        h.act(&in, {}, now += 0.02);
        return in;
    };
    constexpr float AT[4][2] = {{38, 14}, {284, 16}, {40, 219}, {278, 219}};
    give(0), give(BTN_A), give(0);
    for (int first = h.view().player.pick, i = 0; i < 5; i++) {
        int pick = h.view().player.pick;
        check(pick == (first + i) % 4, "down goes through the four orders and round");
        now += 1, give(0);
        Input in = give(BTN_A);
        check(in.touching && !in.buttons && std::abs(in.touch_x - AT[pick][0]) <= 1 && std::abs(in.touch_y - AT[pick][1]) <= 1, "CIRCLE touches the one picked");
        now += 1, check(!give(BTN_A).touching, "once"), give(0);
        i % 2 ? give(BTN_DOWN) : give(0, -140), check(h.view().player.pick == (pick + 1) % 4, "by the cross or the stick"), give(0);
    }
    for (int i = 0, pick = h.view().player.pick; i < 10; i++) give(0, 140), check(h.view().player.pick == (pick + 3) % 4, "the stick held picks only one");
    give(0), give(BTN_UP), give(0);

    sight.ready = true, see(0.1);
    while (h.view().player.pick != hud::SOULTIMATE) give(BTN_DOWN), give(0);
    check(give(BTN_A).buttons == BTN_A && !give(BTN_A).touching, "FIGHT! is CIRCLE itself"), give(0);
    give(BTN_DOWN), give(0), check(give(BTN_A).touching, "but not when another is picked"), give(0), now += 1, give(0), give(BTN_UP), give(0);
    sight.ready = false, see(0.1);

    // SQUARE is the watch's Zero Button, touched where the game has it
    auto square = [&](uint32_t held, double seconds) {
        Input in;
        in.buttons = held;
        h.act(&in, {}, now += seconds);
        return in;
    };
    check(!square(BTN_Y, 0.02).touching, "before the watch has a Zero Button SQUARE does nothing"), square(0, 0.02);
    sight.zero = true, see(0.1);
    Input zero = square(BTN_Y | BTN_L, 0.02);
    check(zero.touching && zero.touch_x == 160 && zero.touch_y == 120 && zero.buttons == BTN_L, "SQUARE touches it, and L turns the wheel all the same");
    check(square(0, 0.05).touching, "for long enough, however short the press");
    check(!square(0, 0.1).touching, "and no longer");
    check(square(BTN_Y, 0.02).touching && !square(BTN_Y, 0.2).touching && !square(BTN_Y, 0.02).touching, "held down, it is one press"), square(0, 0.02);
    square(BTN_Y, 0.02), sight.orders = false, sight.task = true, see(0.4);
    check(!square(0, 0.01).touching && !square(BTN_Y, 0.02).touching, "nothing is touched once an order has the bottom screen"), square(0, 0.02);
    sight.orders = true, sight.task = false, see(0.2);

    // whom an order is for, and the games for the finger: at the side over the fight, all buttons the game's again
    sight.orders = false, sight.choosing = true, sight.task = sight.begun = true, see(0.2);
    check(h.shown() == TOP && h.overlay() == hud::TOUCHING && buttons(h, ALL) == ALL && stick(h), "whom it is for: the wheel at the side of the fight"), buttons(h, 0);
    hud::arrange(hud::TOUCHING, sight, h.view().player, &a);
    const hud::Spot wheel = a.spots[a.spot_count - 1];
    float cx = wheel.place.x + wheel.place.w / 2, cy = wheel.place.y + wheel.place.h / 2, times = wheel.place.w / wheel.touches.w;
    t = touch(h, {true, cx, cy - 86 * times});
    check(t.down && std::abs(t.x - 160) <= 1 && std::abs(t.y - 34) <= 1, "a finger on a face touches it"), touch(h, {});
    sight.choosing = false, sight.charging = true, see(0.2);
    hud::arrange(hud::TOUCHING, sight, h.view().player, &a);
    const hud::Spot game = a.spots[a.spot_count - 1];
    times = game.place.w / game.touches.w;
    bool follows = true;
    for (int i = 0; i <= 72; i++) { // round and round, as one of the games asks
        float angle = float(i) * 0.2618f, dx = 90 * std::sin(angle), dy = -90 * std::cos(angle);
        t = touch(h, {true, cx + dx * times, cy + dy * times});
        follows &= t.down && std::fabs(float(t.x) - 160 - dx) <= 1.5f && std::fabs(float(t.y) - 120 - dy) <= 1.5f;
    }
    check(follows, "a finger that goes round does so on the game's screen"), touch(h, {});
    sight.charging = sight.begun = sight.task = false, sight.orders = true, see(0.2);
    check(h.overlay() == hud::FIGHTING, "then the orders again");

    { // walking into an enemy: the stick is still held down as the battle begins, and may go on so until FIGHT! is there
        Director w;
        hud::Sight s;
        s.map = true;
        auto go = [&](double seconds, int stick_up, uint32_t held = 0) {
            Input in;
            for (double end = now + seconds; now < end; now += 1.0 / 60) w.see(s, now), in = {}, in.circle_y = int16_t(stick_up), in.buttons = held, w.act(&in, {}, now);
            return in;
        };
        go(0.1, -150), explore(w, 1), go(0.1, -150);
        play(w, 41, 17, 57, 7, 1), s = {}, s.orders = true, go(0.5, -150);
        s.message = true, go(0.5, -150);
        check(w.scene() == BATTLE && w.view().player.pick == hud::SOULTIMATE, "a stick that has been held since before picks nothing");
        s.bars = 7, go(0.3, 0), go(0.1, -150), check(w.view().player.pick == hud::TARGET, "let go and pushed again it does"), go(0.1, 0);
        s.bars = 0, s.ready = true, go(0.1, 0);
        check(w.view().player.pick == hud::SOULTIMATE && go(0.05, 0, BTN_A).buttons == BTN_A, "but once FIGHT! comes it is what CIRCLE is for"), go(0.1, 0);
    }
    // what follows an order is shown at once, known or not; the same without one is given time to turn into something else
    {
        const hud::Sight orders = sight;
        const double PICTURE = 1.0 / 30;
        auto pictures = [&](hud::Overlay until) { // how many until that is shown
            int n = 0;
            while (h.overlay() != until && n < 99) see(PICTURE), n++;
            return n;
        };
        for (int order : {int(hud::PURIFY), int(hud::SOULTIMATE), int(hud::ITEM)}) {
            sight = orders, see(0.3);
            hud::arrange(hud::FIGHTING, sight, h.view().player, &a);
            for (int i = 0; i < a.spot_count; i++)
                if (a.spots[i].order == order) {
                    Input in;
                    h.act(&in, {true, a.spots[i].place.x + 60, a.spots[i].place.y + 20}, now += 0.02), in = {}, h.act(&in, {}, now += 0.02);
                }
            see(0.6), check(h.overlay() == hud::FIGHTING, "until the game does something the orders stay");
            sight.orders = false, sight.choosing = sight.task = sight.begun = sight.busy = true;
            check(pictures(hud::TOUCHING) <= 2, "whom it is for, within two pictures"), see(1);
            sight.choosing = sight.begun = false; // a game nobody has seen yet, all over the wheel
            hud::arrange(h.overlay(), sight, h.view().player, &a);
            check(h.overlay() == hud::TOUCHING && a.piece_count > 4 && a.spot_count == 2, "it is there from its first picture on, in the round"), check(pictures(hud::PANEL) <= 2, "and whole after two"), see(2);
            sight = orders, check(pictures(hud::FIGHTING) <= 2, "then the orders again");
        }
        sight.orders = false, sight.task = sight.busy = true, check(pictures(hud::PANEL) >= 9, "nobody has given an order: what comes there may be gone again at once");
        sight = orders, see(0.3);
        sight.orders = false, sight.task = sight.busy = true, sight.cover = 42, see(0.55), check(h.view().overlay == hud::FIGHTING, "a frame before one aims: no panel for a moment");
        sight.task = sight.busy = false, sight.aiming = true, see(0.15), check(h.view().overlay == hud::AIMING, "then the ring");
        sight = orders, see(0.3);
        sight.orders = false, sight.task = sight.busy = true, sight.cover = 42, see(0.9), check(h.view().overlay == hud::PANEL, "unless it stays");
        sight = orders, see(0.3);
    }
    // a large one's gauge along the left edge: the orders go to the right, and stay there until the battle is over
    check(!h.view().player.right, "the orders are on the left");
    sight.boss = true, see(0.05), check(!h.view().player.right, "for one picture nothing moves"), see(0.3);
    check(h.view().player.right, "but for the gauge of a large one they make way");
    hud::arrange(hud::FIGHTING, sight, h.view().player, &a);
    for (int i = 0; i < a.spot_count; i++)
        if (a.spots[i].order == hud::PURIFY) t = touch(h, {true, a.spots[i].place.x + 60, a.spots[i].place.y + 20}), check(a.spots[i].place.x > 780 && t.down && t.x < 60 && t.y > 210, "a finger finds them there"), touch(h, {});
    sight.boss = false, see(2), check(h.view().player.right, "also while the gauge is hidden"), sight.boss = false;

    sight.orders = false, see(0.8);
    check(h.shown() == TOP, "what comes between two of them changes nothing");
    sight.task = sight.busy = true, see(0.4);
    check(h.shown() == TOP && h.overlay() == hud::PANEL && buttons(h, ALL) == ALL && stick(h), "an order that takes the whole bottom screen: all of it in a window over the fight, with every button");
    buttons(h, 0), hud::arrange(hud::PANEL, sight, h.view().player, &a);
    for (float x : {10.0f, 160.0f, 310.0f})
        for (float y : {10.0f, 120.0f, 230.0f}) {
            const compose::Box &p = a.spots[0].place;
            t = touch(h, {true, p.x + x * p.w / 320, p.y + y * p.h / 240});
            check(t.down && std::fabs(float(t.x) - x) <= 1 && std::fabs(float(t.y) - y) <= 1, "a finger touches what it is on"), touch(h, {});
        }
    check(!touch(h, {true, 900, 500}).down, "and nothing beside it"), touch(h, {});
    sight.orders = true, sight.task = sight.busy = false, see(0.2);
    check(h.shown() == TOP, "and once it is given, the fight again");
    sight.orders = false, sight.task = sight.begun = true, see(0.4);
    check(h.shown() == TOP, "an order that has only just begun may be aiming");
    sight.bare = true, see(0.45), check(h.shown() == TOP, "all the more without the four orders around it"), sight.bare = false;
    sight.task = sight.begun = false, sight.aiming = true, see(0.2);
    check(h.shown() == TOP && h.overlay() == hud::AIMING && stick(h) && buttons(h, BTN_A) == BTN_A, "aiming at an enemy: where it is, with stick and button");
    buttons(h, 0);
    t = touch(h, {true, 700, 200});
    check(t.down && t.x == 160 && t.y == 120, "a finger anywhere doesn't make it jump");
    t = touch(h, {true, 760, 200});
    check(t.down && std::abs(t.x - 176) <= 1 && t.y == 120, "and takes it along"), touch(h, {});
    hud::arrange(hud::AIMING, sight, h.view().player, &a);
    check(a.spot_count == 2 && touch(h, {true, a.spots[0].place.x + 40, a.spots[0].place.y + 20}).x < 74, "but for its two buttons"), touch(h, {});
    sight.aiming = false, sight.poking = true, play(h, 60, 37, 8, 3, 0.2), see(1);
    check(h.shown() == TOP && h.overlay() == hud::AIMING && stick(h), "aiming a poke is the same"), hud::arrange(hud::AIMING, sight, h.view().player, &a);
    check(a.spot_count == 1, "with one button");
    play(h, 60, 37, 9, 3, 0.2), see(3);
    check(h.shown() == TOP && h.overlay() == hud::NONE, "but what has more to it isn't");
    sight.busy = true, see(0.1), check(h.overlay() == hud::PANEL, "it has the window"), sight.poking = sight.busy = false;
    sight.orders = true, sight.aiming = false, see(0.2);
    select(h);
    check(h.shown() == BOTTOM, "SELECT: the whole wheel");
    sight.orders = false, sight.task = true, see(0.4), sight.orders = true, sight.task = false, see(0.2);
    check(h.shown() == BOTTOM, "for as long as the battle lasts");
    select(h), sight.orders = false, sight.busy = true, see(2.7);
    check(h.shown() == TOP && h.overlay() == hud::PANEL, "the fight chosen before an order doesn't hide it"), sight.busy = false;

    // the Yo-kai Lens: the stick starts and stops softly, a finger anywhere on the picture takes the lens along
    Director l;
    for (map = false, watch = true; l.scene() != LENS && now < 1e6;) play(l, 40, 38, 2, 1, 0.1);
    watch = false;
    check(l.shown() == TOP && l.overlay() == hud::NONE, "the lens is on the top screen, alone");
    {
        hud::Sight back;
        back.lens_back = true, l.see(back, now += 0.1);
        check(l.overlay() == hud::LENS_OPEN && touch(l, {true, 50, 515}).y > 208, "with the way back in the lower corner"), touch(l, {});
    }
    double at = 100;
    auto lens = [&](int x, int y, Finger f) {
        Input in;
        in.circle_x = int16_t(x), in.circle_y = int16_t(y);
        l.act(&in, f, at += 1.0 / 60);
        return in;
    };
    lens(0, 0, {});
    int first = lens(156, 0, {}).circle_x, last = first;
    bool rises = true;
    for (int i = 0; i < 30; i++) {
        int x = lens(156, 0, {}).circle_x;
        rises &= x >= last, last = x;
    }
    check(first > 43 && first < 90 && rises && last > 148 && last <= 156, "pushed all the way: slow at first, then as fast as the game goes");
    for (int i = 0; i < 30; i++) last = lens(70, 0, {}).circle_x;
    check(last > 45 && last < 100, "pushed a little: slowly, but it moves");
    for (int i = 0; i < 30; i++) lens(110, 110, {});
    Input aslant = lens(110, 110, {});
    check(std::abs(aslant.circle_x - aslant.circle_y) <= 1 && aslant.circle_x > 100, "aslant: as fast, in the same direction");
    for (int i = 0; i < 12; i++) aslant = lens(0, 0, {});
    check(!aslant.circle_x && !aslant.circle_y, "let go: it stops in a fifth of a second");
    Input in = lens(0, 0, {true, 700, 100});
    check(in.touching && in.touch_x == 160 && in.touch_y == 120, "a finger comes down: the lens doesn't jump");
    int before = 160;
    bool steady = true;
    for (int i = 1; i <= 60; i++) in = lens(0, 0, {true, 700 - 4.0f * float(i), 100 + 2.0f * float(i)}), steady &= in.touch_x <= before && before - in.touch_x <= 3, before = in.touch_x;
    for (int i = 0; i < 20; i++) in = lens(0, 0, {true, 460, 220});
    check(steady && std::abs((160 - in.touch_x) * 1.556f * WIDTH / 400 - 240) < 5 && std::abs((in.touch_y - 120) * 1.556f * HEIGHT / 240 - 120) < 5, "the lens goes as far as the finger does");
    bool still = true;
    for (int i = 0; i < 40; i++) still &= lens(0, 0, {true, 460 + (i % 2 ? 0.8f : -0.8f), 220}).touch_x == in.touch_x;
    check(still, "a finger that rests leaves it still");
    check(!lens(0, 0, {}).touching, "lifted");
    in = lens(0, 0, {true, 300, 500});
    check(in.touch_x == 160 && in.touch_y == 120, "and down elsewhere: from where the lens is");
    lens(0, 0, {}), select(l);
    check(l.shown() == BOTTOM && !stick(l) && touch(l, {true, 480, 272}).x == 160, "SELECT: the bottom screen, touched as it is");

    Director off;
    off.choose("hud=off"), off.see(sight, now), explore(off, 1);
    check(off.shown() == TOP && off.overlay() == hud::NONE, "hud=off: whole screens only");

    // menus: both screens side by side
    {
        Director m;
        hud::Sight menu;
        menu.map = true;
        auto shows = [&](int top, int top3d, int bottom, double seconds) {
            for (double end = now + seconds; now < end; now += 1.0 / 60) m.see(menu, now), m.follow(scene(top, top3d, bottom, 8), now);
        };
        map = true, shows(40, 38, 13, 1), map = false;
        check(m.scene() == FIELD, "exploring, before the Yo-kai Pad is opened");
        menu = {}, menu.menu = hud::SHEET, menu.leads = 2, menu.slots = 11, menu.band = menu.header_right = menu.spare = menu.results = true; // six friends above: the same cards as after a battle
        shows(20, 14, 24, 0.3);
        check(m.scene() == MENU && m.shown() == BOTTOM && m.overlay() == hud::SHEET && m.view().strength == 1, "the Yo-kai Pad: a menu whatever its colors, not what a battle brought");
        shows(20, 14, 24, 1), check(m.scene() == MENU, "and it stays one");
        for (uint32_t b : {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_L, BTN_R, BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_START}) check(buttons(m, b) == b, "every button is the game's there"), buttons(m, 0);
        check(stick(m), "and the stick");
        // the bar below: the way back, the action, the choice; what is between them does nothing
        struct {
            float x, y;
            int to_x, to_y;
        } places[] = {{84, 515, 40, 224}, {406, 515, 120, 224}, {876, 515, 280, 224}};
        for (auto &p : places) {
            Touch got = touch(m, {true, p.x, p.y});
            check(got.down && std::abs(got.x - p.to_x) < 5 && std::abs(got.y - p.to_y) < 5, "a finger on each button below, wherever it has gone");
            touch(m, {});
        }
        check(!touch(m, {true, 640, 520}).down, "nothing between them"), touch(m, {});
        check(!touch(m, {true, 240, 230}).down, "nor on the left, which is only to look at"), touch(m, {});
        Touch icon = touch(m, {true, 488 + 58 * 1.45f, 86 + 70 * 1.45f});
        check(icon.down && std::abs(icon.x - 58) <= 1 && std::abs(icon.y - 70) <= 1, "the first icon, on the right");
        Touch far_ = touch(m, {true, 20, 86 + 70 * 1.45f});
        check(far_.down && far_.x == 0 && std::abs(far_.y - 70) <= 1, "a finger that draws a list along may leave it"), touch(m, {});
        select(m), check(m.shown() == TOP && m.overlay() == hud::NONE && m.scene() == MENU, "SELECT: the top screen, whole");
        select(m), check(m.shown() == BOTTOM && m.overlay() == hud::SHEET, "and back to both");
        menu.shade = true, menu.window = {6, 70, 308, 108}, shows(20, 14, 30, 0.1);
        check(!touch(m, {true, 84, 515}).down, "under a question the buttons are in the shade"), touch(m, {});
        Touch answer = touch(m, {true, 488 + 100 * 1.45f, 86 + 146 * 1.45f});
        check(answer.down && std::abs(answer.x - 100) <= 1 && std::abs(answer.y - 146) <= 1, "and its answers are where they are seen"), touch(m, {});
        menu = {}, menu.menu = hud::TITLE, menu.leads = 1, menu.logo = true, shows(5, 0, 6, 0.5);
        Touch go_on = touch(m, {true, 752, 60 + (113 - 28) * 1.82f});
        check(m.overlay() == hud::TITLE && go_on.down && std::abs(go_on.x - 160) <= 1 && std::abs(go_on.y - 113) <= 1, "the title's second button"), touch(m, {});
        menu = {}, menu.map = true, map = true, shows(40, 38, 13, 1), map = false;
        check(m.scene() == FIELD && m.overlay() == hud::EXPLORING, "closed: exploring again");
        Director plain;
        plain.choose("hud=off"), menu = {}, menu.menu = hud::SHEET;
        for (int i = 0; i < 60; i++) plain.see(menu, now += 1.0 / 60), plain.follow(scene(20, 14, 24, 8), now);
        check(plain.shown() == BOTTOM && plain.overlay() == hud::NONE, "hud=off: the bottom screen whole there too");
    }

    Director other;
    other.choose("field=map\r\nbattle=top\nhello\n" + std::string("menu=side"));
    explore(other, 1);
    check(other.shown() == TOP, "older versions' choices are ignored");
    Director whole;
    whole.choose("battle=bottom\norders=right");
    sight.orders = true;
    for (int i = 0; i < 30; i++) whole.see(sight, now += 1.0 / 60);
    play(whole, 41, 17, 57, 7, 1);
    check(whole.shown() == BOTTOM && buttons(whole, BTN_A) == BTN_A, "a battle may stay on the bottom screen");
    { // a question there: over the scene at once, whatever kind of scene it is taken for, with all of the pad and a finger on its answers
        Director q;
        hud::Sight asks;
        asks.map = true, asks.icons = 15;
        auto look = [&](double seconds) {
            for (double end = now + seconds; now < end; now += 1.0 / 60) q.see(asks, now);
        };
        look(0.1), explore(q, 1), asks.shaded = asks.ask.there = true, asks.ask.window = {0, 38, 320, 148}, asks.ask.content = {78, 50, 164, 127}, asks.ask.count = 3;
        for (int i = 0; i < 3; i++) asks.ask.answers[i] = {78, 50 + 43.0f * float(i), 164, 41};
        look(0.05);
        check(q.shown() == TOP && q.overlay() == hud::ASKING, "a question goes over the street");
        check(buttons(q, ALL) == ALL && stick(q), "with every button, left and right too, and the stick"), buttons(q, 0);
        static hud::Arrangement over;
        hud::arrange(hud::ASKING, asks, q.view().player, &over);
        for (int i = 0; i < over.spot_count; i++) {
            const compose::Box &p = over.spots[i].place;
            Touch on = touch(q, {true, p.x + p.w / 2, p.y + p.h / 2});
            check(on.down && std::abs(on.x - 160) <= 1 && std::abs(on.y - (70 + 43 * i)) <= 1, "a finger ends in the middle of that answer"), touch(q, {});
        }
        check(over.spot_count == 3, "three of them");
        window = true, explore(q, 0.5), window = false;
        check(q.scene() == QUESTION && q.shown() == TOP && q.overlay() == hud::ASKING, "and stays there once the scene is a question");
        asks.shaded = false, asks.ask = {}, look(0.05), explore(q, 0.5);
        check(q.shown() == TOP && q.overlay() == hud::EXPLORING, "then the street again");
        play(q, 41, 17, 57, 7, 1), asks.ask.there = true, asks.ask.count = 2, asks.task = asks.busy = true, look(1);
        check(q.scene() == BATTLE && q.shown() == TOP && q.overlay() == hud::ASKING, "in a battle too");
        asks.ask.count = 0, asks.ask.dialog = true, look(0.5);
        check(q.shown() == TOP && q.overlay() == hud::ASKING, "and whether the player is sure"), asks.ask.dialog = false, look(0.5);
        check(q.shown() == TOP && q.overlay() == hud::PANEL, "but what a battle has without answers is in the window");
        select(q), check(q.shown() == BOTTOM, "SELECT is still the player's");
        Director flat;
        hud::Sight drawn;
        auto look_flat = [&](double seconds) {
            for (double end = now + seconds; now < end; now += 1.0 / 60) flat.see(drawn, now);
        };
        look_flat(0.1), play(flat, 8, 0, 30, 7, 1);
        check(flat.scene() == DUAL && flat.shown() == BOTTOM, "two flat pictures");
        drawn.ask = asks.ask, drawn.ask.there = true, drawn.ask.count = 2, look_flat(0.1);
        check(flat.shown() == TOP && flat.overlay() == hud::ASKING && buttons(flat, BTN_A) == BTN_A, "a question over them, too");
    }
    { // what isn't shown yet
        Waiting w;
        View street = view_of(TOP), menu = view_of(BOTTOM);
        street.overlay = hud::EXPLORING, menu.overlay = hud::SHEET;
        hud::Sight there, parts;
        there.scenery = true, parts.composed = parts.layer = true, parts.leads = 2;
        const bool plain[2] = {}, signs[2] = {false, true}, over[2] = {true, true};
        int one, two, above[2]; // two pictures of the menu's left half: only which one it is counts
        check(!w.wait(street, there, signs, &one, &above[0], 1), "the street, with the map as signs");
        check(w.wait(menu, parts, plain, &one, &above[0], 2) && w.wait(menu, parts, over, &one, &above[0], 2.1), "a menu isn't shown with what is left of another one");
        check(!w.wait(menu, parts, over, &two, &above[0], 2.2), "but as soon as it is there");
        for (int i = 0; i < 6; i++) check(!w.wait(menu, parts, over, i % 2 ? &two : &one, &above[0], 2.23 + i * 0.03), "and each picture after that");
        hud::Sight dark;
        dark.nothing = true;
        View bare = view_of(TOP);
        check(w.wait(bare, dark, plain, &two, &above[0], 3) && w.wait(bare, dark, plain, &two, &above[0], 4.4), "it stays while there is nothing else");
        check(w.wait(bare, there, plain, &two, &above[0], 4.44), "until there is, and its picture");
        check(!w.wait(bare, there, plain, &two, &above[1], 4.45), "has come");
        check(!w.wait(bare, dark, plain, &two, &above[1], 5), "black between two streets is the game's");
        w.wait(menu, parts, over, &two, &above[1], 5.9), check(!w.wait(menu, parts, over, &one, &above[1], 6) && w.wait(bare, dark, plain, &one, &above[1], 7) && !w.wait(bare, dark, plain, &one, &above[1], 8.6), "and not for longer than a moment");
        View lower = view_of(BOTTOM);
        w = {}, parts.menu = hud::SHEET;
        w.wait(menu, parts, over, &two, &above[1], 8.6), w.wait(menu, parts, over, &one, &above[1], 8.65);
        parts.layer = false, check(!w.wait(lower, parts, plain, &one, &above[1], 8.66), "SELECT: its lower screen, at once"), parts.layer = true;
        w = {};
        w.wait(menu, parts, over, &two, &above[1], 8.6), w.wait(menu, parts, over, &one, &above[1], 8.65);
        check(w.wait(lower, there, plain, &one, &above[0], 8.67) && w.wait(lower, there, plain, &one, &above[0], 9.5) && !w.wait(lower, there, plain, &one, &above[0], 10.3), "from one page to the next, not a whole screen between");
        w = {};
        w.wait(menu, parts, over, &two, &above[1], 8.7), w.wait(menu, parts, over, &one, &above[1], 8.75);
        check(w.wait(bare, parts, plain, &one, &above[1], 8.8) && !w.wait(bare, parts, plain, &one, &above[0], 8.85), "SELECT: the menu's upper screen, as soon as it is there");
        w = {};
        check(w.wait(menu, dark, plain, &one, &above[1], 9) && !w.wait(menu, dark, plain, &one, &above[1], 9.5), "nor is a menu waited for in vain");
    }
    std::printf("layout: %d wrong\n", failures);
    return failures != 0;
}

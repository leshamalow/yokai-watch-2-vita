// The choice of the clocks (power.h), against a console that is made up: so many milliseconds a picture for its processors at full speed.
// Run by run_layout_test.bat.
#include "power.h"

#include <algorithm>
#include <cstdio>

using namespace power;
static int wrong = 0;
#define CHECK(x) ((x) ? void() : void((std::printf("wrong, line %d: %s\n", __LINE__, #x), wrong++)))

struct Seen {
    int changes = 0;
    float slow = 0, arm = 0, gpu = 0; // seconds under 28 pictures a second; the clocks on average
};
// what a picture takes at 444 and 222 MHz: the busiest thread, and the GPU
static Seen play(Governor &g, float cpu, float gpu, Mode mode, double &now, double seconds) {
    Seen seen;
    const double from = now;
    for (; now < from + seconds; now += 0.5) {
        const Clocks c = g.now();
        const float a = cpu * 444 / float(c.arm), b = gpu * 222 / float(c.gpu), frame = std::max({1000 / 30.0f, a * 1.15f /* it isn't all evenly spread */, b});
        const Load l{a / frame, b / frame, 1000 / frame};
        if (l.pictures < 28) seen.slow += 0.5f;
        seen.arm += float(c.arm) * 0.5f / float(seconds), seen.gpu += float(c.gpu) * 0.5f / float(seconds);
        seen.changes += g.measure(l, mode, now);
    }
    return seen;
}

int main() {
    double now = 0;
    { // the loads of the console's log, 30 December, 0:37: menus, a shop, a street
        Governor g;
        CHECK((g.now() == Clocks{444, 222, 222, 166}));
        Seen menu = play(g, 8.7f, 11.8f, STILL, now, 60);
        CHECK((g.now() == Clocks{222, 111, 166, 111}) && menu.slow == 0 && menu.changes == 1);
        CHECK(g.boost(now, 2) && g.now().arm == 444 && g.now().gpu == 222 && !g.boost(now, 2));
        Seen again = play(g, 8.7f, 11.8f, STILL, now, 60);
        CHECK(again.changes == 1 && again.arm < 240);
        Seen shop = play(g, 11, 14, PLAY, now, 60);
        CHECK(shop.slow == 0 && g.now().arm == 333 && g.now().gpu == 166);
        Seen talk = play(g, 11, 14, TALK, now, 60);
        CHECK(talk.slow == 0 && g.now().arm == 266 && g.now().gpu == 166);
        Seen street = play(g, 14, 24, PLAY, now, 60);
        CHECK((g.now() == Clocks{444, 222, 222, 166}) && street.slow <= 0.5f && street.changes <= 2);
    }
    { // a battle too heavy for the GPU: nothing is ever taken from it
        Governor g;
        Seen s = play(g, 16, 40, PLAY, now, 120);
        CHECK(s.changes == 0 && s.arm > 443);
    }
    { // a menu that is late at less, though its load doesn't tell: hardly ever tried again
        Governor g;
        float slow = 0;
        int tries = 0;
        for (double end = now + 600; now < end; now += 0.5) {
            const bool less = !g.full();
            slow += less ? 0.5f : 0;
            tries += g.measure({0.2f, 0.2f, less ? 24.0f : 30.0f}, STILL, now) && less;
        }
        CHECK(tries > 1 && tries < 16 && slow < 12);
    }
    { // the game draws nothing while it loads: that isn't a late picture
        Governor g;
        play(g, 8, 8, STILL, now, 10);
        CHECK(!g.full() && !g.measure({0.3f, 0.0f, 0}, STILL, now) && !g.full());
    }
    { // no flutter where a load lies between two steps
        for (float cpu = 4; cpu < 30; cpu += 0.7f)
            for (Mode m : {STILL, TALK, PLAY}) {
                Governor g;
                Seen s = play(g, cpu, cpu, m, now, 120);
                CHECK(s.changes <= 4 && s.slow <= 1);
            }
    }
    std::printf("power: %d wrong\n", wrong);
    return wrong != 0;
}

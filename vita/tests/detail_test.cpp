// The choice of the pictures' size (detail.h), against a GPU that is made up: so many milliseconds a picture at the game's own size, and a
// part of it that doesn't go with the pixels. Run by run_layout_test.bat.
#include "detail.h"
#include "gxm/renderer.h"

#include <algorithm>
#include <cstdio>

static int wrong = 0;
#define CHECK(x) ((x) ? void() : void((std::printf("wrong, line %d: %s\n", __LINE__, #x), wrong++)))

struct Scene {
    float top, fixed, bottom, rest; // ms: the top screen's at 480 by 400, of which `fixed` whatever its size; the bottom's; all else
};
struct Seen {
    int changes = 0, last = 0;
    float slow = 0; // seconds under 28 pictures a second
};
static float pixels(int top) { return float(pica::gpu::TOP_DETAILS[top].columns * pica::gpu::TOP_DETAILS[top].rows) * (top ? 1 : 2) / 192000; }
static Seen play(detail::Governor &g, const Scene &s, double &now, double seconds, bool room = true) {
    Seen seen;
    for (double end = now + seconds; now < end; now += 0.5) {
        const detail::Rung r = g.wanted();
        const float top = s.fixed + (s.top - s.fixed) * pixels(r.top), bottom = s.bottom * (r.bottom ? 4 : 1), all = top + bottom + s.rest, frame = std::max(all, 1000 / 30.0f);
        const detail::Load l{std::min(all / frame, 1.0f), top / frame, bottom / frame, 1000 / frame};
        if (l.pictures < 28) seen.slow += 0.5f;
        seen.changes += g.measure(l, room, now);
    }
    seen.last = g.now();
    return seen;
}

int main() {
    using detail::Governor;
    double now = 0;
    { // an easy menu goes all the way up, and stays there
        Governor g;
        g.begin(1, true, 3), g.enter(1, now);
        Seen s = play(g, {4, 0.5f, 1.3f, 3}, now, 30);
        CHECK(s.last == detail::RUNGS - 1 && s.slow == 0);
        CHECK(play(g, {4, 0.5f, 1.3f, 3}, now, 60).changes == 0);
    }
    for (float top : {5.0f, 8.0f, 11.0f, 14.0f, 18.0f, 24.0f}) { // streets: it settles, and what it settles on keeps up
        Governor g;
        g.begin(0, false, 2), g.enter(2, now), g.enter(0, now);
        const Scene street{top, 1.5f, 1.2f, 4};
        Seen first = play(g, street, now, 40), later = play(g, street, now, 300);
        const detail::Rung r = g.wanted();
        const float all = street.fixed + (street.top - street.fixed) * pixels(r.top) + street.bottom * (r.bottom ? 4 : 1) + street.rest;
        std::printf("a street of %.0f ms: rung %d, %d by %d, %.1f ms; %d changes, %.1f s slow, then %d and %.1f\n", top, later.last, pica::gpu::TOP_DETAILS[r.top].columns, pica::gpu::TOP_DETAILS[r.top].rows, all,
                    first.changes, first.slow, later.changes, later.slow);
        CHECK(all < 34.5f || later.last == 0);
        CHECK(first.slow <= 2.5f && later.changes <= 2 && later.slow <= 1.5f);
    }
    { // from an easy street to a hard one and back, over and over: not a change each time
        Governor g;
        g.begin(0, false, 2), g.enter(2, now), g.enter(0, now);
        int changes = 0;
        float slow = 0;
        for (int i = 0; i < 20; i++) {
            Seen a = play(g, {8, 1, 1.2f, 4}, now, 12), b = play(g, {15, 1, 1.2f, 4}, now, 12);
            changes += a.changes + b.changes, slow += a.slow + b.slow;
        }
        std::printf("back and forth for 8 minutes: %d changes, %.1f s slow\n", changes, slow);
        CHECK(changes <= 34 && slow < 20);
    }
    { // each kind of scene has its own; the lens doesn't spoil the street
        Governor g;
        g.begin(0, false, 2), g.begin(3, false, 1), g.enter(3, now), g.enter(0, now);
        play(g, {6, 1, 1.2f, 4}, now, 30);
        int street = g.now();
        CHECK(g.enter(3, now));
        play(g, {22, 2, 1, 6}, now, 30);
        CHECK(g.now() < street);
        g.enter(0, now);
        CHECK(g.now() == street);
    }
    { // no memory for more: no more
        Governor g;
        g.begin(0, false, 2), g.enter(2, now), g.enter(0, now);
        CHECK(play(g, {4, 1, 1, 3}, now, 30, false).last == 2);
    }
    { // the game loads: few pictures, and an idle GPU. Nothing changes
        Governor g;
        g.begin(0, false, 3), g.enter(2, now), g.enter(0, now), now += 1;
        for (int i = 0; i < 20; i++, now += 0.5) CHECK(!g.measure({0.4f, 0.3f, 0.02f, 14}, true, now));
    }
    std::printf("detail: %d wrong\n", wrong);
    return wrong != 0;
}

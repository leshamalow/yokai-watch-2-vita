#pragma once
// How large the game's pictures are drawn: as large as the GPU keeps up with, for each kind of scene on its own. It can only be known on the
// console, and changes from one street to the next: so it is measured all the time, and gone up or down by one rung at a time.
#include <cstdint>

namespace detail {

struct Rung {
    int top, bottom; // which of TOP_DETAILS and BOTTOM_DETAILS (gxm/renderer.h)
};
constexpr int RUNGS = 6;
Rung rung(int which, bool menu); // a menu has its writing on the bottom screen: that one first

struct Load { // since the last time, as parts of it: how long the GPU was busy, and with what; and the game's pictures in a second
    float all, top, bottom, pictures;
};

class Governor {
public:
    static constexpr int KINDS = 16;
    explicit Governor(int most = RUNGS - 1) : most_(most) {}
    void begin(int kind, bool menu, int first); // where a kind of scene starts the first time
    // another kind of scene, or the same one: its own rung from now on
    bool enter(int kind, double now);
    // twice a second or so. `room`: whether there is memory for the next rung. True: it has changed
    bool measure(const Load &load, bool room, double now);
    int now() const { return kinds_[kind_].at; }
    Rung wanted() const { return rung(now(), kinds_[kind_].menu); }
    Rung next() const { return rung(now() < most_ ? now() + 1 : now(), kinds_[kind_].menu); }

private:
    struct Kind {
        int at = 2;
        bool menu = false, seen = false;
        int barred = RUNGS;     // this one and above were too much
        double until = 0, hold = 15;
    } kinds_[KINDS];
    int most_, kind_ = 0, easy_ = 0, late_ = 0;
    double changed_ = -1e9; // what is measured right after that is still of before
};

} // namespace detail

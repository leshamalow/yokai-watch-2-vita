#pragma once
// The game looks at the buttons once for each picture it makes. When those take long, a short press falls between
// two looks and is lost: such a press is kept until the game must have seen it. At normal speed nothing changes.
#include "frontend/frontend.h"

#include <algorithm>
#include <cstdint>

class Presses {
public:
    // `in`: what the player holds now; `frame`: how many pictures the game has made; `now` in seconds
    void keep(frontend::Input &in, uint64_t frame, double now) {
        if (frame != frame_) frame_ = frame, took_ = now - since_, since_ = now;
        bool slow = std::max(took_, now - since_) > 0.09;
        uint32_t held = in.buttons | (in.touching ? TOUCH : 0);
        for (uint32_t bit = 0; bit < 32; bit++) {
            uint32_t b = 1u << bit;
            Press &p = presses_[bit];
            if (held & ~held_ & b) p = {frame, now};
            if ((held_ & ~held & b) && slow && frame < p.frame + 2 && now < p.at + 0.7) held |= b; // two: the first may have been begun before
        }
        if (in.touching) x_ = in.touch_x, y_ = in.touch_y;
        else if (held & TOUCH) in.touching = true, in.touch_x = x_, in.touch_y = y_;
        in.buttons = held & ~TOUCH, held_ = held;
    }

private:
    static constexpr uint32_t TOUCH = 1u << 31;
    struct Press {
        uint64_t frame = 0;
        double at = 0;
    } presses_[32];
    uint64_t frame_ = 0;
    double since_ = 0, took_ = 0; // the last picture's end; how long it took
    uint32_t held_ = 0;
    uint16_t x_ = 0, y_ = 0;
};

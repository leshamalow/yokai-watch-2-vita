#include "detail.h"

#include "gxm/renderer.h"

#include <algorithm>

namespace detail {
namespace {
constexpr Rung PLAY[RUNGS] = {{0, 0}, {1, 0}, {2, 0}, {3, 0}, {3, 1}, {4, 1}}, MENU[RUNGS] = {{0, 0}, {0, 1}, {1, 1}, {2, 1}, {3, 1}, {4, 1}};
float pixels(const pica::gpu::Detail &d, bool own) { return float(d.columns * d.rows * (own ? 2 : 1)); } // its own size has twice the rows
float above(int which) { return pixels(pica::gpu::TOP_DETAILS[which], !which); }
float below(int which) { return pixels(pica::gpu::BOTTOM_DETAILS[which], false); }
} // namespace

Rung rung(int which, bool menu) { return (menu ? MENU : PLAY)[std::clamp(which, 0, RUNGS - 1)]; }

void Governor::begin(int kind, bool menu, int first) { kinds_[kind].menu = menu, kinds_[kind].at = std::min(first, most_); }

bool Governor::enter(int kind, double now) {
    if (kind == kind_) return false;
    const Rung before = wanted();
    // a menu is lighter than any place it is opened from: the first time, too, there is no need for another size
    if (Kind &k = kinds_[kind]; !k.seen) k.seen = true, k.at = k.menu ? std::max(k.at, kinds_[kind_].at) : k.at;
    kind_ = kind, easy_ = late_ = 0, changed_ = now;
    return before.top != wanted().top || before.bottom != wanted().bottom;
}

bool Governor::measure(const Load &l, bool room, double now) {
    Kind &k = kinds_[kind_];
    if (now - changed_ < 0.7) return false;
    if (k.barred < RUNGS && now > k.until) k.barred = RUNGS;
    // Too much: the GPU never rests, and the game waits for it. Its own pauses, as while it loads, leave the GPU idle
    const bool late = l.all > 0.95f && l.pictures < 28.7f;
    late_ = late ? late_ + 1 : 0;
    if (late && k.at > 0 && (late_ >= 2 || l.pictures < 26)) {
        k.barred = k.at, k.at = std::max(k.at - (l.pictures < 23 ? 2 : 1), 0);
        k.until = now + k.hold, k.hold = std::min(k.hold * 2, 240.0); // the same place may be easy a minute later, but not again and again
        easy_ = late_ = 0, changed_ = now;
        return true;
    }
    // What the next one would take, if all of a screen's work went with its pixels. Some doesn't: it takes less
    const Rung here = wanted(), up = next();
    const float then = l.all - l.top - l.bottom + l.top * above(up.top) / above(here.top) + l.bottom * below(up.bottom) / below(here.bottom);
    const bool easy = k.at < most_ && k.at + 1 < k.barred && room && l.pictures > 28.5f && then < 0.84f;
    easy_ = easy ? easy_ + 1 : 0;
    if (easy_ < 3) return false;
    k.at++, easy_ = late_ = 0, changed_ = now;
    return true;
}

} // namespace detail

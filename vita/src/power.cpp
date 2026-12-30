#include "power.h"

#include <algorithm>
#include <iterator>

namespace power {
namespace {
constexpr int ARM[] = {444, 333, 266, 222}, GPU[] = {222, 166, 111};
struct Limits {
    int arm, gpu;                // steps down at most
    float cpu_share, gpu_share;  // how busy each may be then
};
constexpr Limits LIMITS[MODES] = {{3, 2, 0.60f, 0.75f}, {2, 1, 0.56f, 0.65f}, {1, 1, 0.45f, 0.60f}};

// the furthest step that keeps the load under `share`
template <int N> int least(const int (&steps)[N], int at, int most, float load, float share) {
    int best = 0;
    for (int i = 1; i <= most; i++)
        if (load * float(steps[at]) / float(steps[i]) <= share) best = i;
    return best;
}
} // namespace

Clocks Governor::now() const {
    const int arm = ARM[arm_], gpu = GPU[gpu_];
    // what both reach the memory through: slower only when neither has much to do
    return {arm, gpu, arm > 300 || gpu > 200 ? 222 : 166, gpu > 200 ? 166 : 111};
}

bool Governor::boost(double now, double seconds) {
    until_ = std::max(until_, now + seconds), less_ = 0;
    if (full()) return false;
    return arm_ = gpu_ = 0, true;
}

bool Governor::measure(const Load &l, Mode mode, double now) {
    // it can't keep up: whatever the reason, not again for a while. Next to no pictures at all is a load, or a pause of the game's
    if (!full() && l.pictures < 28 && l.pictures > 4) {
        if (now - lately_ > 90) hold_ = 4;
        lately_ = now, boost(now, hold_), hold_ = std::min(hold_ * 2, 60.0);
        return true;
    }
    if (now < until_) return false;
    const Limits &m = LIMITS[mode];
    const int arm = least(ARM, arm_, m.arm, l.cpu, m.cpu_share), gpu = least(GPU, gpu_, m.gpu, l.gpu, m.gpu_share);
    if (arm < arm_ || gpu < gpu_) return arm_ = std::min(arm, arm_), gpu_ = std::min(gpu, gpu_), less_ = 0, true; // more, at once
    if (arm == arm_ && gpu == gpu_) return less_ = 0, false;
    if (++less_ < 3) return false;
    // one step at a time while playing: how it goes with one tells more than how it would with two
    return arm_ = mode == PLAY ? std::min(arm, arm_ + 1) : arm, gpu_ = mode == PLAY ? std::min(gpu, gpu_ + 1) : gpu, less_ = 0, true;
}

} // namespace power

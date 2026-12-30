#pragma once
// How fast the console's processors run. The game needs them whole in a busy street, and a quarter of them in a menu: what isn't needed only
// empties the battery. Like the size of the pictures (detail.h), it is measured on the console all the time.
namespace power {

struct Clocks { // MHz
    int arm, gpu, bus, xbar;
    bool operator==(const Clocks &) const = default;
};
enum Mode {
    STILL, // a menu, the title, a film: the least there is, if it is enough
    TALK,  // a place where nobody moves: a dialogue, a question
    PLAY,  // exploring, the lens, a battle: with a good margin, and never far down
    MODES
};
struct Load { // since the last time, at the clocks there were
    float cpu;      // the busiest core, as a part of the time
    float gpu;      // the same of the GPU
    float pictures; // the game's, in a second: 30 at most
};

class Governor {
public:
    Clocks now() const;
    bool full() const { return !arm_ && !gpu_; }
    // all of it, at once and for so long: something is being loaded, another scene comes up, a picture is late. True: that is a change
    bool boost(double now, double seconds);
    // once a second or so: over less, one picture more or less looks like too few. True: it has changed
    bool measure(const Load &load, Mode mode, double now);

private:
    int arm_ = 0, gpu_ = 0;   // steps down from the most
    int less_ = 0;            // how often in a row less would have done
    double until_ = 0;        // no less before that
    double hold_ = 4, lately_ = -1e9; // how long after a late picture, longer each time; and when the last one was
};

} // namespace power

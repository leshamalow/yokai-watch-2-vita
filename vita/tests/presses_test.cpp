// vita/src/presses.h, on a PC: a game that looks at the buttons once a picture, at several speeds, and short
// presses at every moment of a picture. Each has to be seen once, and none held for longer at normal speed.
#include "presses.h"

#include <cstdio>

int main() {
    int wrong = 0;
    for (double picture : {1 / 30.0, 1 / 15.0, 0.12, 0.2, 0.3}) {
        int lost = 0, lost_before = 0, twice = 0, longer = 0, tries = 0;
        for (double length : {0.05, 0.1, 0.15})
            for (double start = 0; start < picture; start += 0.007, tries++) {
                Presses presses;
                bool seen = false, was = false, plain = false;
                int times = 0;
                double looked = 0, last = 0;
                uint64_t frames = 0;
                for (double now = 0; now < 4; now += 1 / 60.0) { // the pad is read at each refresh, the picture ends a third later than it is begun
                    bool held = now >= 2 + start && now < 2 + start + length;
                    frontend::Input in;
                    in.buttons = held ? frontend::BTN_A : 0, in.touching = held, in.touch_x = 7;
                    presses.keep(in, frames, now);
                    bool down = in.buttons & frontend::BTN_A;
                    if (down != in.touching || (down && in.touch_x != 7)) wrong++;
                    if (down) last = now;
                    if (now >= looked + picture) {
                        looked += picture, frames++;
                        plain |= held, seen |= down;
                        times += down && !was, was = down;
                    }
                }
                lost += !seen, lost_before += !plain, twice += times > 1, longer += last > 2 + start + length + 0.02;
            }
        bool slow = picture > 0.09;
        std::printf("%4.1f pictures a second: %d of %d short presses lost, %d without this; %d seen twice, %d made longer\n", 1 / picture, lost, tries, lost_before, twice, longer);
        if ((slow && lost) || twice || (!slow && (longer || lost != lost_before))) wrong++;
    }
    std::printf("presses: %d wrong\n", wrong);
    return wrong != 0;
}

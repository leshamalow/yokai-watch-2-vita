#pragma once
#include <atomic>

// What the app spends its time on, written to the log every 5 seconds
namespace perf_vita {
// what the GPU has been seen at since the start, every 2 ms or so
struct GpuTime {
    double looks = 0, busy = 0, top = 0, bottom = 0;
};
GpuTime gpu_time(); // as if it always ran at its full speed: a clock that is lower isn't more work
// For the processors' clocks (power.h): what the game shows now, power::Mode; and that something is coming up which needs all of them
void now_showing(int mode);
void hurry(double seconds);
void keep_clocks(); // the player wants them whole all the time
extern std::atomic<int> vblanks, frames[2]; // since the last report; frames: pictures handed to each screen
extern int report_every; // seconds
void start();
// for the calling thread; lower goes first (thread_start in perf_vita.cpp has the others)
void set_priority(int priority);
// for the thread that runs the game's main one: where its others are (cores_for in perf_vita.cpp)
void join_game_core();
} // namespace perf_vita

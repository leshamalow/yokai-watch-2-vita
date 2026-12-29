#pragma once
#include <atomic>

// What the app spends its time on, written to the log every 5 seconds
namespace perf_vita {
// what the GPU has been seen at since the start, every 2 ms or so
struct GpuTime {
    uint32_t looks = 0, busy = 0, top = 0, bottom = 0;
};
GpuTime gpu_time();
extern std::atomic<int> vblanks, frames[2]; // since the last report; frames: pictures handed to each screen
void start();
// for the calling thread; lower goes first (thread_start in perf_vita.cpp has the others)
void set_priority(int priority);
// for the thread that runs the game's main one: where its others are (cores_for in perf_vita.cpp)
void join_game_core();
} // namespace perf_vita

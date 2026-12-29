#pragma once
#include <atomic>

// What the app spends its time on, written to the log every 5 seconds
namespace perf_vita {
extern std::atomic<int> vblanks, frames[2]; // since the last report; frames: pictures handed to each screen
void start();
// for the calling thread; lower goes first (thread_start in perf_vita.cpp has the others)
void set_priority(int priority);
// for the thread that runs the game's main one: where its others are (cores_for in perf_vita.cpp)
void join_game_core();
} // namespace perf_vita

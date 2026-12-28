#pragma once
#include <atomic>

// What the app spends its time on, written to the log every 5 seconds
namespace perf_vita {
extern std::atomic<int> vblanks, frames[2]; // since the last report; frames: pictures handed to each screen
void start();
// for the calling thread; lower goes first (thread_start in perf_vita.cpp has the others)
void set_priority(int priority);
} // namespace perf_vita

#pragma once
// A ten thousandth of what is asked for: for stdio_vita.cpp on a PC (log_test.cpp)
#include <chrono>
#include <thread>
inline int sceKernelDelayThread(unsigned us) { return std::this_thread::sleep_for(std::chrono::microseconds(us / 10000)), 0; }

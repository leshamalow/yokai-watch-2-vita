#pragma once
// The time, for stdio_vita.cpp on a PC (log_test.cpp): long after the start, when the log's lines are put together
#include <cstdint>
inline uint64_t sceKernelGetProcessTimeWide() { return 100000000; }

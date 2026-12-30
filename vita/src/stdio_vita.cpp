// VitaSDK's newlib is built without locks in stdio: its lock functions are empty. Two threads that
// log at the same time corrupt stderr's buffer, and two that open a file can get the same FILE.
#include "stdio_vita.h"

#include "log.h"

#include <algorithm>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

namespace {
std::mutex log_lock, files_lock;
std::mutex write_lock; // the order of what is written; taken before log_lock
std::condition_variable log_ready;
std::string waiting; // lines the writer thread hasn't taken yet
bool writer = false;
int lost = 0; // lines there was no room for

void write_waiting() {
    std::lock_guard one(write_lock);
    std::string text;
    {
        std::lock_guard lk(log_lock);
        text.swap(waiting);
        if (lost) text += "(" + std::to_string(lost) + " lines lost here: the card doesn't keep up)\n", lost = 0;
    }
    for (size_t at = 0; at < text.size();) {
        auto n = write(fileno(stderr), text.data() + at, unsigned(text.size() - at));
        if (n <= 0) return; // nowhere to report it
        at += size_t(n);
    }
}
}

// A write to the memory card takes from 1 to 200 ms, which the thread that logs would spend waiting,
// at times with the kernel's lock. It also takes energy: after the first minute the lines are put together for some seconds.
// A crash that isn't seen coming loses those; flush_log() is for the others
void start_log_writer() {
    {
        std::lock_guard lk(log_lock);
        writer = true;
    }
    std::thread([] {
        for (;;) {
            {
                std::unique_lock lk(log_lock);
                log_ready.wait(lk, [] { return !waiting.empty(); });
            }
            if (sceKernelGetProcessTimeWide() > 60000000) sceKernelDelayThread(8000000);
            write_waiting();
        }
    }).detach();
}

void flush_log() { write_waiting(); }

// LOG on the Vita (log.h): the line is put together on the caller's stack, then handed over whole
void log_line(const char *fmt, ...) {
    char line[2048];
    va_list args;
    va_start(args, fmt);
    int n = std::vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    if (n < 0) return;
    n = std::min(n, int(sizeof line) - 2); // the newline takes the terminator's place
    line[n] = '\n';
    {
        std::lock_guard lk(log_lock);
        if (waiting.size() < 256 * 1024) waiting.append(line, size_t(n) + 1);
        else lost++;
        if (writer) {
            log_ready.notify_one();
            return;
        }
    }
    write_waiting();
}

// linked with --wrap (CMakeLists.txt); libstdc++'s file streams go through these two as well
extern "C" {
std::FILE *__real_fopen(const char *, const char *);
int __real_fclose(std::FILE *);
std::FILE *__wrap_fopen(const char *path, const char *mode) {
    std::lock_guard lk(files_lock);
    return __real_fopen(path, mode);
}
int __wrap_fclose(std::FILE *f) {
    std::lock_guard lk(files_lock);
    return __real_fclose(f);
}
}

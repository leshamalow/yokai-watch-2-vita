// Several threads logging and opening files at once, through vita/src/stdio_vita.cpp, on a PC:
//   cl /std:c++20 /EHsc /O2 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /I runtime\src /I vita\tests\shim vita\tests\log_test.cpp
// It checks this code, not newlib: every line must come out whole, in order for each thread.
#define __vita__
#define __attribute__(x)
#include "../src/stdio_vita.cpp"

#include <chrono>
#include <fstream>
#include <map>
#include <string>
#include <thread>
#include <vector>

extern "C" std::FILE *__real_fopen(const char *p, const char *m) { return std::fopen(p, m); }
extern "C" int __real_fclose(std::FILE *f) { return std::fclose(f); }

static int run(bool with_writer) {
    constexpr int THREADS = 8, LINES = 4000;
    const char *path = "log_test.txt";
    if (!std::freopen(path, "wb", stderr)) return 2;
    if (with_writer) start_log_writer();
    std::vector<std::thread> ts;
    for (int t = 0; t < THREADS; t++)
        ts.emplace_back([t, with_writer] {
            for (int i = 0; i < LINES; i++) {
                if (with_writer && i % 40 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(5)); // what doesn't fit is dropped
                LOG("thread %d line %d %s end", t, i, std::string(size_t(i * 7 % 300), char('a' + t)).c_str());
                if (i % 200 == 0) __wrap_fclose(__wrap_fopen(("log_test_" + std::to_string(t)).c_str(), "wb"));
            }
        });
    for (auto &t : ts) t.join();
    LOG("%s", std::string(5000, 'x').c_str()); // cut, not overrun
    flush_log();
    std::ifstream in(path, std::ios::binary);
    std::map<int, int> next;
    int bad = 0, count = 0;
    std::string line, last;
    while (std::getline(in, line)) {
        last = line;
        if (line[0] == 'x') continue;
        int t = -1, i = -1;
        count++;
        if (std::sscanf(line.c_str(), "thread %d line %d", &t, &i) != 2 || i != next[t]++ ||
            line != "thread " + std::to_string(t) + " line " + std::to_string(i) + " " +
                        std::string(size_t(i * 7 % 300), char('a' + t)) + " end")
            bad++;
    }
    std::printf("log test%s: %d lines of %d, %d bad, long line cut to %d\n", with_writer ? ", writer thread" : "", count, THREADS * LINES, bad, int(last.size()));
    return bad || count != THREADS * LINES || last.size() != 2046;
}

int main() { return run(false) || run(true); }

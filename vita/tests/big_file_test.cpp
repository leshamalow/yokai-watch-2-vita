// BigFile (vita/src) against the same bytes in memory: whole file, parts, and parts gone missing.
//   big_file_test <empty folder>
#include "big_file.h"
#include <psp2/io/fcntl.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <random>
#include <string>
#include <vector>

static std::vector<char> data;
static int failures = 0;
static void expect(bool ok, const char *what) { if (!ok) failures++, std::printf("FAILED: %s\n", what); }
static void write(const std::string &p, size_t from, size_t n) { std::ofstream(p, std::ios::binary).write(data.data() + from, std::streamsize(n)); }

static void compare(const std::string &path, size_t size, const char *what) {
    BigFile f(path, std::ios::binary);
    std::mt19937 rng(1);
    std::vector<char> got(3 << 20);
    bool ok = f.is_open() && bool(f);
    for (int i = 0; ok && i < 3000; i++) {
        size_t at = rng() % size, n = i % 50 ? rng() % 5000 : rng() % got.size();
        size_t want = std::min(n, size - at);
        f.clear();
        if (i % 3) f.seekg(std::streamoff(at));
        else f.seekg(std::streamoff(at) - std::streamoff(size), std::ios::end);
        if (size_t(f.tellg()) != at) { ok = false; break; }
        f.read(got.data(), std::streamsize(n));
        ok = size_t(f.gcount()) == want && std::memcmp(got.data(), data.data() + at, want) == 0 && bool(f) == (want == n);
    }
    expect(ok, what);
}

int main(int, char **argv) {
    std::string dir = argv[1];
    std::mt19937 rng(7);
    data.resize(41 * 1000 * 1000 + 123);
    for (char &c : data) c = char(rng());
    const size_t PART = 1 << 20;
    write(dir + "/whole.3ds", 0, data.size());
    compare(dir + "/whole.3ds", data.size(), "whole file");
    int parts = 0;
    for (size_t at = 0; at < data.size(); at += PART, parts++) {
        char ext[8];
        std::snprintf(ext, sizeof ext, ".%03d", parts);
        write(dir + "/cut.3ds" + ext, at, std::min(PART, data.size() - at));
    }
    shim_most = 0;
    compare(dir + "/cut.3ds.000", data.size(), "40 parts");
    expect(shim_most <= 24, "at most 24 files open");
    write(dir + "/cut.3ds.007", 7 * PART, PART / 2); // cut short while copying
    compare(dir + "/cut.3ds.000", 7 * PART + PART / 2, "stops at an incomplete part");
    std::remove((dir + "/cut.3ds.007").c_str());
    compare(dir + "/cut.3ds.000", 7 * PART, "stops at a missing part");
    expect(!BigFile(dir + "/none.3ds"), "a missing file");
    expect(shim_open == 0, "every file closed");
    std::printf("BigFile: %d parts, %d failures\n", parts, failures);
    return failures != 0;
}

// Shader programs from Cg source, compiled on the console by Sony's libshacccg.suprx, then kept on the
// memory card. The library is the player's own copy: it is loaded from where homebrew expects it.
#include "device.h"

#include "home.h"
#include "log.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <condition_variable>
#include <deque>
#include <initializer_list>
#include <mutex>
#include <pthread.h>
#include <string>
#include <unordered_map>
#include <vector>

#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/shacccg.h>

namespace gxm {
bool register_program(Program *p); // device.cpp

namespace {
const char *folder() {
    static const std::string there = home::place("shaders").string();
    return there.c_str();
}
constexpr uint32_t VERSION = 1; // to change when the same source should be compiled anew

SceShaccCgSourceFile source_file;

bool load_compiler() {
    static int state = 0; // 0 not tried, 1 ready, -1 missing
    if (state) return state > 0;
    state = -1;
    for (const char *path : {"ur0:/data/libshacccg.suprx", "ur0:/data/external/libshacccg.suprx", "ux0:/data/libshacccg.suprx"}) {
        int r = sceKernelLoadStartModule(path, 0, nullptr, 0, nullptr, nullptr);
        LOG("gxm: %s: %#x", path, unsigned(r));
        if (r < 0) continue;
        if (int a = sceShaccCgSetDefaultAllocator([](unsigned size) { return std::malloc(size); }, std::free); a < 0) {
            LOG("gxm: the shader compiler doesn't answer (%#x)", unsigned(a));
            return false;
        }
        state = 1;
        return true;
    }
    return false;
}

uint8_t *read_cached(const char *path, uint32_t *size) {
    SceUID f = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (f < 0) return nullptr;
    SceOff n = sceIoLseek(f, 0, SCE_SEEK_END);
    sceIoLseek(f, 0, SCE_SEEK_SET);
    uint8_t *data = n > 16 && n < 1024 * 1024 ? static_cast<uint8_t *>(std::malloc(size_t(n))) : nullptr;
    bool good = data && sceIoRead(f, data, SceSize(n)) == int(n) && !std::memcmp(data, "GXP", 4);
    if (good) { // the compiler rounds its files up to four bytes, not the size it writes in them
        unsigned size_inside = sceGxmProgramGetSize(reinterpret_cast<SceGxmProgram *>(data));
        good = size_inside <= unsigned(n) && unsigned(n) - size_inside < 4;
    }
    sceIoClose(f);
    if (!good) std::free(data), data = nullptr;
    *size = uint32_t(n);
    return data;
}

void write_cached(const char *path, const uint8_t *data, uint32_t size) {
    sceIoMkdir(folder(), 0777);
    SceUID f = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (f < 0) return;
    bool good = sceIoWrite(f, data, size) == int(size);
    sceIoClose(f);
    if (!good) sceIoRemove(path); // the card is full
}

uint8_t *compile_here(const char *name, const char *source, bool vertex, uint32_t *size) {
    if (!load_compiler()) return nullptr;
    source_file = {name, source, SceUInt32(std::strlen(source))};
    SceShaccCgCallbackList callbacks{};
    sceShaccCgInitializeCallbackList(&callbacks, SCE_SHACCCG_TRIVIAL);
    callbacks.openFile = [](const char *, const SceShaccCgSourceLocation *, const SceShaccCgCompileOptions *, const char **) {
        return &source_file;
    };
    SceShaccCgCompileOptions options{};
    sceShaccCgInitializeCompileOptions(&options);
    options.mainSourceFile = name;
    options.targetProfile = vertex ? SCE_SHACCCG_PROFILE_VP : SCE_SHACCCG_PROFILE_FP;
    options.entryFunctionName = "main";
    options.optimizationLevel = 3;
    const SceShaccCgCompileOutput *out = sceShaccCgCompileProgram(&options, &callbacks, 0);
    if (!out || out == reinterpret_cast<const SceShaccCgCompileOutput *>(-1)) { // -1: a stub that was never linked
        LOG("gxm: %s: the compiler returned nothing (%p)", name, static_cast<const void *>(out));
        return nullptr;
    }
    for (int i = 0; i < out->diagnosticCount; i++) {
        const SceShaccCgDiagnosticMessage &d = out->diagnostics[i];
        LOG("gxm: %s:%u: %s: %s", name, d.location ? unsigned(d.location->lineNumber) : 0u,
            d.level == SCE_SHACCCG_DIAGNOSTIC_LEVEL_ERROR ? "error" : "warning", d.message);
    }
    uint8_t *data = nullptr;
    if (out->programData && (data = static_cast<uint8_t *>(std::malloc(out->programSize))))
        std::memcpy(data, out->programData, *size = out->programSize);
    sceShaccCgDestroyCompileOutput(out);
    return data;
}

std::mutex compiler_lock; // one at a time: nothing says that it can do more

// on a thread of its own, for its stack: the game's threads have little left
uint8_t *compile(const char *name, const char *source, bool vertex, uint32_t *size) {
    static struct {
        const char *name, *source;
        bool vertex;
        uint32_t *size;
        uint8_t *result;
    } job;
    std::lock_guard lk(compiler_lock);
    job = {name, source, vertex, size, nullptr};
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 1024 * 1024);
    pthread_t thread;
    // no argument: perf_vita.cpp takes one for a std::thread's
    auto run = [](void *) -> void * {
        job.result = compile_here(job.name, job.source, job.vertex, job.size);
        return nullptr;
    };
    if (pthread_create(&thread, &attr, run, nullptr) != 0) return nullptr;
    pthread_join(thread, nullptr);
    return job.result;
}

uint64_t hash_of(const char *source, bool vertex) {
    uint64_t hash = 14695981039346656037ull ^ VERSION ^ (vertex ? 1u << 16 : 0);
    for (const char *s = source; *s; s++) hash = (hash ^ uint8_t(*s)) * 1099511628211ull;
    return hash;
}
std::string path_of(uint64_t hash) {
    char path[96];
    std::snprintf(path, sizeof path, "%s/%016llx.gxp", folder(), static_cast<unsigned long long>(hash));
    return path;
}

// ---- in advance ----

// Every program there has been a use for, or is listed as one there may be. Reading one from the card takes some milliseconds, compiling
// one 0.1 to 2 seconds: both are left to threads of their own, and what is drawn meanwhile does without (renderer.cpp)
struct Known {
    const char *name = "";
    bool vertex = false, listed = false; // listed: nobody has asked for it yet
    bool counted = false;                // in listed_all, and not in listed_done yet
    enum : uint8_t { ASKED, HERE, FAILED } state = ASKED;
    std::string source;      // until it is here
    uint8_t *data = nullptr; // for good: the patcher keeps using it
    uint32_t size = 0;
    Program program;         // once it has been used
};
std::unordered_map<uint64_t, Known> known;
std::deque<uint64_t> to_read, to_compile;
std::mutex known_lock;
std::condition_variable read_ready, compile_ready;
std::atomic<int> listed_all{0}, listed_done{0}; // of those that had to be compiled

// both with known_lock
void settled(Known &k) {
    if (k.counted) k.counted = false, listed_done++;
}
// what has been found or made is kept, unless somebody was faster
void arrived(uint64_t hash, uint8_t *data, uint32_t size) {
    Known &k = known[hash];
    settled(k);
    if (k.state == Known::HERE) return std::free(data);
    k.data = data, k.size = size, k.state = data ? Known::HERE : Known::FAILED;
    std::string().swap(k.source);
}

std::string list; // where programs.bin is: for each a letter, V or F, the length of its source, and that
void read_list() {
    SceUID f = list.empty() ? -1 : sceIoOpen(list.c_str(), SCE_O_RDONLY, 0);
    if (f < 0) return;
    std::string all(size_t(std::max<SceOff>(sceIoLseek(f, 0, SCE_SEEK_END), 0)), '\0');
    sceIoLseek(f, 0, SCE_SEEK_SET);
    const bool good = sceIoRead(f, all.data(), SceSize(all.size())) == int(all.size());
    sceIoClose(f);
    int found = 0;
    for (size_t at = 0; good && at + 5 <= all.size();) {
        const bool vertex = all[at] == 'V';
        uint32_t length;
        std::memcpy(&length, &all[at + 1], 4);
        if (length > all.size() - at - 5) break;
        std::string source = all.substr(at + 5, length);
        at += 5 + length, found++;
        const uint64_t hash = hash_of(source.c_str(), vertex);
        std::lock_guard lk(known_lock);
        auto [it, fresh] = known.try_emplace(hash);
        if (!fresh) continue;
        it->second.name = vertex ? "shape" : "combiner", it->second.vertex = vertex, it->second.listed = true, it->second.source = std::move(source);
        to_read.push_back(hash);
    }
    LOG("gxm: %d programs listed in advance", found);
}

// those on the card that aren't listed: some place the player has been to needs them
std::vector<uint64_t> on_the_card() {
    std::vector<uint64_t> all;
    SceUID d = sceIoDopen(folder());
    if (d < 0) return all;
    for (SceIoDirent e{}; sceIoDread(d, &e) > 0; e = {}) {
        char *end;
        const unsigned long long hash = std::strtoull(e.d_name, &end, 16);
        if (end - e.d_name == 16 && !std::strcmp(end, ".gxp")) all.push_back(hash);
    }
    sceIoDclose(d);
    return all;
}

void *read_ahead(void *) {
    sceKernelChangeThreadPriority(sceKernelGetThreadId(), 165);
    read_list();
    std::vector<uint64_t> others = on_the_card(); // later on, a few at a time
    uint32_t kept = 0;
    std::unique_lock lk(known_lock);
    for (bool told = false;;) {
        if (to_read.empty() && !told) told = true, LOG("gxm: read, %d of them are to be compiled", listed_all.load());
        if (to_read.empty() && !others.empty()) {
            const uint64_t hash = others.back();
            others.pop_back();
            if (others.empty()) LOG("gxm: and %u KB of others the card has", unsigned(kept >> 10));
            if (known.count(hash) || kept > 2 * 1024 * 1024) continue;
            lk.unlock();
            uint32_t size = 0;
            uint8_t *data = read_cached(path_of(hash).c_str(), &size);
            lk.lock();
            if (data) kept += size, arrived(hash, data, size);
            continue;
        }
        read_ready.wait(lk, [] { return !to_read.empty(); });
        const uint64_t hash = to_read.front();
        to_read.pop_front();
        if (known[hash].state != Known::ASKED) continue;
        lk.unlock();
        uint32_t size = 0;
        uint8_t *data = read_cached(path_of(hash).c_str(), &size);
        lk.lock();
        Known &k = known[hash];
        if (data) arrived(hash, data, size);
        else if (k.state == Known::ASKED) {
            if (k.listed) k.counted = true, listed_all++, to_compile.push_back(hash);
            else to_compile.push_front(hash);
            compile_ready.notify_one();
        }
    }
}

void *compile_ahead(void *) {
    sceKernelChangeThreadPriority(sceKernelGetThreadId(), 170); // after the game, the sound and the pictures
    std::unique_lock lk(known_lock);
    for (;;) {
        compile_ready.wait(lk, [] { return !to_compile.empty(); });
        const uint64_t hash = to_compile.front();
        to_compile.pop_front();
        Known &k = known[hash]; // stays where it is
        if (k.state == Known::ASKED) {
            const std::string source = k.source;
            lk.unlock();
            uint64_t start = sceKernelGetProcessTimeWide();
            uint32_t size = 0;
            uint8_t *data;
            {
                std::lock_guard one(compiler_lock);
                data = compile_here(k.name, source.c_str(), k.vertex, &size);
            }
            if (data) {
                LOG("gxm: %s compiled in %.1f ms meanwhile, %u bytes", k.name, double(sceKernelGetProcessTimeWide() - start) / 1000, unsigned(size));
                write_cached(path_of(hash).c_str(), data, size);
            }
            lk.lock();
            arrived(hash, data, size);
        }
    }
}

bool start_threads() { // with known_lock
    static int started = 0; // 1: they are there, -1: they can't be
    if (!started) {
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1024 * 1024);
        pthread_t thread;
        started = pthread_create(&thread, &attr, compile_ahead, nullptr) == 0 ? 1 : -1;
        pthread_attr_setstacksize(&attr, 128 * 1024);
        if (started > 0 && pthread_create(&thread, &attr, read_ahead, nullptr) != 0) started = -1;
    }
    return started > 0;
}
} // namespace

void prepare_listed(const std::string &file) {
    list = file;
    std::lock_guard lk(known_lock);
    start_threads();
}

int programs_waiting(int *all) { return *all = listed_all, std::max(listed_all - listed_done, 0); }

bool prepare(const char *name, const std::string &source, bool vertex) {
    const uint64_t hash = hash_of(source.c_str(), vertex);
    std::lock_guard lk(known_lock);
    auto [it, fresh] = known.try_emplace(hash);
    Known &k = it->second;
    if (!fresh && k.state != Known::ASKED) return true;
    if (!start_threads()) return true;
    if (!fresh && !k.listed) return false;
    // wanted now: before those that only may be
    settled(k);
    if (fresh) k.name = name, k.vertex = vertex, k.source = source;
    else if (std::find(to_compile.begin(), to_compile.end(), hash) != to_compile.end()) {
        k.listed = false;
        to_compile.push_front(hash), compile_ready.notify_one();
        return false;
    }
    k.listed = false;
    to_read.push_front(hash), read_ready.notify_one();
    return false;
}

Program program(const char *name, const char *source, bool vertex) {
    const uint64_t hash = hash_of(source, vertex);
    std::string file = path_of(hash);
    uint32_t size = 0;
    uint8_t *data = nullptr;
    auto find = [&] { // true: there is no more to find out
        std::lock_guard lk(known_lock);
        auto it = known.find(hash);
        if (it == known.end() || it->second.state == Known::ASKED) return false;
        data = it->second.data;
        return true;
    };
    if (!find()) {
        uint8_t *here = read_cached(file.c_str(), &size);
        if (!here) {
            { std::lock_guard one(compiler_lock); } // what is being compiled meanwhile may be this one
            if (!find()) {
                uint64_t start = sceKernelGetProcessTimeWide();
                if ((here = compile(name, source, vertex, &size))) {
                    LOG("gxm: %s compiled in %.1f ms, %u bytes", name, double(sceKernelGetProcessTimeWide() - start) / 1000, unsigned(size));
                    write_cached(file.c_str(), here, size);
                }
            }
        }
        if (here || !data) {
            std::lock_guard lk(known_lock);
            arrived(hash, here, size);
        }
        find();
    }
    if (!data) return {};
    Known *k;
    {
        std::lock_guard lk(known_lock);
        k = &known[hash];
    }
    if (k->program) return k->program; // only the one who draws comes here
    Program p;
    p.code = reinterpret_cast<const SceGxmProgram *>(data);
    if (int r = sceGxmProgramCheck(p.code); r < 0) {
        LOG("gxm: %s: not a valid program (%#x)", name, unsigned(r));
        sceIoRemove(file.c_str()); // to be compiled anew the next time
        return {};
    }
    if (!register_program(&p)) return {};
    return k->program = p;
}

} // namespace gxm

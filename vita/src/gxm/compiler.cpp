// Shader programs from Cg source, compiled on the console by Sony's libshacccg.suprx, then kept on the
// memory card. The library is the player's own copy: it is loaded from where homebrew expects it.
#include "device.h"

#include "log.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <condition_variable>
#include <deque>
#include <initializer_list>
#include <map>
#include <mutex>
#include <pthread.h>
#include <string>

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
constexpr const char *FOLDER = "ux0:data/clockwork/shaders";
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
    sceIoMkdir("ux0:data/clockwork", 0777);
    sceIoMkdir(FOLDER, 0777);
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
    std::snprintf(path, sizeof path, "%s/%016llx.gxp", FOLDER, static_cast<unsigned long long>(hash));
    return path;
}

// ---- in advance ----

struct Ahead {
    std::string name, source;
    std::string file; // of the todo folder, unless it is wanted now
    bool vertex = false, done = false;
    uint8_t *data = nullptr; // for program() to take
    uint32_t size = 0;
};
std::map<uint64_t, Ahead> ahead;
std::deque<uint64_t> queue;
std::mutex ahead_lock;
std::condition_variable ahead_ready;
std::atomic<int> listed_all{0}, listed_done{0};

void *compile_ahead(void *) {
    sceKernelChangeThreadPriority(sceKernelGetThreadId(), 170); // after the game, the sound and the pictures
    std::unique_lock lk(ahead_lock);
    for (;;) {
        ahead_ready.wait(lk, [] { return !queue.empty(); });
        uint64_t hash = queue.front();
        queue.pop_front();
        auto it = ahead.find(hash);
        if (it == ahead.end() || it->second.done) continue;
        Ahead &a = it->second; // stays where it is
        bool listed = !a.file.empty();
        lk.unlock();
        SceIoStat stat;
        if (listed && sceIoGetstat(path_of(hash).c_str(), &stat) >= 0) { // somebody couldn't wait
            listed_done++;
            lk.lock();
            a.done = true;
            continue;
        }
        uint64_t start = sceKernelGetProcessTimeWide();
        uint32_t size = 0;
        uint8_t *data;
        {
            std::lock_guard one(compiler_lock);
            data = compile_here(a.name.c_str(), a.source.c_str(), a.vertex, &size);
        }
        if (data) {
            LOG("gxm: %s compiled in %.1f ms meanwhile, %u bytes", a.name.c_str(), double(sceKernelGetProcessTimeWide() - start) / 1000, unsigned(size));
            write_cached(path_of(hash).c_str(), data, size);
            if (listed) std::free(data), data = nullptr; // it may be long before it is needed
        }
        listed_done += listed;
        lk.lock();
        a.data = data, a.size = size, a.done = true;
    }
}

bool start_thread() { // with ahead_lock
    static int started = 0; // 1: the thread is there, -1: it can't be
    if (!started) {
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1024 * 1024);
        pthread_t thread;
        started = pthread_create(&thread, &attr, compile_ahead, nullptr) == 0 ? 1 : -1;
    }
    return started > 0;
}
} // namespace

void prepare_todo() {
    std::string folder = std::string(FOLDER) + "/todo";
    SceUID d = sceIoDopen(folder.c_str());
    if (d < 0) return;
    int found = 0, missing = 0;
    for (SceIoDirent e{}; sceIoDread(d, &e) > 0; e = {}) {
        std::string file = folder + "/" + e.d_name;
        bool vertex = file.size() > 3 && !file.compare(file.size() - 3, 3, ".vp");
        if (!vertex && (file.size() < 4 || file.compare(file.size() - 3, 3, ".fp"))) continue;
        std::string source(size_t(e.d_stat.st_size), '\0');
        SceUID f = sceIoOpen(file.c_str(), SCE_O_RDONLY, 0);
        if (f < 0) continue;
        bool good = sceIoRead(f, source.data(), SceSize(source.size())) == int(source.size());
        sceIoClose(f);
        if (!good || source.empty()) continue;
        found++;
        uint64_t hash = hash_of(source.c_str(), vertex);
        SceIoStat stat;
        if (sceIoGetstat(path_of(hash).c_str(), &stat) >= 0) continue;
        std::lock_guard lk(ahead_lock);
        if (ahead.count(hash) || !start_thread()) continue;
        missing++, listed_all++;
        ahead[hash] = {vertex ? "shape" : "combiner", std::move(source), file, vertex, false, nullptr, 0};
        queue.push_back(hash);
        ahead_ready.notify_one();
    }
    sceIoDclose(d);
    LOG("gxm: %d programs listed in advance, %d to compile", found, missing);
}

int programs_waiting(int *all) { return *all = listed_all, std::max(listed_all - listed_done, 0); }

bool prepare(const char *name, const std::string &source, bool vertex) {
    uint64_t hash = hash_of(source.c_str(), vertex);
    std::lock_guard lk(ahead_lock);
    if (auto it = ahead.find(hash); it != ahead.end()) {
        if (!it->second.done && !it->second.file.empty()) { // wanted now: before the others
            it->second.file.clear(), listed_done++; // no longer one of the list
            queue.push_front(hash);
        }
        return it->second.done;
    }
    SceIoStat stat;
    if (sceIoGetstat(path_of(hash).c_str(), &stat) >= 0) return true;
    if (!start_thread()) return true;
    ahead[hash] = {name, source, "", vertex, false, nullptr, 0};
    queue.push_front(hash);
    ahead_ready.notify_one();
    return false;
}

Program program(const char *name, const char *source, bool vertex) {
    uint64_t hash = hash_of(source, vertex);
    std::string file = path_of(hash);
    const char *path = file.c_str();
    Program p;
    uint32_t size = 0;
    uint8_t *data = nullptr;
    auto find = [&] {
        std::lock_guard lk(ahead_lock);
        if (auto it = ahead.find(hash); it != ahead.end() && it->second.data) data = it->second.data, size = it->second.size, it->second.data = nullptr;
        return data || (data = read_cached(path, &size));
    };
    if (!find()) {
        { std::lock_guard one(compiler_lock); } // what is being compiled meanwhile may be this one
        find();
    }
    if (!data) {
        uint64_t start = sceKernelGetProcessTimeWide();
        data = compile(name, source, vertex, &size);
        if (!data) return p;
        LOG("gxm: %s compiled in %.1f ms, %u bytes", name, double(sceKernelGetProcessTimeWide() - start) / 1000, unsigned(size));
        write_cached(path, data, size);
    }
    p.code = reinterpret_cast<const SceGxmProgram *>(data); // the patcher keeps using it
    if (int r = sceGxmProgramCheck(p.code); r < 0) {
        LOG("gxm: %s: not a valid program (%#x)", name, unsigned(r));
        std::free(data);
        return {};
    }
    if (!register_program(&p)) std::free(data), p = {};
    return p;
}

} // namespace gxm

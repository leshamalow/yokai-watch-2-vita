// Performance on the console: how many cores the runtime uses, and a report in the log every 5 s.
//
// Linked with --wrap (CMakeLists.txt), so the shared code is left as it is:
//   std::thread::hardware_concurrency()  newlib's sysconf doesn't know the number of processors, so
//                                        this returned 0 and one core did all the drawing
//   pthread_create()                     keeps the list of threads, for the report
#include "perf_vita.h"

#include "big_file.h"
#include "gxm/device.h"
#include "gxm/renderer.h"
#include "kernel/kernel.h"
#include "log.h"
#include "video/gpu/gpu.h"
#include "video/pica.h"

#include <algorithm>
#include <cstring>
#include <malloc.h>
#include <mutex>
#include <pthread.h>
#include <string>
#include <thread>
#include <typeinfo>
#include <vector>

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>

namespace perf_vita {
std::atomic<int> vblanks{0}, frames[2];

void join_game_core() { sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_0); }
void set_priority(int priority) { sceKernelChangeThreadPriority(sceKernelGetThreadId(), priority); }

namespace {
struct Watched {
    SceUID id;
    const char *what; // the mangled type of what std::thread runs
    uint64_t last;    // microseconds of CPU time at the last report
};
std::vector<Watched> threads;
std::mutex threads_lock;

// stands for std::thread's private _State: any class with virtual functions tells its type the same way
struct State {
    virtual ~State() = default;
};

struct Start {
    void *(*fn)(void *);
    void *arg;
};

// A std::thread starts with the lowest priority there is, 191. The kernel's timers (VBlank, audio) go
// first, then the game's threads, then the drawing helpers, which would keep every core busy
int priority_for(const char *what) {
    if (std::strstr(what, "4Pool") || std::strstr(what, "7Workers")) return 160;
    return std::strstr(what, "tupleIJPFvvEEE") ? 128 : 159; // a plain void(): timer_loop, display_loop, audio_loop
}

// The game's threads run one at a time, and share what they work on: on one core, it stays in that core's
// cache, and nothing else gets in their way. The others have the two that are left; the drawing helpers any
int cores_for(const char *what) {
    if (std::strstr(what, "4Pool") || std::strstr(what, "7Workers")) return SCE_KERNEL_CPU_MASK_USER_ALL;
    return std::strstr(what, "N6kernel6ThreadE") ? SCE_KERNEL_CPU_MASK_USER_0 : SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2;
}

void *thread_start(void *p) {
    Start s = *static_cast<Start *>(p);
    delete static_cast<Start *>(p);
    // every thread but the game's main one is a std::thread, whose argument is its state
    const char *what = s.arg ? typeid(*static_cast<State *>(s.arg)).name() : "main";
    SceUID id = sceKernelGetThreadId();
    set_priority(priority_for(what));
    sceKernelChangeThreadCpuAffinityMask(id, cores_for(what));
    {
        std::lock_guard lk(threads_lock);
        threads.push_back({id, what, 0});
    }
    SceKernelThreadInfo info{};
    info.size = sizeof info;
    sceKernelGetThreadInfo(id, &info);
    LOG("thread %x: priority %d, cores %x, %s", id, int(info.currentPriority), unsigned(info.currentCpuAffinityMask), what);
    return s.fn(s.arg);
}

// Once each time the game stops drawing: what its threads are waiting for. A long load looks the same,
// but its threads are running or ready
void check_stall() {
    static uint64_t serial = 0;
    static int reports = 0;
    if (uint64_t s = pica::scene_info().serial; s != serial) {
        serial = s, reports = 0;
        return;
    }
    if (++reports != 3) return;
    LOG("the game has drawn nothing for 10 s or more: see threads.txt");
    if (std::FILE *f = std::fopen("ux0:data/clockwork/threads.txt", "w")) { // not the log's: stdio_vita.cpp
        std::fprintf(f, "at %.0f s, after frame %llu\n", double(sceKernelGetProcessTimeWide()) / 1e6, (unsigned long long)serial);
        kernel::dump_threads(f);
        std::fclose(f);
    }
}

// Pictures that come more than 50 ms after the one before, thirty a second being all there are, and where that time went
struct Late {
    double at, ms;
    double spent[6];
};
constexpr const char *SPENT[6] = {"command lists", "programs", "textures", "checking them", "waiting for the GPU", "reading the dump"};
constexpr int LATE_TOLD = 8;
Late late[LATE_TOLD];
int late_count = 0;
std::mutex late_lock;
void picture_done(const pica::gpu::Report &r) {
    static double last = 0, before[6] = {};
    const double now = double(sceKernelGetProcessTimeWide()) / 1000;
    const double all[6] = {double(pica::time_commands) / 1e6, double(pica::gpu::costs.pipeline_ns) / 1e6, double(r.texture_us) / 1e3, double(r.hash_us) / 1e3, double(r.wait_us) / 1e3, double(big_file_us) / 1e3};
    if (last > 0 && now - last > 50) {
        std::lock_guard lk(late_lock);
        if (late_count++ < LATE_TOLD) {
            Late &l = late[late_count - 1];
            l.at = now / 1000, l.ms = now - last;
            for (int i = 0; i < 6; i++) l.spent[i] = all[i] >= before[i] ? all[i] - before[i] : all[i]; // report() starts them again
        }
    }
    std::copy_n(all, 6, before), last = now;
}
void report_late() {
    std::lock_guard lk(late_lock);
    if (!late_count) return;
    std::string line;
    char one[64];
    for (int i = 0; i < std::min(late_count, LATE_TOLD); i++) {
        std::snprintf(one, sizeof one, "; at %.2f s %.0f ms", late[i].at, late[i].ms), line += one;
        for (int k = 0; k < 6; k++)
            if (late[i].spent[k] >= 3) std::snprintf(one, sizeof one, ", %s %.0f", SPENT[k], late[i].spent[k]), line += one;
    }
    LOG("late: %d pictures%s", late_count, line.c_str());
    late_count = 0;
}

std::atomic<int> looks{0}, seen_at[gxm::WORKS]; // at what the GPU is doing, by watch_gpu()
std::atomic<uint32_t> all_looks{0}, all_busy{0}, all_top{0}, all_bottom{0};

void report(uint64_t elapsed) {
    double s = double(elapsed) / 1e6;
    SceKernelFreeMemorySizeInfo free{};
    free.size = sizeof free;
    sceKernelGetFreeMemorySize(&free);
    struct mallinfo heap = mallinfo();
    std::string cpu;
    {
        std::lock_guard lk(threads_lock);
        std::vector<std::pair<uint64_t, SceUID>> used;
        std::erase_if(threads, [&](Watched &t) {
            SceKernelThreadInfo info{};
            info.size = sizeof info;
            if (sceKernelGetThreadInfo(t.id, &info) < 0) return true; // ended
            used.emplace_back(info.runClocks - t.last, t.id);
            t.last = info.runClocks;
            return false;
        });
        std::sort(used.rbegin(), used.rend());
        for (size_t i = 0; i < used.size() && i < 8; i++) {
            char one[48];
            std::snprintf(one, sizeof one, " %x %.0f%%", used[i].second, 100.0 * double(used[i].first) / double(elapsed));
            cpu += one;
        }
    }
    LOG("perf at %.0f s: %.1f vblanks/s, %.2f top and %.2f bottom frames/s, heap %d MB, free %d MB | cores:%s",
        double(sceKernelGetProcessTimeWide()) / 1e6, vblanks.exchange(0) / s, frames[0].exchange(0) / s,
        frames[1].exchange(0) / s, int(heap.uordblks >> 20), int(free.size_user >> 20), cpu.c_str());
    static uint64_t frames_before = 0;
    uint64_t frame = pica::scene_info().frames;
    auto ms = [s](std::atomic<int64_t> &ns) { return double(ns.exchange(0)) / 1e6 / s; };
    double commands = ms(pica::time_commands), vertices = ms(pica::time_vertices);
    LOG("game: %.1f real frames/s (30 at most); ms a second: command lists %.0f, of which %lld vertices %.0f; software drawing %.0f, copies to the screens %.0f",
        double(frame - frames_before) / s, commands, (long long)(double(pica::vertex_count.exchange(0)) / s), vertices, ms(pica::time_raster),
        ms(pica::time_transfer));
    frames_before = frame;
    if (int64_t bytes = big_file_bytes.exchange(0), kept = big_file_kept.exchange(0); bytes || kept) LOG("dump: %d KB read in %d ms, %d KB still there", int(bytes >> 10), int(big_file_us.exchange(0) / 1000), int(kept >> 10));
    if (!pica::gpu::active()) return;
    pica::gpu::Report g = pica::gpu::take_report();
    std::string why;
    for (int i = 0; const char *name = pica::gpu::reason_name(i); i++)
        if (g.reasons >> i & 1) why += std::string(" ") + name;
    LOG("gpu: %d draws (%d with their vertices, %d with fog, %d with a stencil) in %d scenes, %d left to the processor (%s ), %d left out, %d loads, %d readbacks, %d copies by itself, %d textures (%d KB read again, %d changed without notice), "
        "%d fills of %d done; ms a second: checking textures %.0f, converting them %.0f, copies %.0f, waiting for the GPU %.0f",
        g.gpu_draws, g.shapes, g.foggy, g.stencils, g.scenes, g.cpu_draws, why.c_str(), g.left_out, g.loads, g.readbacks, g.copied, g.textures, g.checked_kb, g.unannounced, g.filled, g.fills, double(g.hash_us) / 1000 / s, double(g.texture_us) / 1000 / s,
        double(g.copy_us) / 1000 / s, double(g.wait_us) / 1000 / s);
    LOG("gpu: %d draws with earlier pictures' vertices, %d of them changed without notice; %d let nothing through, %d drawn in two steps, %d out of sight, %d by a stand-in", g.kept, g.stale_meshes, g.covering, g.twice, g.unseen, g.stand_ins);
    report_late();
    if (int n = backend::take_failures()) LOG("gpu: %d draws REFUSED by sceGxm", n);
    if (int all = looks.exchange(0)) {
        std::string line;
        int busy = 0;
        for (int i = 0; i < gxm::WORKS; i++) {
            int n = seen_at[i].exchange(0) * 1000 / all;
            busy += n, line += std::string(i ? ", " : "") + gxm::WORK_NAMES[i] + " " + std::to_string(n);
        }
        LOG("gpu: busy %d ms a second: %s", busy, line.c_str());
    }
    {
        const auto &t = pica::gpu::TOP_DETAILS[pica::gpu::detail(0)], &b = pica::gpu::BOTTOM_DETAILS[pica::gpu::detail(1)];
        LOG("picture: drawn at %d by %d above, %d by %d below; %.1f MB left of the GPU's", t.columns, t.rows, b.columns, b.rows, double(backend::room_left()) / 1048576);
    }
    if (g.foggy) LOG("camera at %.0f %.0f %.0f", pica::gpu::eye[0].load(), pica::gpu::eye[1].load(), pica::gpu::eye[2].load());
    if (g.compared) LOG("verify: %.3f%% of %lld pixels differ, worst by %d", 100.0 * double(g.different) / double(g.compared), g.compared, g.worst);
}
void watch_gpu() {
    set_priority(96);
    for (;;) {
        sceKernelDelayThread(2000);
        if (gxm::Work w = gxm::busy_with(); w < gxm::WORKS) seen_at[w]++, all_busy++, all_top += w == gxm::TOP, all_bottom += w == gxm::BOTTOM;
        all_looks++;
        looks++;
    }
}
} // namespace

GpuTime gpu_time() { return {all_looks, all_busy, all_top, all_bottom}; }

void start() {
    if (pica::gpu::active()) pica::gpu::top_done = picture_done, std::thread(watch_gpu).detach();
    std::thread([] {
        set_priority(96);
        uint64_t last = sceKernelGetProcessTimeWide();
        for (;;) {
            sceKernelDelayThread(5000000);
            sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT); // loading may take longer than the sleep delay
            uint64_t now = sceKernelGetProcessTimeWide();
            report(now - last);
            check_stall();
            last = now;
        }
    }).detach();
}
} // namespace perf_vita

extern "C" {
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*fn)(void *), void *arg) {
    auto *s = new perf_vita::Start{fn, arg};
    int r = __real_pthread_create(t, attr, perf_vita::thread_start, s);
    if (r != 0) delete s;
    return r;
}

// applications have 3 cores; the rasterizer keeps one of the number it is told for the window
unsigned __wrap__ZNSt6thread20hardware_concurrencyEv() { return 4; }
}

#include "big_file.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>

#include <psp2/io/fcntl.h>
#include <psp2/kernel/sysmem.h>

std::atomic<int64_t> big_file_bytes{0}, big_file_us{0}, big_file_kept{0};

namespace {
// Blocks of the files, the ones used longest ago making room. In memory of its own: the heap is the game's
struct Cache {
    static constexpr int BLOCK = 64 * 1024, BLOCKS = 192;
    struct Block {
        uint64_t key = ~0ull; // the file's name and which block of it
        int size = 0;         // less at the end
        uint32_t used = 0;
    };
    std::mutex lock;
    char *memory = nullptr;
    int count = -1; // not asked for yet
    uint32_t uses = 0;
    std::vector<Block> blocks;
    std::unordered_map<uint64_t, int> where;

    bool there() { // with the lock
        if (count >= 0) return count > 0;
        count = 0;
        for (int n = BLOCKS; n >= BLOCKS / 4 && !count; n /= 2) {
            SceUID id = sceKernelAllocMemBlock("clockwork_dump", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, SceSize(n * BLOCK), nullptr);
            void *base = nullptr;
            if (id >= 0 && sceKernelGetMemBlockBase(id, &base) >= 0) memory = static_cast<char *>(base), count = n;
        }
        blocks.resize(size_t(count));
        return count > 0;
    }
    char *at(int i) { return memory + i * BLOCK; }
    int find(uint64_t key) {
        auto it = where.find(key);
        return it == where.end() ? -1 : (blocks[size_t(it->second)].used = ++uses, it->second);
    }
    int take(uint64_t key) { // one to be filled
        int best = 0;
        for (int i = 1; i < count; i++)
            if (blocks[size_t(i)].used < blocks[size_t(best)].used) best = i;
        Block &b = blocks[size_t(best)];
        if (b.key != ~0ull) where.erase(b.key);
        b = {key, 0, ++uses};
        where[key] = best;
        return best;
    }
    void forget(int i) { where.erase(blocks[size_t(i)].key), blocks[size_t(i)] = {}; }
};
Cache cache;
} // namespace

BigFileBuf::BigFileBuf(const char *path) : buffer_(new char[BUFFER]) {
    setg(buffer_.get(), buffer_.get(), buffer_.get());
    std::string name = path;
    bool split = name.size() > 4 && name.compare(name.size() - 4, 4, ".000") == 0;
    for (int i = 0; i < (split ? 1000 : 1); i++) {
        if (split) {
            char number[8];
            std::snprintf(number, sizeof number, "%03d", i);
            name.replace(name.size() - 3, 3, number);
        }
        int fd = sceIoOpen(name.c_str(), SCE_O_RDONLY, 0);
        if (fd < 0) break;
        int64_t size = sceIoLseek(fd, 0, SCE_SEEK_END);
        sceIoClose(fd);
        // a part shorter than the first can only be the last one: stop there, so that a missing or
        // incomplete part makes the file short (and reported as truncated) rather than wrong
        bool last = i > 0 && size < part_size_;
        if (size <= 0 || (i > 0 && size > part_size_)) break;
        if (i == 0) part_size_ = size;
        parts_.push_back(name), size_ += size;
        if (last) break;
    }
    fds_.assign(parts_.size(), -1);
    for (const char *c = path; *c; c++) name_ = name_ * 31 + uint8_t(*c);
}

BigFileBuf::~BigFileBuf() {
    for (int fd : fds_)
        if (fd >= 0) sceIoClose(fd);
}

int BigFileBuf::part_fd(size_t part) {
    if (auto it = std::find(open_.begin(), open_.end(), part); it != open_.end()) {
        std::rotate(it, it + 1, open_.end());
        return fds_[part];
    }
    if (open_.size() >= size_t(MAX_OPEN)) {
        sceIoClose(fds_[open_.front()]);
        fds_[open_.front()] = -1;
        open_.erase(open_.begin());
    }
    int fd = sceIoOpen(parts_[part].c_str(), SCE_O_RDONLY, 0);
    if (fd >= 0) fds_[part] = fd, open_.push_back(part);
    return fd;
}

int BigFileBuf::read_at(char *out, int n, int64_t at) {
    std::lock_guard lk(cache.lock);
    if (!cache.there()) return read_card(out, n, at);
    int done = 0;
    while (done < n && at < size_) {
        const int64_t number = at / Cache::BLOCK;
        const int within = int(at % Cache::BLOCK);
        const uint64_t key = uint64_t(name_) << 32 | uint32_t(number);
        int i = cache.find(key);
        if (i < 0) {
            i = cache.take(key);
            Cache::Block &b = cache.blocks[size_t(i)];
            b.size = read_card(cache.at(i), Cache::BLOCK, number * Cache::BLOCK);
            if (b.size <= within) {
                cache.forget(i);
                break;
            }
        } else big_file_kept += std::min(n - done, cache.blocks[size_t(i)].size - within);
        const int k = std::min(n - done, cache.blocks[size_t(i)].size - within);
        if (k <= 0) break;
        std::memcpy(out + done, cache.at(i) + within, size_t(k));
        done += k, at += k;
        if (const int size = cache.blocks[size_t(i)].size; size < Cache::BLOCK && number * Cache::BLOCK + size < size_) cache.forget(i); // the card has failed: again the next time
    }
    return done;
}

int BigFileBuf::read_card(char *out, int n, int64_t at) {
    int done = 0;
    while (done < n && at < size_) {
        size_t part = size_t(at / part_size_);
        int64_t within = at % part_size_;
        auto start = std::chrono::steady_clock::now(); // opening a part takes a moment, too
        int fd = part_fd(part);
        if (fd < 0) break;
        int got = sceIoPread(fd, out + done, SceSize(std::min<int64_t>(n - done, part_size_ - within)), within);
        if (got <= 0) break;
        big_file_us += std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
        big_file_bytes += got;
        done += got, at += got;
    }
    return done;
}

BigFileBuf::int_type BigFileBuf::underflow() {
    if (gptr() < egptr()) return traits_type::to_int_type(*gptr());
    int n = read_at(buffer_.get(), BUFFER, next_);
    if (n <= 0) return traits_type::eof();
    next_ += n;
    setg(buffer_.get(), buffer_.get(), buffer_.get() + n);
    return traits_type::to_int_type(*gptr());
}

std::streamsize BigFileBuf::xsgetn(char *out, std::streamsize n) {
    std::streamsize done = std::min<std::streamsize>(n, egptr() - gptr());
    std::memcpy(out, gptr(), size_t(done));
    gbump(int(done));
    // large reads go straight to the caller's memory
    while (n - done >= BUFFER) {
        int got = read_at(out + done, int(std::min<std::streamsize>(n - done, 1 << 20)), next_);
        if (got <= 0) return done;
        next_ += got, done += got;
        setg(buffer_.get(), buffer_.get(), buffer_.get());
    }
    while (done < n) {
        if (traits_type::eq_int_type(underflow(), traits_type::eof())) break;
        std::streamsize k = std::min<std::streamsize>(n - done, egptr() - gptr());
        std::memcpy(out + done, gptr(), size_t(k));
        gbump(int(k)), done += k;
    }
    return done;
}

BigFileBuf::pos_type BigFileBuf::seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode) {
    int64_t here = next_ - (egptr() - gptr());
    int64_t to = off + (dir == std::ios_base::beg ? 0 : dir == std::ios_base::cur ? here : size_);
    if (!is_open() || to < 0 || to > size_) return pos_type(off_type(-1));
    if (to != here) {
        next_ = to;
        setg(buffer_.get(), buffer_.get(), buffer_.get());
    }
    return pos_type(off_type(to));
}

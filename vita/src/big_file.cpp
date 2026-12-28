#include "big_file.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

#include <psp2/io/fcntl.h>

std::atomic<int64_t> big_file_bytes{0}, big_file_us{0};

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
    int done = 0;
    while (done < n && at < size_) {
        size_t part = size_t(at / part_size_);
        int64_t within = at % part_size_;
        int fd = part_fd(part);
        if (fd < 0) break;
        auto start = std::chrono::steady_clock::now();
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

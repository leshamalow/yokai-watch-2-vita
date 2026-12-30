#pragma once
// A read-only std::istream with 64-bit offsets. newlib's off_t is 32-bit on the Vita, so
// std::ifstream can't seek past 2 GiB, and a game dump can be larger than that.
//
// A dump may also be cut into parts ("game.3ds.000", ".001", ..., all the same size but the last):
// opening the .000 reads them as one file. That suits FAT32 cards (files under 4 GiB) and slow
// transfers (vita/tools/send_dump.py).
//
// What has been read last stays in memory, 12 MB of it: opening the same menu or going back to the same place reads
// 1 to 2 MB in small pieces from all over the file, which takes the card half a second.
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <istream>
#include <memory>
#include <streambuf>
#include <string>
#include <vector>

// read from the card so far, by all of them
extern std::atomic<int64_t> big_file_bytes, big_file_us, big_file_kept; // kept: what was still in memory instead

class BigFileBuf : public std::streambuf {
public:
    explicit BigFileBuf(const char *path);
    ~BigFileBuf() override;
    bool is_open() const { return !parts_.empty(); }

protected:
    int_type underflow() override;
    std::streamsize xsgetn(char *out, std::streamsize n) override;
    pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode) override;
    pos_type seekpos(pos_type pos, std::ios_base::openmode mode) override {
        return seekoff(off_type(pos), std::ios_base::beg, mode);
    }

private:
    static constexpr int BUFFER = 32 * 1024;
    static constexpr int MAX_OPEN = 24; // parts kept open at once: the Vita allows few open files
    int read_at(char *out, int n, int64_t at); // bytes read; short only at the end or on an error
    int read_card(char *out, int n, int64_t at); // the same, from the card
    int part_fd(size_t part);

    std::vector<std::string> parts_; // the file itself, or its parts in order
    std::vector<int> fds_;           // one per part; -1: not open
    std::vector<size_t> open_;       // open parts, the longest unused first
    uint32_t name_ = 0;              // for the cache
    int64_t part_size_ = 0;          // of every part but the last
    int64_t size_ = 0;
    int64_t next_ = 0; // file offset just past the buffered bytes
    std::unique_ptr<char[]> buffer_;
};

class BigFile : public std::istream {
public:
    BigFile() : std::istream(nullptr) {}
    explicit BigFile(const std::filesystem::path &path, std::ios_base::openmode = std::ios_base::in)
        : std::istream(nullptr) {
        open(path);
    }
    void open(const std::filesystem::path &path, std::ios_base::openmode = std::ios_base::in) {
        buf_ = std::make_unique<BigFileBuf>(path.string().c_str());
        rdbuf(buf_.get()); // clears the state
        if (!buf_->is_open()) setstate(std::ios_base::failbit);
    }
    bool is_open() const { return buf_ && buf_->is_open(); }

private:
    std::unique_ptr<BigFileBuf> buf_;
};

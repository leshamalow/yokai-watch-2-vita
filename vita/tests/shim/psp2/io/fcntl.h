#pragma once
// The few sceIo calls big_file.cpp makes, on a PC's files (big_file_test.cpp). Counts open files.
#include <cstdint>
#include <fcntl.h>
#include <io.h>
typedef unsigned int SceSize;
constexpr int SCE_O_RDONLY = 1, SCE_SEEK_END = 2;
inline int shim_open = 0, shim_most = 0;
inline int sceIoOpen(const char *path, int, int) {
    int fd = _open(path, _O_RDONLY | _O_BINARY);
    if (fd >= 0 && ++shim_open > shim_most) shim_most = shim_open;
    return fd;
}
inline int sceIoClose(int fd) { return shim_open--, _close(fd); }
inline int64_t sceIoLseek(int fd, int64_t off, int whence) { return _lseeki64(fd, off, whence); }
inline int sceIoPread(int fd, void *out, SceSize n, int64_t at) {
    return _lseeki64(fd, at, 0) < 0 ? -1 : _read(fd, out, n);
}

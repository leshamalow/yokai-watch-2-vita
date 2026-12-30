#pragma once
// The two calls big_file.cpp gets its memory with, on a PC (big_file_test.cpp)
#include <cstdlib>
typedef int SceUID;
constexpr int SCE_KERNEL_MEMBLOCK_TYPE_USER_RW = 0;
inline void *shim_block = nullptr;
inline SceUID sceKernelAllocMemBlock(const char *, int, unsigned size, void *) { return (shim_block = std::malloc(size)) ? 1 : -1; }
inline int sceKernelGetMemBlockBase(SceUID, void **base) { return *base = shim_block, 0; }

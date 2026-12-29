#pragma once
// The game's textures in the order the Vita's GPU reads them.
#include "video/internal.h"

#include <cstdint>

namespace pica::gpu {

// Both consoles store a texture along a Morton curve. The 3DS cuts it into 8x8 tiles, one row of tiles
// after another, x first inside a tile; the Vita follows one curve through the whole texture, y first.
// So a tile keeps its 64 texels together, in another order, and moves as a whole.

// place of item (x, y) in a picture of w x h items (powers of two)
uint32_t gpu_order(uint32_t x, uint32_t y, uint32_t w, uint32_t h);
bool power_of_two(uint32_t w, uint32_t h);
// all formats, to RGBA (R in the lowest byte) in the GPU's order, or by rows of `stride` pixels
void texture_to_gpu(const Texture &t, uint32_t *out);
void texture_to_rows(const Texture &t, uint32_t *out, uint32_t stride);
// ETC1 without alpha: just moves the blocks
void etc1_to_gpu(const Texture &t, uint32_t *out);

// a render target's tiled guest memory from and to RGBA rows (row 0 first in memory)
void tiles_to_rows(uint32_t format, const uint8_t *guest, uint32_t w, uint32_t h, uint32_t *rows, uint32_t stride);
void rows_to_tiles(uint32_t format, const uint32_t *rows, uint32_t stride, uint32_t w, uint32_t h, uint8_t *guest);

// whether nothing of it lets anything through: all its texels' alpha is 255
bool covers(const Texture &t);

uint32_t hash_bytes(const uint8_t *p, uint32_t size);

} // namespace pica::gpu

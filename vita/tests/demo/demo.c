/* A tiny 3DS application: allocates heap and linear memory, does the work in each, and leaves the
   results at the start of the heap. */
#define SQRTF __builtin_sqrtf
#include "work.h"

int initialized = 7;   /* .data */
uint32_t zeroed[1024]; /* .bss */

void *memcpy(void *d, const void *s, unsigned n) { char *x = d; const char *y = s; while (n--) *x++ = *y++; return d; }
void *memset(void *d, int c, unsigned n) { char *x = d; while (n--) *x++ = (char)c; return d; }

static uint32_t commit(uint32_t op, uint32_t addr, uint32_t size) {
    register uint32_t r0 __asm__("r0") = op, r1 __asm__("r1") = addr, r2 __asm__("r2") = 0, r3 __asm__("r3") = size,
                      r4 __asm__("r4") = 3;
    __asm__ volatile("svc 0x01" : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3) : "r"(r4) : "r12", "lr", "memory", "cc");
    return r0 ? 0 : r1;
}
static void debug(const char *s, uint32_t n) {
    register const char *r0 __asm__("r0") = s;
    register uint32_t r1 __asm__("r1") = n;
    __asm__ volatile("svc 0x3D" : "+r"(r0), "+r"(r1) : : "r2", "r3", "r12", "lr", "memory", "cc");
}

void demo_main(void) {
    uint32_t *out = (uint32_t *)commit(3, 0x08000000, 0x400000);
    uint8_t *linear = (uint8_t *)commit(0x10003, 0, 0x400000);
    work(out, (uint8_t *)out + 0x1000);
    work(out + RESULTS, linear);
    zeroed[5] += (uint32_t)initialized;
    out[13] = zeroed[5]; /* 7 */
    debug("demo finished", 13);
    __asm__ volatile("svc 0x03");
}

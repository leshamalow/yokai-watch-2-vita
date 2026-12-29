/* Work whose results don't depend on the machine: built as 3DS code (ARM and Thumb), recompiled
   and run, and built natively, so the two can be compared. */
#ifndef WORK_H
#define WORK_H
#include <stdint.h>
#define RESULTS 16

typedef struct Item { uint32_t key; int16_t a; int8_t b; uint8_t c; float f; } Item;

uint32_t work_thumb(const uint8_t *p, uint32_t n); /* a file of its own, built as Thumb */

static uint32_t rng_state;
static uint32_t rng(void) { rng_state = rng_state * 1664525u + 1013904223u; return rng_state; }

static int by_key(const Item *x, const Item *y) { return x->key < y->key ? -1 : x->key > y->key; }
static int by_a(const Item *x, const Item *y) { return x->a - y->a; }

static void sort_items(Item *v, int n, int (*cmp)(const Item *, const Item *)) { /* indirect calls, struct copies */
    for (int gap = n / 2; gap > 0; gap /= 2)
        for (int i = gap; i < n; i++) {
            Item t = v[i];
            int j = i;
            for (; j >= gap && cmp(&v[j - gap], &t) > 0; j -= gap) v[j] = v[j - gap];
            v[j] = t;
        }
}

#ifdef NATIVE
static uint32_t work_table(uint32_t op, uint32_t a) {
    switch (op) {
    case 0: return a + 100;
    case 1: return a ^ (a << 7);
    case 2: return (a >> 3) | (a << 29);
    case 3: return a * 0x01000193u;
    case 4: return a - 0x01234567u;
    case 5: return ~a;
    case 6: return a + (uint32_t)((int32_t)a >> 5);
    default: return a ^ 0x55AA55AAu;
    }
}
#else
uint32_t work_table(uint32_t op, uint32_t a); /* table.S */
#endif

static uint32_t interpret(const uint8_t *code, int n) { /* a jump table */
    uint32_t a = 1;
    for (int i = 0; i < n; i++) a = work_table(code[i] & 7, a);
    return a;
}

static uint32_t bits(float f) { union { float f; uint32_t u; } v; v.f = f; return v.u; }

/* Conditions of every kind, near the limits and with NaN. Functions of their own: which flags are still needed
   where one returns, or calls another, is what the recompiler works out for the whole program */
#ifdef _MSC_VER
#define NOINLINE __declspec(noinline)
#else
#define NOINLINE __attribute__((noinline))
#endif
static float as_float(uint32_t u) { union { float f; uint32_t u; } v; v.u = u; return v.f; }

static NOINLINE uint32_t compare_ints(int32_t a, int32_t b) {
    uint32_t ua = (uint32_t)a, ub = (uint32_t)b, r = 0;
    if (a < b) r += 1;
    if (a <= b) r += 2;
    if (a > b) r = r * 3 + 4;
    if (a >= b) r ^= 8;
    if (ua < ub) r += 16;
    if (ua <= ub) r += 32;
    if (ua > ub) r = r * 5 + 64;
    if (ua >= ub) r ^= 128;
    if ((int32_t)(ua - ub) < 0) r += 256;
    if ((int32_t)(ua + ub) >= 0) r += 512;
    if ((ua & ub) == 0) r += 1024;
    int32_t low = a < b ? a : b, high = a > b ? a : b;
    for (int32_t i = low; i < high && i - low < 5; i++) r = r * 7 + (uint32_t)i;
    return r;
}
static NOINLINE uint32_t compare_longs(int64_t a, int64_t b) {
    uint32_t r = a < b;
    r = r * 2 + (a <= b), r = r * 2 + (a > b), r = r * 2 + ((uint64_t)a < (uint64_t)b), r = r * 2 + ((uint64_t)a >= (uint64_t)b);
    return r * 2 + ((int64_t)((uint64_t)a - (uint64_t)b) < 0);
}
static NOINLINE uint32_t compare_floats(float a, float b, uint32_t which) {
    uint32_t r = 0;
    if (a < b) r += 1;
    if (a <= b) r += 2;
    if (a > b) r += 4;
    if (a >= b) r += 8;
    if (a == b) r += 16;
    if (a != b) r += 32;
    if (!(a < b)) r += 64;
    if (!(a >= b)) r += 128;
    if (((which & 2) && a > b) || ((which & 4) && a < b) || ((which & 1) && a == b)) r += 256;
    if (a > 0 && !(b <= 0)) r += 512;
    return r;
}
static NOINLINE uint32_t compare_doubles(double a, double b) {
    uint32_t r = 0; /* not as one sum: Microsoft's compiler gets a term with !(a > b) wrong for NaN */
    if (a < b) r += 1;
    if (a <= b) r += 2;
    if (a > b) r += 4;
    if (a >= b) r += 8;
    if (a == b) r += 16;
    if (!(a > b)) r += 32;
    return r;
}
static NOINLINE int sign_of(int32_t a) { return a < 0 ? -1 : a > 0; }
static NOINLINE uint32_t compare_all(uint32_t turns) {
    static const uint32_t edge[16] = {0, 1, 2, 0x7FFFFFFF, 0x7FFFFFFE, 0x80000000, 0x80000001, 0xFFFFFFFF, 0xFFFFFFFE,
                                      0x3F800000, 0xBF800000, 0x7F800000, 0xFF800000, 0x7FC00000, 0x40490FDB, 0xC0490FDB};
    uint32_t h = 5381;
    for (uint32_t i = 0; i < turns; i++) {
        uint32_t a = i < 256 ? edge[i & 15] : rng(), b = i < 256 ? edge[i >> 4] : i & 1 ? a + (i >> 5) % 3 - 1 : rng();
        h = h * 33 + compare_ints((int32_t)a, (int32_t)b);
        h = h * 33 + compare_longs((int64_t)((uint64_t)a << 32 | b), (int64_t)((uint64_t)b << 32 | a));
        h = h * 33 + compare_longs((int64_t)((uint64_t)a << 32 | b), (int64_t)((uint64_t)a << 32 | (b ^ 1)));
        h = h * 33 + compare_floats(as_float(a), as_float(b), i);
        h = h * 33 + compare_doubles((double)as_float(a), (double)(int32_t)b);
        h = h * 33 + (uint32_t)(sign_of((int32_t)a) < sign_of((int32_t)b));
    }
    return h;
}

/* `mem`: at least 3 MiB */
static void work(uint32_t *out, uint8_t *mem) {
    uint32_t h = 2166136261u;
    rng_state = 42;
    for (uint32_t i = 0; i < 0x20000; i++) mem[i] = (uint8_t)(rng() >> 24);
    for (uint32_t i = 0; i < 0x20000; i++) h = (h ^ mem[i]) * 16777619u;
    out[0] = h;
    out[1] = interpret(mem, 0x4000);
    out[2] = work_thumb(mem, 0x1000);

    Item *items = (Item *)(mem + 0xFFF00); /* across a MiB boundary */
    for (int i = 0; i < 500; i++) {
        items[i].key = rng(), items[i].a = (int16_t)rng(), items[i].b = (int8_t)(rng() >> 9);
        items[i].c = (uint8_t)(rng() >> 13), items[i].f = (float)(int32_t)rng() / 65536.0f;
    }
    sort_items(items, 500, by_key);
    for (h = 0, out[3] = 1; h < 499; h++) out[3] &= items[h].key <= items[h + 1].key;
    for (h = 0; h < 500; h++) out[3] = out[3] * 31 + items[h].key + (uint32_t)items[h].b;
    sort_items(items, 500, by_a);
    for (out[4] = 0, h = 0; h < 500; h++) out[4] = out[4] * 33 + (uint32_t)(int32_t)items[h].a;

    float m[16], r[16]; /* single precision, division, square root, conversions */
    for (int i = 0; i < 16; i++) m[i] = items[i].f / 1000.0f;
    for (int k = 0; k < 20; k++) {
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) {
                float s = 0;
                for (int q = 0; q < 4; q++) s += m[i * 4 + q] * m[q * 4 + j];
                r[i * 4 + j] = s / 8.0f;
            }
        float len = 0;
        for (int i = 0; i < 16; i++) len += r[i] * r[i];
        len = SQRTF(len) + 0.001f;
        for (int i = 0; i < 16; i++) m[i] = r[i] / len * 3.0f;
    }
    for (int i = 0; i < 8; i++) out[5] = i ? out[5] * 7 + bits(m[i]) : bits(m[0]);
    double d = 1.0;
    for (int i = 1; i < 50; i++) d = d * 1.0625 - (double)i / 32.0;
    out[6] = bits((float)d);
    out[7] = (uint32_t)(int32_t)(items[3].f * 0.5f);

    uint64_t acc = 0x123456789ull; /* 64-bit arithmetic: carries, umull/smlal */
    int64_t sacc = -5;
    for (uint32_t i = 1; i < 2000; i++) {
        acc += (uint64_t)rng() * i;
        acc ^= acc >> 13;
        sacc += (int64_t)(int32_t)rng() * (int32_t)i;
    }
    out[8] = (uint32_t)acc, out[9] = (uint32_t)(acc >> 32), out[10] = (uint32_t)sacc, out[11] = (uint32_t)((uint64_t)sacc >> 32);

    uint32_t s = 0; /* 16- and 8-bit signed loads, across 3 MiB */
    for (uint32_t i = 0; i < 3 * 1024 * 1024 - 4; i += 4093) {
        mem[i] = (uint8_t)i;
        s = s * 5 + (uint32_t)(int32_t)(int8_t)mem[i] + (uint32_t)(int32_t) * (int16_t *)(mem + (i & ~1u));
    }
    out[12] = s;
    out[13] = 0;
    out[14] = compare_all(20000);
    out[15] = 0x600D600D;
}
#endif

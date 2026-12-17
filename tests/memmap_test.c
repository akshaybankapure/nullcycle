/* Host test for kernel/memmap.c against a page-by-page oracle in 128-bit arithmetic. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "memmap.h"

__extension__ typedef unsigned __int128 wide;

#define PAGE ((wide)MEMMAP_PAGE_SIZE)
#define MAX_ENTRIES 16
#define MAX_RANGES 64
#define G4 0x100000000ull

struct entry {
    uint64_t base, length;
    uint32_t type, extra;
};

static unsigned failures;

static void put32(unsigned char *p, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        p[i] = (unsigned char)(v >> (8 * i));
}

static void put64(unsigned char *p, uint64_t v)
{
    put32(p, (uint32_t)v);
    put32(p + 4, (uint32_t)(v >> 32));
}

/* Serialize entries; extra record bytes are filled with 0xA5 junk. */
static size_t encode(const struct entry *e, size_t n, unsigned char *buf)
{
    size_t off = 0;
    for (size_t i = 0; i < n; ++i) {
        put32(buf + off, 20 + e[i].extra);
        put64(buf + off + 4, e[i].base);
        put64(buf + off + 12, e[i].length);
        put32(buf + off + 20, e[i].type);
        memset(buf + off + 24, 0xA5, e[i].extra);
        off += 24 + e[i].extra;
    }
    return off;
}

static int page_usable(const struct entry *e, size_t n, wide page)
{
    wide limit = page + PAGE;
    for (size_t i = 0; i < n; ++i) {
        wide s = e[i].base, t = s + e[i].length;
        if (e[i].type != 1 && e[i].length && s < limit && page < t)
            return 0;
    }
    wide cursor = page;
    for (int progress = 1; progress && cursor < limit;) {
        progress = 0;
        for (size_t i = 0; i < n; ++i) {
            wide s = e[i].base, t = s + e[i].length;
            if (e[i].type == 1 && s <= cursor && cursor < t) {
                cursor = t;
                progress = 1;
            }
        }
    }
    return cursor >= limit;
}

static int cmp_wide(const void *a, const void *b)
{
    wide x = *(const wide *)a, y = *(const wide *)b;
    return (x > y) - (x < y);
}

/* Pages between consecutive floors and ceilings of all endpoints share membership,
 * so testing the first page of each segment covers it. */
static enum memmap_status oracle(const struct entry *e, size_t n, struct phys_range *out,
                                 size_t *count)
{
    wide points[4 * MAX_ENTRIES];
    size_t np = 0;
    *count = 0;
    for (size_t i = 0; i < n; ++i)
        if ((wide)e[i].base + e[i].length > (wide)UINT64_MAX)
            return MEMMAP_OVERFLOW;
    for (size_t i = 0; i < n; ++i) {
        if (!e[i].length)
            continue;
        wide ends[2] = {e[i].base, (wide)e[i].base + e[i].length};
        for (int k = 0; k < 2; ++k) {
            points[np++] = ends[k] / PAGE * PAGE;
            points[np++] = (ends[k] + PAGE - 1) / PAGE * PAGE;
        }
    }
    qsort(points, np, sizeof *points, cmp_wide);
    for (size_t k = 0; k + 1 < np; ++k) {
        if (points[k] == points[k + 1] || !page_usable(e, n, points[k]))
            continue;
        if (*count && out[*count - 1].end == points[k]) {
            out[*count - 1].end = (uint64_t)points[k + 1];
        } else {
            out[*count].start = (uint64_t)points[k];
            out[*count].end = (uint64_t)points[k + 1];
            ++*count;
        }
    }
    return MEMMAP_OK;
}

static void report(const char *name, enum memmap_status want, enum memmap_status got,
                   const struct phys_range *w, size_t wn, const struct phys_range *g, size_t gn)
{
    ++failures;
    fprintf(stderr, "FAIL %s: status want %d got %d\n", name, want, got);
    for (size_t i = 0; i < wn; ++i)
        fprintf(stderr, "  want [%#llx, %#llx)\n", (unsigned long long)w[i].start,
                (unsigned long long)w[i].end);
    for (size_t i = 0; i < gn; ++i)
        fprintf(stderr, "  got  [%#llx, %#llx)\n", (unsigned long long)g[i].start,
                (unsigned long long)g[i].end);
}

static void compare(const char *name, const struct entry *e, size_t n)
{
    unsigned char buf[MAX_ENTRIES * 64];
    struct phys_range want[MAX_RANGES], got[MAX_RANGES];
    size_t wn, gn;
    enum memmap_status ws = oracle(e, n, want, &wn);
    size_t len = encode(e, n, buf);
    enum memmap_status gs = n ? memmap_parse(buf, len, got, MAX_RANGES, &gn)
                              : memmap_parse(NULL, 0, got, MAX_RANGES, &gn);
    if (!n)
        ws = MEMMAP_ABSENT;
    if (ws != gs || wn != gn || memcmp(want, got, wn * sizeof *want) != 0)
        report(name, ws, gs, want, wn, got, gn);
}

static void expect(const char *name, const unsigned char *buf, size_t len, size_t capacity,
                   enum memmap_status want)
{
    struct phys_range got[MAX_RANGES];
    size_t gn = 99;
    enum memmap_status gs = memmap_parse(buf, len, got, capacity, &gn);
    if (gs != want || (want != MEMMAP_OK && gn != 0))
        report(name, want, gs, NULL, 0, got, gs == MEMMAP_OK ? gn : 0);
}

static void edge_cases(void)
{
    const struct entry nested[] = {
        {0x0, 0x100000, 1, 0}, {0x20000, 0x40000, 2, 0}, {0x30000, 0x1000, 3, 0}};
    const struct entry unaligned[] = {{0x800, 0x2000, 1, 0}, {0x5001, 0x1fff, 1, 0}};
    const struct entry adjacent_halves[] = {{0x0, 0x1800, 1, 0}, {0x1800, 0x1800, 1, 0}};
    const struct entry partial_reserve[] = {{0x0, 0x3000, 1, 0}, {0x1800, 0x100, 2, 0}};
    const struct entry crossing_4g[] = {
        {G4 - 0x3000, 0x6000, 1, 0}, {G4 - 0x800, 0x1000, 2, 0}, {G4 * 3, G4, 1, 0}};
    const struct entry top[] = {{UINT64_MAX - 0x2fff, 0x3000, 1, 0}};
    const struct entry wrap[] = {{0x0, 0x1000, 1, 0}, {UINT64_MAX - 0xfff, 0x1001, 2, 0}};
    const struct entry extra_bytes[] = {{0x0, 0x9f000, 1, 4}, {0x100000, 0x700000, 1, 13}};
    const struct entry zero_len[] = {{0x0, 0x2000, 1, 0}, {0x1000, 0, 2, 0}};
    const struct entry unknown_type[] = {{0x0, 0x4000, 1, 0}, {0x2000, 0x1000, 0xdead, 0}};
    const struct entry none_usable[] = {{0x0, 0x4000, 2, 0}};
    compare("nested reservations", nested, 3);
    compare("unaligned endpoints", unaligned, 2);
    compare("adjacent halves", adjacent_halves, 2);
    compare("partial reserve", partial_reserve, 2);
    compare("4 GiB crossing", crossing_4g, 3);
    compare("top of address space", top, 1);
    compare("64-bit wrap", wrap, 2);
    compare("extra record bytes", extra_bytes, 2);
    compare("zero length", zero_len, 2);
    compare("unknown type", unknown_type, 2);
    compare("no usable memory", none_usable, 1);
    compare("absent", NULL, 0);

    unsigned char buf[256];
    size_t len = encode(nested, 3, buf);
    for (size_t cut = 1; cut < 24; ++cut)
        expect("truncated tail", buf, len - cut, MAX_RANGES, MEMMAP_TRUNCATED);
    expect("empty slice", buf, 0, MAX_RANGES, MEMMAP_ABSENT);

    put32(buf, 19);
    expect("short record", buf, len, MAX_RANGES, MEMMAP_BAD_RECORD);
    put32(buf, 0xffffffffu);
    expect("huge record", buf, len, MAX_RANGES, MEMMAP_TRUNCATED);

    /* Usable ranges split by reserved holes, then too little capacity. */
    const struct entry holes[] = {
        {0x0, 0x10000, 1, 0}, {0x2000, 0x1000, 2, 0}, {0x6000, 0x1000, 2, 0}};
    len = encode(holes, 3, buf);
    expect("holes fit", buf, len, 3, MEMMAP_OK);
    expect("full on split", buf, len, 2, MEMMAP_FULL);
    expect("full on insert", buf, len, 0, MEMMAP_FULL);
    const struct entry disjoint[] = {{0x0, 0x1000, 1, 0}, {0x3000, 0x1000, 1, 0}};
    len = encode(disjoint, 2, buf);
    expect("full output array", buf, len, 1, MEMMAP_FULL);
}

static uint64_t state = 0x9e3779b97f4a7c15ull;

static uint64_t rnd(void)
{
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

/* Addresses cluster near page edges, 1 MiB, 4 GiB and 2^64 to hit boundary arithmetic. */
static uint64_t address(void)
{
    static const uint64_t anchors[] = {0, 0x100000, G4, G4 * 16, UINT64_MAX - 0xffff};
    uint64_t a = anchors[rnd() % 5] + (rnd() % 64) * 0x800;
    int64_t jitter = (int64_t)(rnd() % 9) - 4;
    return a + (uint64_t)jitter;
}

static void fuzz(unsigned cases)
{
    static const uint32_t types[] = {1, 1, 1, 2, 3, 4, 5, 7};
    for (unsigned c = 0; c < cases; ++c) {
        struct entry e[MAX_ENTRIES];
        size_t n = 1 + rnd() % 12;
        for (size_t i = 0; i < n; ++i) {
            e[i].base = address();
            e[i].length = rnd() % 8 == 0 ? 0 : (rnd() % 48) * 0x800 + rnd() % 3;
            if (rnd() % 64 == 0)
                e[i].length = UINT64_MAX - e[i].base + 1 + rnd() % 2;
            e[i].type = types[rnd() % 8];
            e[i].extra = (uint32_t)(rnd() % 9);
        }
        char name[32];
        snprintf(name, sizeof name, "fuzz case %u", c);
        compare(name, e, n);
        if (failures > 5)
            return;
    }
}

int main(void)
{
    edge_cases();
    fuzz(200000);
    if (failures) {
        fprintf(stderr, "%u failure(s)\n", failures);
        return 1;
    }
    puts("memmap: edge cases and 200000 fuzz cases match the oracle");
    return 0;
}

#include "multiboot.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum { PAGE = 4096, PAGES = 8, CASES = 4096 };
static uint8_t storage[1 + 32 * (MB_MAX_RECORDS + 1)];
static uint8_t *const map = storage + 1; /* deliberately unaligned */
static struct page_range ranges[MB_MAX_RECORDS];

static void put(uint8_t *p, uint64_t number, size_t bytes)
{
    for (size_t i = 0; i < bytes; ++i)
        p[i] = (uint8_t)(number >> (8 * i));
}

static size_t record(size_t offset, uint64_t start, uint64_t length, uint32_t type,
                     unsigned extra)
{
    uint8_t *p = map + offset;
    put(p, 20 + extra, 4);
    put(p + 4, start, 8);
    put(p + 12, length, 8);
    put(p + 20, type, 4);
    memset(p + 24, 0xa5, extra);
    return offset + 24 + extra;
}

static size_t parse(size_t bytes)
{
    return mb_ranges(map, bytes, ranges, MB_MAX_RECORDS);
}

static void edges(void)
{
    size_t n = record(0, 0, 2 * PAGE, 1, 3);
    assert(!mb_ranges(NULL, n, ranges, 1));
    assert(!mb_ranges(map, n, NULL, 1));
    assert(!mb_ranges(map, n, ranges, 0));
    for (size_t i = 0; i < n; ++i)
        assert(!parse(i));
    assert(!parse(n + 1));
    assert(parse(n) == 1 && ranges[0].end == 2 * PAGE);
    put(map, 19, 4);
    assert(!parse(n));
    put(map, UINT32_MAX, 4);
    assert(!parse(n));

    /* Adjacent fragments jointly cover a page. A one-byte gap breaks it. */
    n = record(0, 1, PAGE, 1, 1);
    n = record(n, PAGE + 1, PAGE - 1, 1, 0);
    assert(parse(n) == 1 && ranges[0].start == PAGE && ranges[0].end == 2 * PAGE);
    assert(!parse(record(25, PAGE + 2, PAGE - 2, 1, 0)));
    /* A late reservation can invalidate everything already emitted. */
    n = record(0, 0, PAGE, 1, 0);
    n = record(n, 2 * PAGE, PAGE, 1, 0);
    n = record(n, 4 * PAGE, PAGE, 1, 0);
    assert(!mb_ranges(map, n, ranges, 1));
    assert(!parse(n + 2));
    assert(!parse(record(n, 0, 5 * PAGE, 2, 0)));
    n = record(n, 0, 4 * PAGE, 2, 0);
    assert(mb_ranges(map, n, ranges, 1) == 1 && ranges[0].start == 4 * PAGE);

    n = record(0, 0, 5 * PAGE, 1, 0);
    n = record(n, PAGE + 1, 1, 99, 2);
    n = record(n, PAGE + 1, 1, 1, 0);
    assert(!mb_ranges(map, n, ranges, 1));
    assert(mb_ranges(map, n, ranges, 2) == 2);
    assert(ranges[0].start == 0 && ranges[0].end == PAGE);
    assert(ranges[1].start == 2 * PAGE && ranges[1].end == 5 * PAGE);
    assert(!parse(record(n, UINT64_MAX, 1, 1, 0)));
    assert(!parse(record(0, UINT64_MAX - 5, 5, 1, 0)));
    assert(parse(record(0, UINT64_MAX - 8191, 8191, 1, 0)) == 1);
    assert(ranges[0].end == UINT64_MAX - 4095);
    uint64_t boundary = UINT64_C(1) << 32;
    n = record(0, boundary + 10, PAGE - 10, 1, 7);
    n = record(n, boundary - PAGE, PAGE + 10, 1, 0);
    assert(parse(n) == 1 && ranges[0].start == boundary - PAGE);
    assert(ranges[0].end == boundary + PAGE);
    n = 0;
    for (unsigned i = 0; i < MB_MAX_RECORDS; ++i)
        n = record(n, 2 * i * PAGE, PAGE, 1, 0);
    assert(parse(n) == MB_MAX_RECORDS);
    assert(!parse(record(n, 0, 0, 2, 0)));
}

static uint32_t random32(void)
{
    static uint32_t seed = 0x4e430001;
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

static void oracle(void)
{
    /* Independent byte-level union, with any reservation overriding RAM. */
    uint8_t coverage[PAGES * PAGE];
    for (unsigned trial = 0; trial < CASES; ++trial) {
        memset(coverage, 0, sizeof coverage);
        size_t n = 0;
        unsigned entries = 1 + random32() % 15;
        size_t cursor = 0;
        for (unsigned i = 0; i < entries; ++i) {
            size_t start = random32() % sizeof coverage;
            size_t len = random32() % (sizeof coverage - start + 1);
            if (trial % 2 == 0) {
                if (cursor >= sizeof coverage)
                    break;
                start = cursor;
                len = random32() % (2 * PAGE);
                if (len > sizeof coverage - start)
                    len = sizeof coverage - start;
                cursor = start + len + (random32() & 1);
            }
            unsigned type = random32() % 4 ? 1 : 2;
            n = record(n, start, len, type, random32() % 8);
            for (size_t j = start; j < start + len; ++j)
                coverage[j] |= type;
        }
        size_t count = parse(n);
        unsigned mask = 0;
        for (size_t i = 0; i < count; ++i) {
            struct page_range r = ranges[i];
            assert(r.start < r.end && r.end <= sizeof coverage);
            assert(!(r.start % PAGE) && !(r.end % PAGE));
            assert(!i || ranges[i-1].end < r.start);
            for (size_t j = r.start; j < r.end; j += PAGE)
                mask |= 1u << (j / PAGE);
        }
        for (size_t p = 0; p < PAGES; ++p) {
            size_t j = p * PAGE;
            while (j < (p + 1) * PAGE && coverage[j] == 1)
                ++j;
            assert(((mask >> p) & 1u) == (j == (p + 1) * PAGE));
        }
    }
}

static void benchmark(void)
{
    const unsigned sizes[] = {16, 512, 4096, 65536};
    printf("Fixed output buffer: %zu bytes. One bit per 4 KiB frame:\n", sizeof ranges);
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; ++i) {
        uint64_t span = (uint64_t)sizes[i] << 20;
        assert(parse(record(0, 0, span, 1, 0)) == 1 && ranges[0].end == span);
        size_t bitmap = (size_t)(span / PAGE / 8);
        printf("%u MiB: %zu bytes, bitmap/buffer %.2fx\n",
               sizes[i], bitmap, (double)bitmap / sizeof ranges);
    }

    const unsigned counts[] = {1, 8, 32, MB_MAX_RECORDS};
    for (size_t i = 0; i < sizeof counts / sizeof counts[0]; ++i) {
        unsigned count = counts[i];
        unsigned repetitions = 262144 / count;
        for (unsigned reverse = 0; reverse < 2; ++reverse) {
            size_t n = 0;
            for (unsigned j = 0; j < count; ++j) {
                unsigned k = reverse ? count - j - 1 : j;
                n = record(n, k * PAGE * 2, PAGE, 1, 0);
            }
            assert(parse(n) == count);
            for (unsigned j = 0; j < count; ++j)
                assert(ranges[j].start == j * PAGE * 2 && ranges[j].end == (2*j+1) * PAGE);
            clock_t start = clock();
            size_t total = 0;
            for (unsigned j = 0; j < repetitions; ++j)
                total += parse(n);
            clock_t stop = clock();
            assert(start != (clock_t)-1 && stop > start && total == count * repetitions);
            printf("%u %s %.2f ns/map\n", count, reverse ? "reverse" : "ordered",
                   1e9 * (stop - start) / CLOCKS_PER_SEC / repetitions);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--bench")) {
        benchmark();
        return 0;
    }
    edges();
    oracle();
    printf("PASS edge cases and %u deterministic byte-oracle maps\n", CASES);
    return 0;
}

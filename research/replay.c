/* Host-only, read-only frame eligibility experiment. No allocation decisions. */
#define _POSIX_C_SOURCE 200809L
#include "policy.h"
#include "multiboot.h"
#include <assert.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { FRAMES = 512, PAGE = 4096, RUNS = 32, CLASSES = 3, TRAIN = 512,
       TEST = 2048, PAIRS = 21 };
enum strategy { SEARCH, BITMAP, CUTOFF, RESCORE, CACHED, STRATEGIES };
static const char *const names[] = {"search", "bitmap", "cutoff", "rescore", "cached"};
static const unsigned lengths[CLASSES] = {4, 32, 512};
static struct page_range runs[RUNS];
static uint8_t truth[FRAMES];
static uint16_t queries[TEST][FRAMES];
static unsigned order[TEST * CLASSES];
static struct observation calibration[CLASSES][2];
static unsigned char table[CLASSES];

/* Units: ns/batch, unavailable, scratch bytes, setup ns/batch, queries/s.
 * Run-time dispatch is already included in latency and throughput. */
static const struct profile goals = {
    .scale = {2000, 1, 64, 1000, 250000000},
    .weight = {45, 0, 10, 5, 40},
    .required = 1u << MEMORY, .limit = {[MEMORY] = 64}
};

static uint32_t seed = 0x4e430002;

static uint32_t random32(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

static uint64_t now(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t))
        abort();
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static void shuffle(unsigned *a, unsigned n)
{
    while (n > 1) {
        unsigned j = random32() % n;
        unsigned tmp = a[--n];
        a[n] = a[j];
        a[j] = tmp;
    }
}

/* Every run lies in a disjoint 16-page slot. Occupancy is 50 percent.
 * Each timed batch starts without a bitmap, even on consecutive calls. */
static void prepare(unsigned count)
{
    memset(truth, 0, sizeof truth);
    for (unsigned i = 0; i < RUNS; ++i) {
        unsigned first = 16*i + random32() % 8;
        runs[i] = (struct page_range){first * PAGE, (first + 8) * PAGE};
        memset(truth + first, 1, 8);
    }
    for (unsigned i = 0; i < count; ++i)
        for (unsigned j = 0; j < FRAMES; ++j)
            queries[i][j] = random32() % FRAMES;
    for (unsigned i = 0; i < count * CLASSES; ++i)
        order[i] = i;
    shuffle(order, count * CLASSES);
}

static void search(const uint16_t *q, unsigned n, uint8_t *out)
{
    for (unsigned i = 0; i < n; ++i) {
        uint64_t address = q[i] * PAGE;
        unsigned lo = 0, hi = RUNS;
        while (lo < hi) {
            unsigned mid = (lo + hi) / 2;
            if (runs[mid].end <= address)
                lo = mid + 1;
            else
                hi = mid;
        }
        out[i] = lo < RUNS && runs[lo].start <= address;
    }
}

static void bitmap(const uint16_t *q, unsigned n, uint8_t *out)
{
    uint64_t bits[FRAMES / 64] = {0};
    for (unsigned i = 0; i < RUNS; ++i) {
        for (unsigned f = runs[i].start / PAGE; f < runs[i].end / PAGE; ++f)
            bits[f / 64] |= UINT64_C(1) << (f % 64);
    }
    for (unsigned i = 0; i < n; ++i)
        out[i] = (bits[q[i] / 64] >> (q[i] % 64)) & 1;
}

static int compare(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

/* Each batch is independent. The snapshot belongs to the caller. */
static unsigned select_method(enum strategy how, unsigned c)
{
    switch (how) {
    case SEARCH: case BITMAP: return how;
    /* Fixed crossover learned in the separate seed-1729 pilot. */
    case CUTOFF: return lengths[c] >= 32 ? BITMAP : SEARCH;
    case CACHED: return table[c];
    case RESCORE: return choose(&goals, calibration[c], 2, 2, 1, 0, 0);
    default: abort();
    }
}

static void run(enum strategy how, unsigned count, struct observation result[CLASSES])
{
    static uint64_t samples[CLASSES][TEST];
    unsigned peak[CLASSES] = {0};
    uint64_t sum[CLASSES] = {0};
    uint8_t out[FRAMES];
    for (unsigned k = 0; k < CLASSES * count; ++k) {
        unsigned key = order[k], c = key % CLASSES, i = key / CLASSES;
        unsigned n = lengths[c];
        const uint16_t *q = queries[i];
        uint64_t start = now();
        unsigned method = select_method(how, c);
        if (method == BITMAP)
            bitmap(q, n, out);
        else if (method == SEARCH)
            search(q, n, out);
        else
            abort();
        uint64_t dt = now() - start;
        samples[c][i] = dt;
        sum[c] += dt;
        if (method == BITMAP)
            peak[c] = FRAMES / 8;
        for (unsigned j = 0; j < n; ++j)
            if (out[j] != truth[q[j]])
                abort();
    }
    for (unsigned c = 0; c < CLASSES; ++c) {
        qsort(samples[c], count, sizeof(uint64_t), compare);
        unsigned rank = (99 * count + 99) / 100;
        result[c] = (struct observation){
            .value = {samples[c][rank - 1], NAN, peak[c], 0,
                      1e9 * count * lengths[c] / sum[c]}, .valid = true
        };
    }
}

int main(void)
{
    puts("pair,policy,queries,p99_ns,scratch_bytes,setup_ns_per_batch,queries_per_s,score,choice");
    for (unsigned pair = 1; pair <= PAIRS; ++pair) {
        prepare(TRAIN);
        struct observation observed[CLASSES];
        uint64_t start = now();
        for (unsigned pass = 0; pass < 2; ++pass) {
            unsigned method = pass ^ (pair & 1);
            run(method, TRAIN, observed);
            for (unsigned c = 0; c < CLASSES; ++c)
                calibration[c][method] = observed[c];
        }
        uint64_t fit = now() - start;
        for (unsigned c = 0; c < CLASSES; ++c) {
            table[c] = select_method(RESCORE, c);
            assert(table[c] < 2);
        }
        uint64_t fit_cached = now() - start;
        prepare(TEST);
        unsigned sequence[] = {SEARCH, BITMAP, CUTOFF, RESCORE, CACHED};
        shuffle(sequence, STRATEGIES);
        for (unsigned j = 0; j < STRATEGIES; ++j) {
            unsigned how = sequence[j];
            run(how, TEST, observed);
            uint64_t setup = how == CACHED ? fit_cached : how == RESCORE ? fit : 0;
            for (unsigned c = 0; c < CLASSES; ++c) {
                double score;
                double *v = observed[c].value;
                v[OVERHEAD] = (double)setup / (CLASSES * TEST);
                if (!objective(&goals, &observed[c], &score))
                    abort();
                printf("%u,%s,%u,%.0f,%.0f,%.6f,%.3f,%.9f,%s\n", pair, names[how],
                       lengths[c], v[LATENCY], v[MEMORY], v[OVERHEAD], v[THROUGHPUT],
                       score, names[select_method(how, c)]);
            }
        }
    }
}

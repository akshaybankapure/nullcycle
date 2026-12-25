/* Native host experiment. No graphics driver or AI runtime is linked to the OS. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { W = 1920, H = 1080, LAYERS = 2, SIDE = 4096, ROWS = 256,
       SLICES = SIDE / ROWS, FULL = 0, BOX, SPLIT, METHODS };
struct rect { int x, y, w, h; };
struct scene { unsigned background; struct rect layer[LAYERS]; };
struct buffer { uint32_t pixels[H][W]; struct scene last; };

static struct buffer buffers[METHODS][2];
static uint32_t base[H][W];
static int8_t weights[SIDE][SIDE], input[SIDE];
static int32_t result[2][SIDE];
static uint32_t seed = 1729;

static unsigned random32(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

static uint64_t ns(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t))
        exit(EXIT_FAILURE);
    return (uint64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

/* All rectangles are in bounds. Retain history for each physical back buffer. */
static struct scene scene_at(unsigned frame)
{
    int t = frame % 128;
    if (t >= 96)
        t = 96; /* static interval */
    struct scene s = {1 + frame / 128, {
        {t * 13, 48 + 4 * t, 480, 300},
        {W - 192 - 8 * t, H - 120 - 4 * t, 192, 120}
    }};
    return s;
}

static size_t restore(struct buffer *b, struct rect r)
{
    for (int y = r.y; y < r.y + r.h; ++y)
        memcpy(&b->pixels[y][r.x], &base[y][r.x], r.w * sizeof(uint32_t));
    return (size_t)r.w * r.h;
}

static struct rect bounds(struct rect a, struct rect b)
{
    int x = a.x < b.x ? a.x : b.x, y = a.y < b.y ? a.y : b.y;
    int right = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    int bottom = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    return (struct rect){x, y, right - x, bottom - y};
}

/* Restore old footprints, then composite all current layers in paint order.
 * Count only destination pixel stores, including rewrites on overlaps. */
static size_t compose(struct buffer *b, const struct scene *s, int method)
{
    size_t stores = 0;
    if (method == FULL || b->last.background != s->background) {
        stores = restore(b, (struct rect){0, 0, W, H});
    } else {
        if (!memcmp(b->last.layer, s->layer, sizeof s->layer))
            return 0;
        if (method == BOX)
            stores = restore(b, bounds(b->last.layer[0], b->last.layer[1]));
        else
            for (unsigned k = 0; k < LAYERS; ++k)
                stores += restore(b, b->last.layer[k]);
    }
    for (unsigned k = 0; k < LAYERS; ++k) {
        struct rect r = s->layer[k];
        uint32_t tint = k ? 0x40bc90 : 0x7286d8;
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x) {
                uint32_t p = b->pixels[y][x];
                /* Per-channel floor of (background + tint) / 2. */
                b->pixels[y][x] = (p & tint) + (((p ^ tint) & 0xfefefe) >> 1);
            }
        stores += (size_t)r.w * r.h;
    }
    b->last = *s;
    return stores;
}

/* Exact int8 matrix-vector projection. One slice owns complete output rows. */
static void project(int32_t *out, int begin, int end)
{
    for (int i = begin; i < end; ++i) {
        int32_t sum = 0;
        for (int j = 0; j < SIDE; ++j)
            sum += weights[i][j] * input[j];
        out[i] = sum;
    }
}

static void projection_oracle(void)
{
    for (int i = 0; i < SIDE; ++i) {
        int64_t sum = 0;
        for (int j = 0; j < SIDE; ++j)
            sum += (int64_t)weights[i][j] * input[j];
        assert(sum == result[0][i]);
    }
}

int main(int argc, char **argv)
{
    int check = argc == 2 && !strcmp(argv[1], "--check");
    if (!check && argc != 1)
        return 2;
    for (int i = 0; i < SIDE; ++i)
        for (int j = 0; j < SIDE; ++j)
            weights[i][j] = (int)(random32() % 255) - 127;
    if (!check) {
        printf("frame,full_ns,box_ns,split_ns,full_px,box_px,split_px,whole_ns");
        for (int s = 0; s < SLICES; ++s)
            printf(",s%d_ns", s);
        puts("");
    }
    for (unsigned frame = 0; frame < (check ? 132u : 1088u); ++frame) {
        struct scene scene = scene_at(frame);
        if (frame % 128 == 0)
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                    base[y][x] = random32() & 0xffffff;
        unsigned first = random32() % METHODS;
        size_t pixels[METHODS];
        uint64_t ui[METHODS];
        for (unsigned k = 0; k < METHODS; ++k) {
            unsigned m = (first + k) % METHODS;
            uint64_t start = ns();
            pixels[m] = compose(&buffers[m][frame % 2], &scene, m);
            ui[m] = ns() - start;
        }
        for (unsigned m = 1; m < METHODS; ++m)
            assert(!memcmp(buffers[0][frame % 2].pixels, buffers[m][frame % 2].pixels,
                           sizeof buffers[0][0].pixels));
        if (frame % 128 >= 98)
            assert(pixels[BOX] == 0 && pixels[SPLIT] == 0);
        if (frame % 128 < 2)
            assert(pixels[BOX] == pixels[FULL] && pixels[SPLIT] == pixels[FULL]);
        if (check && frame > 2)
            continue;
        for (int i = 0; i < SIDE; ++i)
            input[i] = (int)(random32() % 255) - 127;
        uint64_t whole = 0, slice[SLICES];
        for (int pass = 0; pass < 2; ++pass) {
            if (pass == (int)(frame % 2)) {
                uint64_t start = ns();
                project(result[0], 0, SIDE);
                whole = ns() - start;
            } else {
                for (int s = 0; s < SLICES; ++s) {
                    uint64_t start = ns();
                    project(result[1], s * ROWS, (s + 1) * ROWS);
                    slice[s] = ns() - start;
                }
            }
        }
        assert(!memcmp(result[0], result[1], sizeof result[0]));
        if (frame < 3)
            projection_oracle();
        if (!check) {
            printf("%u", frame);
            for (unsigned i = 0; i < METHODS; ++i)
                printf(",%" PRIu64, ui[i]);
            for (unsigned i = 0; i < METHODS; ++i)
                printf(",%zu", pixels[i]);
            printf(",%" PRIu64, whole);
            for (int s = 0; s < SLICES; ++s)
                printf(",%" PRIu64, slice[s]);
            puts("");
        }
    }
    if (check)
        puts("PASS double-buffer redraw, overlap, idle, invalidation and int8 projection");
}

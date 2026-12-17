#include "memmap.h"

#define RECORD_MIN 20u
#define TYPE_USABLE 1u
#define PAGE_MASK ((uint64_t)MEMMAP_PAGE_SIZE - 1)

struct record {
    uint64_t base;
    uint64_t length;
    uint32_t type;
};

static uint32_t read32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
           (uint32_t)p[3] << 24;
}

static uint64_t read64(const unsigned char *p)
{
    return (uint64_t)read32(p) | (uint64_t)read32(p + 4) << 32;
}

/* Decode the record at *offset and advance past it. Caller ensures offset < length. */
static enum memmap_status next_record(const unsigned char *bytes, size_t length,
                                      size_t *offset, struct record *r)
{
    size_t remaining = length - *offset;
    if (remaining < 4)
        return MEMMAP_TRUNCATED;
    uint32_t size = read32(bytes + *offset);
    if (size < RECORD_MIN)
        return MEMMAP_BAD_RECORD;
    if (size > remaining - 4)
        return MEMMAP_TRUNCATED;
    const unsigned char *p = bytes + *offset + 4;
    r->base = read64(p);
    r->length = read64(p + 8);
    r->type = read32(p + 16);
    if (r->length > UINT64_MAX - r->base)
        return MEMMAP_OVERFLOW;
    *offset += 4 + (size_t)size;
    return MEMMAP_OK;
}

static void shift_right(struct phys_range *out, size_t from, size_t n)
{
    for (size_t k = n; k > from; --k)
        out[k] = out[k - 1];
}

static void shift_left(struct phys_range *out, size_t to, size_t from, size_t n)
{
    while (from < n)
        out[to++] = out[from++];
}

/* Union [s, e) into the set, merging overlapping and touching ranges. */
static enum memmap_status add(struct phys_range *out, size_t *n, size_t capacity,
                              uint64_t s, uint64_t e)
{
    size_t i = 0;
    while (i < *n && out[i].end < s)
        ++i;
    size_t j = i;
    while (j < *n && out[j].start <= e) {
        if (out[j].start < s)
            s = out[j].start;
        if (out[j].end > e)
            e = out[j].end;
        ++j;
    }
    if (j == i) {
        if (*n == capacity)
            return MEMMAP_FULL;
        shift_right(out, i, *n);
        ++*n;
    } else {
        shift_left(out, i + 1, j, *n);
        *n -= j - i - 1;
    }
    out[i].start = s;
    out[i].end = e;
    return MEMMAP_OK;
}

/* Remove [s, e) from the set, splitting a range when needed. */
static enum memmap_status subtract(struct phys_range *out, size_t *n, size_t capacity,
                                   uint64_t s, uint64_t e)
{
    size_t i = 0;
    while (i < *n && out[i].end <= s)
        ++i;
    while (i < *n && out[i].start < e) {
        int left = out[i].start < s;
        int right = out[i].end > e;
        if (left && right) {
            if (*n == capacity)
                return MEMMAP_FULL;
            shift_right(out, i + 1, *n);
            ++*n;
            out[i + 1].start = e;
            out[i + 1].end = out[i].end;
            out[i].end = s;
            return MEMMAP_OK;
        }
        if (left) {
            out[i].end = s;
            ++i;
        } else if (right) {
            out[i].start = e;
            return MEMMAP_OK;
        } else {
            shift_left(out, i, i + 1, *n);
            --*n;
        }
    }
    return MEMMAP_OK;
}

/* Keep only whole pages. Gaps between raw ranges keep rounded ranges non-adjacent. */
static size_t round_inward(struct phys_range *out, size_t n)
{
    size_t kept = 0;
    for (size_t i = 0; i < n; ++i) {
        if (out[i].start > UINT64_MAX - PAGE_MASK)
            continue;
        uint64_t s = (out[i].start + PAGE_MASK) & ~PAGE_MASK;
        uint64_t e = out[i].end & ~PAGE_MASK;
        if (s < e) {
            out[kept].start = s;
            out[kept].end = e;
            ++kept;
        }
    }
    return kept;
}

/* One pass applying records of the selected kind. Records were validated by pass 0. */
static enum memmap_status apply(const unsigned char *bytes, size_t length, int usable,
                                struct phys_range *out, size_t capacity, size_t *n)
{
    size_t offset = 0;
    while (offset < length) {
        struct record r;
        enum memmap_status status = next_record(bytes, length, &offset, &r);
        if (status != MEMMAP_OK)
            return status;
        if (r.length == 0 || (r.type == TYPE_USABLE) != usable)
            continue;
        status = usable ? add(out, n, capacity, r.base, r.base + r.length)
                        : subtract(out, n, capacity, r.base, r.base + r.length);
        if (status != MEMMAP_OK)
            return status;
    }
    return MEMMAP_OK;
}

enum memmap_status memmap_parse(const unsigned char *bytes, size_t length,
                                struct phys_range *out, size_t capacity,
                                size_t *count)
{
    *count = 0;
    if (bytes == NULL || length == 0)
        return MEMMAP_ABSENT;

    size_t offset = 0;
    while (offset < length) {
        struct record r;
        enum memmap_status status = next_record(bytes, length, &offset, &r);
        if (status != MEMMAP_OK)
            return status;
    }

    size_t n = 0;
    enum memmap_status status = apply(bytes, length, 1, out, capacity, &n);
    if (status == MEMMAP_OK)
        status = apply(bytes, length, 0, out, capacity, &n);
    if (status != MEMMAP_OK)
        return status;
    *count = round_inward(out, n);
    return MEMMAP_OK;
}

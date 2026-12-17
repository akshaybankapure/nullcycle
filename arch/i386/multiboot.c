#include "multiboot.h"

#define PAGE_MASK UINT64_C(4095)

static uint32_t read32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t read64(const uint8_t *p)
{
    return read32(p) | (uint64_t)read32(p + 4) << 32;
}

/* Round only after merging adjacent byte coverage. */
static int emit(struct page_range *out, size_t capacity, size_t *count,
                uint64_t begin, uint64_t end)
{
    end &= ~PAGE_MASK;
    if (begin >= end)
        return 1;
    /* begin is below an aligned end, so addition cannot wrap. */
    begin = (begin + PAGE_MASK) & ~PAGE_MASK;
    if (begin < end) {
        if (*count == capacity)
            return 0;
        out[(*count)++] = (struct page_range){begin, end};
    }
    return 1;
}

size_t mb_ranges(const uint8_t *map, size_t bytes, struct page_range *out, size_t capacity)
{
    if (!map || !bytes || !out || !capacity)
        return 0;

    /* Ordered, disjoint records can be merged during validation. An overlap,
     * out-of-order record or full buffer invalidates the provisional result. */
    size_t records = 0, count = 0;
    uint64_t previous_end = 0, run = 0, limit = 0;
    int ordered = 1;
    for (size_t i = 0; i < bytes; ) {
        if (++records > MB_MAX_RECORDS || bytes - i < 4)
            return 0;
        uint32_t size = read32(map + i);
        if (size < 20 || size > bytes - i - 4)
            return 0;
        uint64_t start = read64(map + i + 4);
        uint64_t length = read64(map + i + 12);
        if (length > UINT64_MAX - start)
            return 0;
        if (start < previous_end)
            ordered = 0;
        previous_end = start + length;
        if (ordered && length && read32(map + i + 20) == 1) {
            if (start != limit) {
                ordered = emit(out, capacity, &count, run, limit);
                run = start;
            }
            limit = previous_end;
        }
        i += (size_t)size + 4;
    }

    if (ordered)
        return emit(out, capacity, &count, run, limit) ? count : 0;

    /* Between consecutive endpoints coverage is constant. Sweep without
     * sorting the loader's memory or allocating an array of endpoints. */
    count = 0;
    int active = 0;
    for (uint64_t pos = 0; ; ) {
        uint64_t next = UINT64_MAX;
        int available = 0, reserved = 0;
        for (size_t i = 0; i < bytes; i += (size_t)read32(map + i) + 4) {
            const uint8_t *p = map + i;
            uint64_t start = read64(p + 4);
            uint64_t end = start + read64(p + 12);
            if (start > pos) {
                if (start < next)
                    next = start;
            } else if (end > pos) {
                if (end < next)
                    next = end;
                if (read32(p + 20) == 1)
                    available = 1;
                else
                    reserved = 1;
            }
        }

        /* Merge byte coverage before rounding inward to whole pages. */
        if (available && !reserved) {
            if (!active)
                run = pos;
            active = 1;
        } else if (active) {
            if (!emit(out, capacity, &count, run, pos))
                return 0;
            active = 0;
        }
        if (pos == UINT64_MAX)
            return count;
        pos = next;
    }
}

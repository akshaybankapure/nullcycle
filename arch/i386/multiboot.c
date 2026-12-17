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

size_t mb_ranges(const uint8_t *map, size_t bytes, struct page_range *out, size_t capacity)
{
    if (!map || !bytes || !out || !capacity)
        return 0;

    /* The size word excludes itself. Validate the entire slice before use. */
    size_t records = 0;
    for (size_t i = 0; i < bytes; ) {
        if (++records > MB_MAX_RECORDS || bytes - i < 4)
            return 0;
        uint32_t size = read32(map + i);
        if (size < 20 || size > bytes - i - 4)
            return 0;
        if (read64(map + i + 12) > UINT64_MAX - read64(map + i + 4))
            return 0;
        i += (size_t)size + 4;
    }

    /* Between consecutive endpoints coverage is constant. Sweep without
     * sorting the loader's memory or allocating an array of endpoints. */
    size_t count = 0;
    uint64_t run = 0;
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
            uint64_t end = pos & ~PAGE_MASK;
            if (run < end) {
                /* end is page aligned, so run + PAGE_MASK cannot wrap. */
                uint64_t start = (run + PAGE_MASK) & ~PAGE_MASK;
                if (start < end) {
                    if (count == capacity)
                        return 0;
                    out[count++] = (struct page_range){start, end};
                }
            }
            active = 0;
        }
        if (pos == UINT64_MAX)
            return count;
        pos = next;
    }
}

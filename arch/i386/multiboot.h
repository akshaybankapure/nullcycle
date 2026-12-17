#ifndef NULLCYCLE_MULTIBOOT_H
#define NULLCYCLE_MULTIBOOT_H

#include <stddef.h>
#include <stdint.h>

#define MB_MAX_RECORDS 128u

/* Physical byte addresses, end exclusive. These can exceed 32 bits. */
struct page_range {
    uint64_t start;
    uint64_t end;
};

/* The caller supplies an immutable readable slice and disjoint writable output.
 * A zero result means nothing may be used, even if output was partially written.
 * Firmware availability alone does not establish allocator ownership. */
size_t mb_ranges(const uint8_t *map, size_t bytes, struct page_range *out, size_t capacity);

#endif

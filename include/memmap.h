#ifndef NULLCYCLE_MEMMAP_H
#define NULLCYCLE_MEMMAP_H

#include <stddef.h>
#include <stdint.h>

#define MEMMAP_PAGE_SIZE 4096u

/* Half-open physical address range. Not a pointer. */
struct phys_range {
    uint64_t start;
    uint64_t end;
};

enum memmap_status {
    MEMMAP_OK = 0,
    MEMMAP_ABSENT,     /* no bytes supplied */
    MEMMAP_TRUNCATED,  /* trailing bytes shorter than the declared record */
    MEMMAP_BAD_RECORD, /* record size below the 20 bytes Multiboot defines */
    MEMMAP_OVERFLOW,   /* base + length does not fit below 2^64 */
    MEMMAP_FULL        /* capacity cannot hold an intermediate or final range */
};

/*
 * Parse Multiboot v1 memory-map bytes into sorted, disjoint, non-adjacent
 * page-aligned ranges that are usable (type 1) and overlap no other type.
 * Reads only bytes[0, length). Work is O(records * capacity), no allocation.
 * Any failure stores 0 in *count and leaves out[] unspecified.
 */
enum memmap_status memmap_parse(const unsigned char *bytes, size_t length,
                                struct phys_range *out, size_t capacity,
                                size_t *count);

#endif

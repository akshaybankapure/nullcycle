#ifndef NULLCYCLE_CONSOLE_H
#define NULLCYCLE_CONSOLE_H

#include <stddef.h>
#include <stdint.h>

struct efi_system_table;

/* 32-bit pixels, stride in pixels. A null base means serial output only. */
struct framebuffer {
    volatile uint32_t *base;
    uint32_t width, height, stride;
};

void console_init(struct framebuffer screen, const struct efi_system_table *system);
void console_row(uint32_t row, const char *text, size_t length);

#endif

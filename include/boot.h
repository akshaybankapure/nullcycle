#ifndef NULLCYCLE_BOOT_H
#define NULLCYCLE_BOOT_H

#include <stddef.h>

void platform_write(const char *message, size_t length);
void kernel_main(void);

#endif

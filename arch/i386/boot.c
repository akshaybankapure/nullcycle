#include <stdint.h>
#include "boot.h"

/* QEMU's ISA debug console. No firmware calls, polling or buffering. */
void platform_write(const char *message, size_t length)
{
    /* entry.S clears DF. Consume precisely the bytes provided by the caller. */
    __asm__ volatile ("rep outsb"
                      : "+S" (message), "+c" (length)
                      : "d" ((uint16_t)0xe9)
                      : "memory");
}

void i386_boot(uint32_t magic, uint32_t info_address)
{
    if (magic != 0x2badb002u || info_address == 0) {
        static const char failure[] = "NullCycle: invalid handoff\n";
        platform_write(failure, sizeof failure - 1);
        return;
    }
    /* The address is untrusted. M1 never dereferences it. */
    kernel_main();
}

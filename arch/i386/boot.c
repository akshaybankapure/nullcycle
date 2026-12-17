#include <stdint.h>
#include "boot.h"
#include "cpu.h"

/* QEMU's ISA debug console. No firmware calls, polling or buffering. */
void platform_write(const char *message)
{
    while (*message != '\0') {
        __asm__ volatile ("outb %0, $0xe9" : : "a" (*message));
        ++message;
    }
}

void i386_boot(uint32_t magic, uint32_t info_address)
{
    i386_cpu_init();
    if (magic != 0x2badb002u || info_address == 0) {
        platform_write("NullCycle: invalid handoff\n");
        return;
    }
    /* The address is untrusted. M1 never dereferences it. */
    kernel_main();
}

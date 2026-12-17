#include <stdint.h>
#include "boot.h"

/* Legacy PC contract: color VGA text mode, page zero. One bounded status row. */
static volatile uint16_t *const row = (volatile uint16_t *)0xb8000;

void platform_write(const char *message, size_t length)
{
    size_t i = 0;
    for (; i < length && i < 80; ++i)
        row[i] = 0x0f00u | (uint8_t)message[i];
    for (; i < 80; ++i)
        row[i] = 0x0f20u;
}

static void hex_at(unsigned column, uint32_t value, unsigned digits)
{
    while (digits) {
        row[column + --digits] = 0x0c00u | "0123456789ABCDEF"[value & 15u];
        value >>= 4;
    }
}

/* entry.S supplies the same first three words with or without a CPU error. */
void i386_fault(const uint32_t *frame)
{
    static const char message[] = "NullCycle: fault 00 EIP=00000000 ERR=00000000";
    platform_write(message, sizeof message - 1);
    hex_at(17, frame[0], 2);
    hex_at(24, frame[2], 8);
    hex_at(37, frame[1], 8);
}

void i386_boot(uint32_t magic, uint32_t info_address)
{
    if (magic != 0x2badb002u || info_address == 0) {
        static const char failure[] = "NullCycle: invalid handoff";
        platform_write(failure, sizeof failure - 1);
        return;
    }
    /* A nonzero pointer is still untrusted. Do not dereference it. */
    kernel_main();
}

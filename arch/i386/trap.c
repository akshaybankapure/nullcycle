#include <stdint.h>
#include "boot.h"
#include "cpu.h"

#define VECTORS 32
#define INTERRUPT_GATE 0x8e /* present, ring 0, 32-bit, clears IF */

struct idt_gate {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t zero;
    uint8_t flags;
    uint16_t offset_high;
};

struct trap_frame {
    uint32_t vector;
    uint32_t error;
    uint32_t eip;
    uint32_t cs;
    uint32_t eflags;
};

extern const uint32_t i386_trap_stubs[VECTORS];
void i386_load_gdt(void);
void i386_trap(const struct trap_frame *frame);

static struct idt_gate idt[VECTORS];
static volatile int trap_active;

void i386_cpu_init(void)
{
    i386_load_gdt();
    for (int v = 0; v < VECTORS; ++v) {
        uint32_t stub = i386_trap_stubs[v];
        idt[v].offset_low = (uint16_t)stub;
        idt[v].selector = KERNEL_CODE;
        idt[v].zero = 0;
        idt[v].flags = INTERRUPT_GATE;
        idt[v].offset_high = (uint16_t)(stub >> 16);
    }
    struct {
        uint16_t limit;
        uint32_t base;
    } __attribute__((packed)) pointer = {sizeof idt - 1, (uint32_t)idt};
    trap_active = 0;
    __asm__ volatile ("lidt %0" : : "m" (pointer));
}

static char *put_hex(char *p, uint32_t value)
{
    *p++ = '0';
    *p++ = 'x';
    for (int shift = 28; shift >= 0; shift -= 4)
        *p++ = "0123456789abcdef"[(value >> shift) & 0xf];
    return p;
}

static char *put_text(char *p, const char *text)
{
    while (*text != '\0')
        *p++ = *text++;
    return p;
}

/* A fault while reporting halts silently rather than recursing on the same stack. */
void i386_trap(const struct trap_frame *frame)
{
    if (trap_active)
        return;
    trap_active = 1;

    char line[64];
    char *p = put_text(line, "NullCycle: exception ");
    if (frame->vector >= 10)
        *p++ = (char)('0' + frame->vector / 10);
    *p++ = (char)('0' + frame->vector % 10);
    p = put_hex(put_text(p, " error "), frame->error);
    p = put_hex(put_text(p, " eip "), frame->eip);
    *p++ = '\n';
    *p = '\0';
    platform_write(line);
}

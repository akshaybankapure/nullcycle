#include "port.h"

/* Firmware chooses the load address, so descriptors are filled at boot. */
struct __attribute__((packed)) gate {
    uint16_t low, selector;
    uint8_t ist, type;
    uint16_t middle;
    uint32_t high, reserved;
};
struct __attribute__((packed)) tss {
    uint32_t reserved0;
    uint64_t rsp[3], reserved1, ist[7], reserved2;
    uint16_t reserved3, io_map;
};
struct __attribute__((packed)) pointer {
    uint16_t limit;
    uint64_t base;
};
_Static_assert(sizeof(struct gate) == 16, "gate size");
_Static_assert(sizeof(struct tss) == 104, "TSS size");

enum { CODE = 0x08, TASK = 0x18, VECTORS = 32, STUB_BYTES = 16 };
enum { COM1 = 0x3f8, SPIN_LIMIT = 100000 };

static _Alignas(16) uint64_t gdt[5];
static _Alignas(16) struct gate idt[VECTORS];
static _Alignas(16) struct tss tss;
static _Alignas(16) uint8_t fault_stack[4096];

extern const uint8_t x64_vectors[];
void x64_load(const struct pointer *gdt_pointer, const struct pointer *idt_pointer,
              uint16_t task);

void port_tables(void)
{
    __asm__ volatile ("cli");
    uint64_t task = (uint64_t)&tss;
    gdt[1] = 0x00af9b000000ffff;    /* ring 0 code, 64-bit, accessed */
    gdt[2] = 0x00cf93000000ffff;    /* ring 0 data, accessed */
    gdt[3] = (sizeof tss - 1) | (task & 0xffffff) << 16 | UINT64_C(0x89) << 40 |
             (task >> 24 & 0xff) << 56;
    gdt[4] = task >> 32;

    /* Every exception is fatal, so all of them can share one known-good stack.
     * This reports faults even when the interrupted stack is unusable. */
    tss.ist[0] = (uint64_t)(fault_stack + sizeof fault_stack);
    tss.io_map = sizeof tss;

    for (unsigned n = 0; n < VECTORS; ++n) {
        uint64_t target = (uint64_t)x64_vectors + n * STUB_BYTES;
        idt[n] = (struct gate){(uint16_t)target, CODE, 1, 0x8e, (uint16_t)(target >> 16),
                               (uint32_t)(target >> 32), 0};
    }

    struct pointer gdt_pointer = {sizeof gdt - 1, (uint64_t)gdt};
    struct pointer idt_pointer = {sizeof idt - 1, (uint64_t)idt};
    x64_load(&gdt_pointer, &idt_pointer, TASK);
}

/* entry.S normalizes the frame to vector, error, RIP, CS, RFLAGS, RSP, SS. */
void x64_fault(const uint64_t *frame)
{
    uint64_t address;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(address));
    fault_report((unsigned)frame[0], frame[2], (uint32_t)frame[1], address);
}

static void out8(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static uint8_t in8(uint16_t port)
{
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

/* COM1 at its fixed PC port. Writes to an absent UART are ignored. */
void port_serial_init(const struct efi_system_table *system)
{
    (void)system;
    out8(COM1 + 1, 0);          /* no UART interrupts */
    out8(COM1 + 3, 0x80);       /* divisor latch: 115200 baud */
    out8(COM1, 1);
    out8(COM1 + 1, 0);
    out8(COM1 + 3, 3);          /* 8 data bits, no parity, 1 stop bit */
    out8(COM1 + 2, 7);          /* enable and clear FIFOs */
    out8(COM1 + 4, 3);
}

void port_serial_put(uint8_t byte)
{
    for (unsigned i = 0; i < SPIN_LIMIT && !(in8(COM1 + 5) & 0x20); ++i)
        ;
    out8(COM1, byte);
}

struct cpuid {
    uint32_t a, b, c, d;
};

static struct cpuid cpuid(uint32_t leaf)
{
    struct cpuid r;
    __asm__ volatile ("cpuid" : "=a"(r.a), "=b"(r.b), "=c"(r.c), "=d"(r.d)
                      : "a"(leaf), "c"(0));
    return r;
}

static void add_register(struct text *text, uint32_t value)
{
    char part[5] = {(char)value, (char)(value >> 8), (char)(value >> 16),
                    (char)(value >> 24), 0};
    text_add(text, part);
}

/* The processor names itself, so no table of makers or models is carried. */
size_t port_cpu(char *out, size_t capacity)
{
    struct text text = {out, 0, capacity};
    struct cpuid basic = cpuid(0);
    uint32_t extended = cpuid(0x80000000).a;
    text_add(&text, "CPU: ");
    add_register(&text, basic.b);
    add_register(&text, basic.d);
    add_register(&text, basic.c);
    text_add(&text, " ");
    if (extended >= 0x80000004)
        for (uint32_t leaf = 0x80000002; leaf <= 0x80000004; ++leaf) {
            struct cpuid name = cpuid(leaf);
            add_register(&text, name.a);
            add_register(&text, name.b);
            add_register(&text, name.c);
            add_register(&text, name.d);
        }

    /* Only facts that the planned memory code will choose between. */
    struct cpuid more = {0}, seven = {0};
    if (extended >= 0x80000001)
        more = cpuid(0x80000001);
    if (basic.a >= 7)
        seven = cpuid(7);
    if (more.d >> 20 & 1)
        text_add(&text, " +nx");
    if (more.d >> 26 & 1)
        text_add(&text, " +1g");
    if (seven.b >> 7 & 1)
        text_add(&text, " +smep");
    if (seven.b >> 20 & 1)
        text_add(&text, " +smap");
    if (seven.c >> 16 & 1)
        text_add(&text, " +la57");
    return text.length;
}

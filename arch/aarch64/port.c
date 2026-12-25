#include "efi.h"
#include "port.h"

extern const uint8_t a64_vectors[];
static volatile uint32_t *uart;     /* PL011, only when firmware describes one */

#define READ(reg) __extension__({ uint64_t v_; \
    __asm__ volatile ("mrs %0, " #reg : "=r"(v_)); v_; })
#define WRITE(reg, value) \
    __asm__ volatile ("msr " #reg ", %0" : : "r"((uint64_t)(value)))

static int at_el2(void)
{
    return (READ(CurrentEL) >> 2 & 3) == 2;
}

void port_tables(void)
{
    __asm__ volatile ("msr daifset, #15\n\tmsr spsel, #1" : : : "memory");
    if (at_el2())
        WRITE(vbar_el2, a64_vectors);
    else
        WRITE(vbar_el1, a64_vectors);
    __asm__ volatile ("isb");
}

void a64_fault(void)
{
    uint64_t syndrome, pc, address;
    if (at_el2()) {
        syndrome = READ(esr_el2);
        pc = READ(elr_el2);
        address = READ(far_el2);
    } else {
        syndrome = READ(esr_el1);
        pc = READ(elr_el1);
        address = READ(far_el1);
    }
    fault_report(syndrome >> 26 & 63, pc, (uint32_t)syndrome, address);
}

static uint64_t load(const uint8_t *p, unsigned bytes)
{
    uint64_t value = 0;
    while (bytes--)
        value = value << 8 | p[bytes];
    return value;
}

/* Ask the MMU whether a write would succeed instead of risking a fault. */
static int writable(uint64_t address)
{
    if (at_el2())
        __asm__ volatile ("at s1e2w, %0\n\tisb" : : "r"(address));
    else
        __asm__ volatile ("at s1e1w, %0\n\tisb" : : "r"(address));
    return !(READ(par_el1) & 1);
}

/* ARM has no fixed serial address. The ACPI SPCR table names the console. */
void port_serial_init(const struct efi_system_table *system)
{
    static const struct efi_guid acpi = {
        0x8868e871, 0xe4f1, 0x11d3, {0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81}};
    const uint8_t *root = 0;
    for (size_t i = 0; i < system->config_count; ++i) {
        const uint8_t *a = (const uint8_t *)&system->config[i].guid;
        const uint8_t *b = (const uint8_t *)&acpi;
        size_t same = 0;
        while (same < sizeof acpi && a[same] == b[same])
            ++same;
        if (same == sizeof acpi)
            root = system->config[i].table;
    }
    if (!root)
        return;
    const uint8_t *xsdt = (const uint8_t *)load(root + 24, 8);
    if (!xsdt || load(xsdt, 4) != 0x54445358)               /* "XSDT" */
        return;
    uint64_t length = load(xsdt + 4, 4);
    for (uint64_t at = 36; at + 8 <= length; at += 8) {
        const uint8_t *table = (const uint8_t *)load(xsdt + at, 8);
        if (!table || load(table, 4) != 0x52435053 ||       /* "SPCR" */
            load(table + 4, 4) < 52)
            continue;
        /* PL011 or the compatible SBSA UART, in memory space. */
        uint64_t type = table[36], address = load(table + 44, 8);
        if ((type == 3 || type == 13 || type == 14) && table[40] == 0 &&
            address && writable(address))
            uart = (volatile uint32_t *)address;
        return;
    }
}

void port_serial_put(uint8_t byte)
{
    if (!uart)
        return;
    for (unsigned i = 0; i < 100000 && uart[0x18 / 4] & 0x20; ++i)
        ;
    uart[0] = byte;
}

size_t port_cpu(char *out, size_t capacity)
{
    /* Implementer codes assigned by Arm. Unknown makers still boot. */
    static const struct {
        uint8_t code;
        char name[11];
    } makers[] = {
        {0x41, "Arm"}, {0x42, "Broadcom"}, {0x43, "Cavium"}, {0x46, "Fujitsu"},
        {0x48, "HiSilicon"}, {0x4e, "NVIDIA"}, {0x50, "APM"},
        {0x51, "Qualcomm"}, {0x53, "Samsung"}, {0x61, "Apple"}, {0x6d, "Microsoft"},
        {0xc0, "Ampere"},
    };
    struct text text = {out, 0, capacity};
    uint64_t id = READ(midr_el1);
    const char *name = "unknown maker";
    for (size_t i = 0; i < sizeof makers / sizeof makers[0]; ++i)
        if (makers[i].code == (id >> 24 & 255))
            name = makers[i].name;
    text_add(&text, "CPU: ");
    text_add(&text, name);
    text_add(&text, " ARM64 id ");
    text_hex(&text, id, 8);
    text_add(&text, at_el2() ? " EL2" : " EL1");

    /* Only facts that the planned memory code will choose between. */
    if (READ(id_aa64isar0_el1) >> 20 & 15)
        text_add(&text, " +lse");
    if (READ(id_aa64mmfr1_el1) >> 20 & 15)
        text_add(&text, " +pan");
    return text.length;
}

#ifndef NULLCYCLE_PORT_H
#define NULLCYCLE_PORT_H

#include <stddef.h>
#include <stdint.h>

struct efi_system_table;

/* What each 64-bit processor family supplies to the shared UEFI code. */
void port_tables(void);             /* mask interrupts, own the fault vectors */
_Noreturn void port_start(void (*entry)(void)); /* own stack, call, then halt */
void port_serial_init(const struct efi_system_table *system);
void port_serial_put(uint8_t byte);
size_t port_cpu(char *out, size_t capacity);    /* one line of detected facts */

/* Shared fatal report. The port halts after it returns. */
void fault_report(unsigned cause, uint64_t pc, uint32_t error, uint64_t address);

/* Bounded text building for port_cpu. */
struct text {
    char *out;
    size_t length, capacity;
};
void text_add(struct text *text, const char *string);
void text_hex(struct text *text, uint64_t value, unsigned digits);

#endif

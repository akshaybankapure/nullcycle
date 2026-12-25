#include "boot.h"
#include "port.h"

extern const uint8_t __ImageBase[];

static void put(struct text *text, char c)
{
    if (text->length < text->capacity)
        text->out[text->length++] = c;
}

void text_add(struct text *text, const char *string)
{
    while (*string)
        put(text, *string++);
}

void text_hex(struct text *text, uint64_t value, unsigned digits)
{
    while (digits)
        put(text, "0123456789ABCDEF"[value >> (4 * --digits) & 15]);
}

/* Firmware picks the load address, so BASE is needed to look PC up in a map. */
void fault_report(unsigned cause, uint64_t pc, uint32_t error, uint64_t address)
{
    static volatile int active;
    if (active)                     /* a fault while reporting: just halt */
        return;
    active = 1;

    char message[128];
    struct text text = {message, 0, sizeof message};
    text_add(&text, "NullCycle: fault ");
    text_hex(&text, cause, 2);
    text_add(&text, " PC=");
    text_hex(&text, pc, 16);
    text_add(&text, " ERR=");
    text_hex(&text, error, 8);
    text_add(&text, " ADDR=");
    text_hex(&text, address, 16);
    text_add(&text, " BASE=");
    text_hex(&text, (uint64_t)__ImageBase, 16);
    platform_write(message, text.length);
}

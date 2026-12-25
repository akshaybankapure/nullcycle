#include "boot.h"
#include "console.h"
#include "font.h"
#include "port.h"

/* 5x7 glyphs in 6x9 cells at twice size, inside a small margin. */
enum { SCALE = 2, CELL_W = 6 * SCALE, CELL_H = 9 * SCALE, MARGIN = 8 };

static struct framebuffer fb;

void console_init(struct framebuffer screen, const struct efi_system_table *system)
{
    port_serial_init(system);
    fb = screen;
    if (!fb.base)
        return;
    for (uint32_t y = 0; y < fb.height; ++y)
        for (uint32_t x = 0; x < fb.width; ++x)
            fb.base[(size_t)y * fb.stride + x] = 0;
}

static void draw(uint32_t left, uint32_t top, uint8_t c)
{
    const uint8_t *glyph = font[c >= 32 && c < 127 ? c - 32 : '?' - 32];
    for (uint32_t y = 0; y < CELL_H; ++y) {
        uint32_t bits = y / SCALE < 7 ? glyph[y / SCALE] : 0;
        for (uint32_t x = 0; x < CELL_W; ++x)
            fb.base[(size_t)(top + y) * fb.stride + left + x] =
                bits << (x / SCALE) & 0x10 ? 0x00ffffff : 0;
    }
}

/* Replace one text row. Long text clips at the right edge. The screen goes
 * first, because serial hardware is optional and varies between machines. */
void console_row(uint32_t row, const char *text, size_t length)
{
    uint32_t top = MARGIN + row * CELL_H;
    if (fb.base && top + CELL_H <= fb.height) {
        size_t i = 0;
        for (uint32_t x = MARGIN; x + CELL_W <= fb.width; x += CELL_W, ++i)
            draw(x, top, i < length ? (uint8_t)text[i] : ' ');
    }
    for (size_t i = 0; i < length; ++i)
        port_serial_put((uint8_t)text[i]);
    port_serial_put('\r');
    port_serial_put('\n');
}

void platform_write(const char *message, size_t length)
{
    console_row(0, message, length);
}

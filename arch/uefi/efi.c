#include "boot.h"
#include "console.h"
#include "efi.h"
#include "port.h"

/* 32 KiB holds 682 descriptors of 48 bytes. Larger maps fail closed. */
static _Alignas(16) uint8_t memory_map[32768];

static struct framebuffer find_framebuffer(const struct efi_boot_services *boot)
{
    static const struct efi_guid guid = {
        0x9042a9de, 0x23dc, 0x4a38, {0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a}};
    struct framebuffer none = {0};
    void *found = 0;

    if (EFI_ERROR(boot->locate_protocol(&guid, 0, &found)) || !found)
        return none;
    const struct efi_gop_mode *mode = ((const struct efi_gop *)found)->mode;
    if (!mode || !mode->info || !mode->base)
        return none;
    const struct efi_gop_info *info = mode->info;
    if (info->format != EFI_PIXEL_RGBX && info->format != EFI_PIXEL_BGRX)
        return none;
    if (info->pixels_per_line < info->width ||
        (uint64_t)info->pixels_per_line * info->height > mode->size / 4)
        return none;
    return (struct framebuffer){(volatile uint32_t *)mode->base,
                                info->width, info->height, info->pixels_per_line};
}

static void run(void)
{
    char cpu[128];
    console_row(1, cpu, port_cpu(cpu, sizeof cpu));
    kernel_main();
}

static void refuse(void)
{
    static const char failure[] = "NullCycle: firmware exit failed";
    platform_write(failure, sizeof failure - 1);
}

/* The kernel is its own UEFI application, so no separate boot loader exists. */
efi_status efi_main(void *image, const struct efi_system_table *system)
{
    const struct efi_boot_services *boot = system->boot;
    struct framebuffer screen = find_framebuffer(boot);

    /* A firmware event can change the map between the two calls. The
     * specification then allows a fresh map and another attempt. */
    for (unsigned attempt = 0; attempt < 4; ++attempt) {
        size_t size = sizeof memory_map, key, stride;
        uint32_t version;
        efi_status status = boot->get_memory_map(&size, memory_map, &key, &stride, &version);
        if (EFI_ERROR(status)) {
            if (attempt == 0)
                return status;
            break;
        }
        if (!EFI_ERROR(boot->exit_boot_services(image, key))) {
            port_tables();
            console_init(screen, system);
            port_start(run);    /* own stack, then run and halt */
        }
    }

    /* Boot services may be partly shut down, so returning is not allowed. */
    port_tables();
    console_init(screen, system);
    port_start(refuse);
}

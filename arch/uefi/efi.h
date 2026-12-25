#ifndef NULLCYCLE_EFI_H
#define NULLCYCLE_EFI_H

#include <stddef.h>
#include <stdint.h>

/* The few UEFI 2.x interfaces used before ExitBootServices. Unused table
 * entries are padding. The offsets below are fixed by the specification. */
typedef uint64_t efi_status;
#define EFI_ERROR(status) ((status) >> 63)

struct efi_guid {
    uint32_t a;
    uint16_t b, c;
    uint8_t d[8];
};

struct efi_gop_info {
    uint32_t version, width, height, format, masks[4], pixels_per_line;
};
enum { EFI_PIXEL_RGBX = 0, EFI_PIXEL_BGRX = 1 };

struct efi_gop_mode {
    uint32_t max_mode, mode;
    const struct efi_gop_info *info;
    uint64_t info_size, base, size;
};

struct efi_gop {
    void *calls[3];
    const struct efi_gop_mode *mode;
};

struct efi_boot_services {
    uint8_t before_map[56];
    efi_status (*get_memory_map)(size_t *size, void *map, size_t *key,
                                 size_t *stride, uint32_t *version);
    uint8_t before_exit[168];
    efi_status (*exit_boot_services)(void *image, size_t key);
    uint8_t before_locate[80];
    efi_status (*locate_protocol)(const struct efi_guid *guid, void *registration,
                                  void **interface);
};

struct efi_config_table {
    struct efi_guid guid;
    const void *table;
};

struct efi_system_table {
    uint8_t before_boot[96];
    const struct efi_boot_services *boot;
    size_t config_count;
    const struct efi_config_table *config;
};

_Static_assert(offsetof(struct efi_boot_services, get_memory_map) == 56, "GetMemoryMap");
_Static_assert(offsetof(struct efi_boot_services, exit_boot_services) == 232, "ExitBootServices");
_Static_assert(offsetof(struct efi_boot_services, locate_protocol) == 320, "LocateProtocol");
_Static_assert(offsetof(struct efi_system_table, config) == 112, "configuration tables");
_Static_assert(sizeof(struct efi_config_table) == 24, "configuration entry");
_Static_assert(offsetof(struct efi_gop_mode, base) == 24, "framebuffer base");
_Static_assert(sizeof(struct efi_gop_info) == 36, "mode information");

#endif

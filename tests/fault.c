/* Test-only replacement for kernel_main. Build with one of -DFAULT_de, _bp, _ud or _gp.
 * fault_site marks the EIP the CPU reports: the instruction for faults, the next one for traps. */
#include "boot.h"

void kernel_main(void)
{
#if defined(FAULT_de)
    __asm__ volatile (".globl fault_site\nfault_site: divl %%ecx"
                      : : "a" (1), "d" (0), "c" (0));
#elif defined(FAULT_bp)
    __asm__ volatile ("int3\n.globl fault_site\nfault_site:");
#elif defined(FAULT_ud)
    __asm__ volatile (".globl fault_site\nfault_site: ud2");
#elif defined(FAULT_gp)
    /* Selector 0x18 is past the three-entry GDT, so the error code is 0x18. */
    __asm__ volatile (".globl fault_site\nfault_site: mov %%ax, %%ds" : : "a" (0x18));
#else
#error "select a fault"
#endif
    platform_write("NullCycle: fault returned\n");
}

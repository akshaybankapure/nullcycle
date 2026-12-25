# Compatibility evidence

| Target | Status | Evidence or next gate |
| --- | --- | --- |
| QEMU 10.0.13 PC, TCG, qemu32 and 486, 1 vCPU | M3a passed | Per CPU model, direct ELF and BIOS CD at 16 and 512 MiB. Bad magic, null information, invalid opcode and general protection tests at 16 MiB. |
| Physical x86 PC, legacy BIOS | Untested | El Torito optical boot, Multiboot v1, 32-bit protected mode, flat addressing and color VGA text page 0 required. No USB-hybrid or UEFI boot support. |
| x86-64 kernel | Planned | Own page tables and long-mode entry, test the x86-64 ABI and exception path. The development host is x86-64. |
| ARM64, ARM32 | Planned separately | Start with AArch64 virt. Specify exception level, device tree, UART and timer. ARM32 needs its own entry, ABI and alignment tests. |
| RISC-V | Later | Specify RV64 ISA extensions, SBI contract and board before porting. |
| GPU, NPU and other accelerators | Research only | Require discovery, safe DMA, end-to-end transfer measurements and correct CPU fallback. |

The 16 MiB VM is one test point. CPU model names describe software configurations only. No physical PC, UEFI, SMP or framebuffer test has been run. The earlier QEMU debug port has been removed. See [PC boot](pc-boot.md).

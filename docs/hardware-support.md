# Compatibility evidence

| Target | Status | Evidence or next gate |
| --- | --- | --- |
| QEMU 10.0.13 PC, TCG, qemu32, 1 vCPU | M1 passed | 16 and 512 MiB, direct ELF loading. Bad EAX and zero EBX tested at 16 MiB. Monitor checked the halt site, CPL and flags. |
| QEMU 11.1.4 PC, TCG, qemu32, 1 vCPU on an Apple Silicon macOS host | M3a passed | Same cases as M1, plus four fault images. Built with Homebrew i686-elf-gcc 16.2.0 and binutils 2.47. The monitor checked CS, SS, DS and the GDT and IDT limits in every case. |
| Physical x86, 32-bit | Untested | Needs a loader, a real console, a double-fault path and a controlled hardware plan. The compiler target is not a minimum CPU claim. |
| x86-64 kernel | Planned | Own page tables and long-mode entry, test the x86-64 ABI and exception path. The development host is x86-64. |
| ARM64, ARM32 | Planned separately | Start with AArch64 virt. Specify exception level, device tree, UART and timer. ARM32 needs its own entry, ABI and alignment tests. |
| RISC-V | Later | Specify RV64 ISA extensions, SBI contract and board before porting. |
| GPU, NPU and other accelerators | Research only | Require discovery, safe DMA, end-to-end transfer measurements and correct CPU fallback. |

The 16 MiB VM is a test point, not a RAM minimum. Neither a physical boot nor a GRUB, UEFI, SMP or graphics test has been run. The debug device is QEMU's [ISA debug console](https://github.com/qemu/qemu/blob/master/hw/char/debugcon.c) at port 0xe9.

# NullCycle · M3c · 2026-12-25

- Target: physical 64-bit PCs and ARM64 machines, no VM focus. [Decision 0002](../docs/decisions/0002-direct-uefi.md). Emulators are for tests.
- `arch/uefi` + `arch/x86_64` + `arch/aarch64`: kernel is its own UEFI application, linear framebuffer, optional serial, CPU identification, fatal fault reports on a private stack, halt. One USB image holds both. [Boot and evidence](../docs/uefi-boot.md).
- `make usb repro-uefi test-uefi` passed: 16 emulated cases, Clang/LLD 18.1.3, QEMU 8.2.2. x86-64 6,144 B, ARM64 9,728 B. **No physical boot yet.**
- 32-bit BIOS port unchanged, same published ELF checksum. [PC tests](../docs/pc-boot.md).
- Firmware page tables still in use. No IRQs, allocator, userspace, SMP or fault recovery. M2 map parser remains outside every image. Licence variant and brand terms open.
- Next M3b: frame ownership from the UEFI memory map, host-tested first, shared by both 64-bit ports. [Roadmap](../docs/roadmap.md).

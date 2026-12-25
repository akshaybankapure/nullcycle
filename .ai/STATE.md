# NullCycle · M3a · 2026-12-25

- Freestanding i386 Multiboot ELF, static GDT and 32 exception gates, 4 KiB stack, one VGA status row, fatal diagnostics and HLT. Optional BIOS/GRUB CD. No emulator dependency at runtime.
- `make native iso repro repro-iso` passed without QEMU. GCC 14.2, 910 loaded bytes, 8 KiB span, ELF 6,752 B, ISO 532,480 B. [PC tests and evidence](../docs/pc-boot.md).
- `make test test-iso` passed on qemu32 and 486 TCG models (16 cases total). #UD and #GP checked. ASan/UBSan passed on the host parser with leak detection off. No physical, UEFI, SMP or real performance claims.
- No IRQs, paging, userspace or fault recovery. M2 map parser remains outside the ELF. Kernel topology, licence variant and brand terms open.
- Host-only [policy replay](../docs/policy-replay.md) implemented. Run `make bench-policy`. Calibration lost to a pilot cutoff on the measured mix. Keep policy code outside the ELF. Energy unavailable.
- [Interactive host study](../docs/interactive.md) added. Two captures, split redraw matched every full frame with 87.3% fewer destination writes on the test scene. 120 Hz AI slicing results reversed on repeat. Keep the model offline. Capture thread CPU and wall time together next. Run `make interactive` or `make bench-interactive`.
- Next M3b: host-test reservation subtraction, frame exhaustion and reuse. Establish readable spans and ownership before using live memory maps. [Roadmap](../docs/roadmap.md).

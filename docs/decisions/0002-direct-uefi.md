# 0002 · Real machines first, straight from firmware

**Decision** — NullCycle targets physical 64-bit PCs and ARM64 machines. Emulators are test tools. The kernel is itself a UEFI application, with no separate boot loader. The 32-bit BIOS port stays as a size and regression reference.

UEFI is the common contract across current x86-64 machines and ARM64 servers, PCs and some boards. Its default file names already select by processor: firmware on an x86-64 machine opens `BOOTX64.EFI`, firmware on an ARM64 machine opens `BOOTAA64.EFI`. One USB image therefore serves both, and code for the other family is never loaded.

| Option | Reason |
| --- | --- |
| Own UEFI entry (chosen) | No loader to ship, license or update. The kernel must handle its own load address and firmware exit. |
| GRUB or Limine | Handles more boot formats. Adds a component larger than the kernel, and a second configuration. |
| One loader per board | Needed for devices without UEFI. Rejected as a starting point, because each needs its own port. |

**Only needed code** — The rule has three stages. The processor family is chosen by firmware, today. CPU features and makers are read from the processor at startup, today, and shown on screen. Choosing optional routines and drivers from those facts, then freeing the rest, needs the memory allocator and driver discovery and is not implemented. Detection reads registers rather than a model database, so an unknown CPU of a supported family still boots.

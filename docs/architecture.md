# NullCycle engineering scope

The near-term goal is a small kernel that we can boot, measure and deliberately break in an emulator. A useful next boundary is safely accounting for free physical memory. Supporting applications, stable ABIs, disk installation, graphics and compatibility with an existing OS are outside the first milestones. No cloud, telemetry, proprietary firmware requirement or runtime policy daemon is part of the design.

## What runs today

1. GRUB or the direct test loader loads the same little-endian ELF32 image at 1 MiB through Multiboot v1. The header requests no optional information. The loader and its initial CPU state are trusted for this experiment.
2. The x86 entry stub disables maskable interrupts, clears DF, installs a private 4 KiB stack and passes EAX and EBX to C. It installs a flat GDT, reloads the segment registers and loads a static 32-entry IDT before calling C.
3. The port rejects bad magic or a zero pointer before entering portable code. It never reads through that pointer. A nonzero pointer proves nothing about bounds or ownership.
4. The core writes a constant message through a direct platform function. Returning to assembly enters a HLT loop with IF clear. The PC port targets the first VGA text row. CPU exceptions report their vector, saved EIP and error word and halt. No timer or IRQ handling is active.

All code runs privileged. The ELF describes separate RX and RW pages. Paging is off, so those permissions are **not enforced**. No secure boot, protection against a malicious loader, recovery from faults, or user isolation is claimed. Install hardware IRQ gates and configure the interrupt controller before enabling interrupts. Enforce supervisor mappings, non-executable data where supported, and guarded stacks before running untrusted code.

## Memory-map boundary under test

The [M2 parser](../arch/i386/multiboot.c) accepts an immutable, already readable byte slice and a separate output buffer. It makes no firmware calls. A returned count of zero invalidates **all** output, including provisional writes. Records of any type except 1 override usable bytes. Adjacent available spans merge before rounding inward to 4 KiB pages. The caller must still subtract live allocations, low memory, firmware and other reservations, and clip to the port's supported address width. See [measurements and bounds](efficiency.md).

## Port boundary

`kernel/` contains portable logic. `include/boot.h` is the entire current interface. `arch/i386/` owns the entry ABI, layout, handoff checks, fault reporting and VGA output. Link one implementation per target. Introduce a board layer only when a second machine needs different devices. The build and monitor tests currently assume x86.

Future ports translate their own firmware data to checked, half-open physical ranges and explicit capabilities. Keep physical addresses distinct from pointers, use checked arithmetic before narrowing, and isolate endianness, barriers, atomics, traps, timers and DMA in port code. Never infer a feature from RAM capacity or model name. A missing optional device keeps the CPU path usable. GPU and NPU devices need drivers, buffer ownership, synchronization and isolation. They are not kernel boot targets.

Keep mechanisms and policy separate. The first allocator and scheduler use deterministic rules with bounded work. Any adaptive selector must beat those rules after accounting for measurement and switching costs. See [models](math-models.md) and [decision 0001](decisions/0001-bootstrap.md).

## Proposed interactive boundary

Keep the compositor, fonts, model loading and inference in optional unprivileged processes. A headless system should allocate no surfaces or model cache. Start with CPU rendering. Test whether protected shared pages, explicit ownership transfer, monotonic timers and bounded CPU reservations suffice before adding specialized kernel interfaces. Charge pinned pages to the client. Reject stale handles and wait for display or device completion before reusing a buffer. Discard invalid damage history and repaint when ownership changes.

The [host experiment](interactive.md) tests how much work could be avoided at that boundary. It adds no boot code. A live experiment still needs protected memory, scheduling, IPC and a display path. Device submission also needs DMA isolation and bounded recovery from stalled work.

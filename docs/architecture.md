# NullCycle engineering scope

The near-term goal is a small kernel that we can boot, measure and deliberately break in an emulator. A useful next boundary is safely accounting for free physical memory. Supporting applications, stable ABIs, disk installation, graphics and compatibility with an existing OS are outside the first milestones. No cloud, telemetry, proprietary firmware requirement or runtime policy daemon is part of the design.

## What runs today

1. QEMU loads a little-endian ELF32 image at 1 MiB through Multiboot v1. The header requests no optional information. The loader and its initial CPU state are trusted for this experiment.
2. The x86 entry stub disables maskable interrupts, clears DF, installs a private 4 KiB stack and passes EAX and EBX to C. It keeps the loader's flat segments and never reloads them.
3. The port rejects bad magic or a zero pointer before entering portable code. It never reads through that pointer. A nonzero pointer proves nothing about bounds or ownership.
4. The core writes a constant message through a direct platform function. Returning to assembly enters a HLT loop with IF clear. There are no periodic kernel tasks or interrupt handlers.

All code runs privileged. The ELF describes separate RX and RW pages. Paging is off, so those permissions are **not enforced**. No secure boot, protection against a malicious loader, recovery from faults, or user isolation is claimed. Own the descriptor tables and exception path before enabling interrupts. Enforce supervisor mappings, non-executable data where supported, and guarded stacks before running untrusted code.

## Port boundary

`kernel/` contains portable logic. `include/boot.h` is the entire current interface. `arch/i386/` owns the entry ABI, layout, handoff checks and QEMU output. Link one implementation per target. Introduce a board layer only when a second machine needs different devices. The build and monitor tests currently assume x86.

Future ports translate their own firmware data to checked, half-open physical ranges and explicit capabilities. Keep physical addresses distinct from pointers, use checked arithmetic before narrowing, and isolate endianness, barriers, atomics, traps, timers and DMA in port code. Never infer a feature from RAM capacity or model name. A missing optional device keeps the CPU path usable. GPU and NPU devices need drivers, buffer ownership, synchronization and isolation. They are not kernel boot targets.

Keep mechanisms and policy separate. The first allocator and scheduler use deterministic rules with bounded work. Any adaptive selector must beat those rules after accounting for measurement and switching costs. See [models](math-models.md) and [decision 0001](decisions/0001-bootstrap.md).

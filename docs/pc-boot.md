# M3a · Legacy PC boot and exception handling

## Execution boundary

A BIOS reads the El Torito boot entry on the optical image. GNU GRUB loads the same 32-bit Multiboot v1 ELF used in the fast direct-boot tests. The kernel sets up its own descriptors and stack, validates the handoff registers, writes one VGA status row and halts with maskable interrupts disabled. Boot requires no Linux host, KVM, Firecracker, QEMU device or background process. GRUB remains an external loader. The kernel does not install to disk, start applications or resume after faults.

Use `make native` for the short development loop. It runs the host parser oracle and inspects the ELF, including every gate, stack-normalization prefix and short branch target. It does not execute the kernel. `make iso` uses the BIOS modules under `GRUB_PC`, defaulting to `/usr/lib/grub/i386-pc`. Both tasks and their reproducibility checks passed with `QEMU=/unavailable`. The image uses standard optical padding. Omitting it left the test BIOS and GRUB unable to load the kernel reliably. This is a legacy optical CD target, with no UEFI or USB-hybrid layout. No physical boot has been verified.

## First instructions

The port assumes the initial flat protected-mode state specified by [Multiboot v1 §3.2](https://courses.cs.washington.edu/courses/cse451/25wi/documentation/multiboot.pdf). After CLI and CLD it installs three flat GDT entries, switches code and data selectors, sets ESP and loads 32 exception gates. The tables cost 280 bytes plus two six-byte pointers. Their bytes are generated at assembly time with no per-gate boot loop or second table copy. GDT accessed bits are preset. The layout depends on the fixed 1 MiB load address, 12-byte header and single text page. Linker assertions and ELF tests enforce these constraints. A relocatable port would require different gate construction.

Each gate enters a stub with a normalized vector and error word, followed by the saved EIP. The common entry restores forward string direction and aligns the C call without overwriting the saved frame. The reporter displays vector, EIP and error in hexadecimal. It never attempts recovery. See [Intel SDM volume 3A, chapter 6](https://cdrdv2-public.intel.com/825758/253668-sdm-vol-3a.pdf). There is no emergency stack, stack guard, early-fault protection before LIDT or guarantee of surviving a nested fault. Hardware IRQs must remain masked. Paging is still off.

## Comparison on the same boot contract

On 17 December 2026, GCC 14.2.0, binutils 2.44, QEMU 10.0.13 TCG, PC, qemu32, 1 vCPU, 16 MiB. Both variants display the same status and clear exactly one 80-cell VGA row. `make trace` filters the first text page and disables chaining with one guest instruction per translation block. Replay the control at commit `f7d3760e0310` and the selected version on this branch.

| Variant | File-backed bytes | Observed TCG blocks through HLT |
| --- | ---: | ---: |
| C row loops, original stub layout | 942 | 430 |
| Inlined assembly experiment | 974 | 134 |
| One shared assembly writer | 942 | 142 |
| Shared writer and centered common fault handler | 910 | 142 |

The shared writer uses LODSB and STOSW to retain the attribute byte and REP STOSW to clear stale text. Centering the shared fault entry lets all 32 branches use short displacements. The selected build avoids duplicated assembly. Each case still writes 80 cells. REP can account for multiple transfers in one trace block. Block counts vary with emulation and do not establish CPU cycles, boot latency or a physical speedup. The earlier 140-byte debug-port payload lacked private descriptors, fatal diagnostics and a physical console. The current 960-byte budget covers the new contract. The physical span stays at 8 KiB, including the 4 KiB stack and alignment gap.

## Verification

Debian 13 GRUB 2.12-9+deb13u4, xorriso 1.5.6, SeaBIOS 1.16.3. Repeat `make test test-iso` with `CPU=qemu32` and `CPU=486`. Both passed. For each model, normal ELF and BIOS/GRUB CD boot at 16 and 512 MiB, bad magic and null info at 16 MiB, and two injected CPU faults at 16 MiB give eight cases. The fault images deliberately set DF first. UD2 must report vector 6 with synthetic error zero. Loading DS from an out-of-range GDT selector must report vector 13 with error 0x18. Each must report the exact saved instruction address. Test shims stay out of the production image.

The harness checks the first VGA row including attributes, CPU selectors, GDTR and IDTR, privilege level, IF, DF and the halt address. A timeout, reset, wrong register or stale character fails the test. `make repro repro-iso` compares independent builds on the same tool versions. The fixed ISO date provides deterministic metadata.

| Artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| nullcycle.elf | 6,752 | `b03ebb83ef2c6cc2b3cd5bcb457346c161619b49621db3050b309639cdf8ada5` |
| nullcycle.iso | 532,480 | `649dea9b99c59159c9e844aa73bb6e00b074aa6a63beb6add0192036b703fea6` |

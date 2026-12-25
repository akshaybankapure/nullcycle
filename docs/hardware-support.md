# Compatibility evidence

| Target | Status | Evidence or next gate |
| --- | --- | --- |
| QEMU 10.0.13 PC, TCG, qemu32 and 486, 1 vCPU | M3a passed | Per CPU model, direct ELF and BIOS CD at 16 and 512 MiB. Bad magic, null information, invalid opcode and general protection tests at 16 MiB. |
| x86-64 PC with UEFI (Intel, AMD and compatible) | M3c passed in emulation | Four QEMU 8.2.2 CPU models, USB and optical. **No physical machine tested.** Secure Boot must be off. |
| ARM64 machine with UEFI | M3c passed in emulation | Four CPU models across EL1 and EL2. **No physical machine tested.** Covers servers, PCs and boards whose firmware provides UEFI and a linear framebuffer or ACPI-described PL011 serial port. |
| Raspberry Pi 4 | Possible, untested | Needs the separate [UEFI firmware](https://github.com/pftf/RPi4). |
| Apple silicon Macs | Possible, untested | No native UEFI. The Asahi project's [m1n1 and U-Boot](https://asahilinux.org/docs/platform/open-os-interop/) provide basic EFI services. Devices beyond the screen need reverse-engineered drivers. |
| Phones and tablets | Not planned | Retail bootloaders [ship locked](https://source.android.com/docs/core/architecture/bootloader/locking_unlocking) and unlocking depends on the device. Unlocked devices still need a port each. |
| Physical x86 PC, legacy BIOS | Untested | El Torito optical boot, Multiboot v1, 32-bit protected mode, flat addressing and color VGA text page 0 required. No USB-hybrid or UEFI boot support. |
| ARM32 | Not planned | It needs its own entry, ABI and alignment tests. |
| RISC-V | Later | Specify RV64 ISA extensions, SBI contract and board before porting. |
| GPU, NPU and other accelerators | Research only | Require discovery, safe DMA, end-to-end transfer measurements and correct CPU fallback. |

The 16 MiB VM is one test point. CPU model names describe software configurations only. No physical machine or SMP test has been run. The earlier QEMU debug port has been removed. See [PC boot](pc-boot.md).

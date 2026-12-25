# M3c · 64-bit UEFI boot

`make usb` writes `build/uefi/nullcycle.iso`, one image for USB sticks and optical discs. It holds one kernel file for x86-64 and one for ARM64. The kernel shows its status line and the processor it found, then halts. It does not write to any disk.

## Try it on a real machine

No physical machine has been tested yet. Writing the image erases the USB stick. Check the device name with `lsblk` first, then run `sudo dd if=build/uefi/nullcycle.iso of=/dev/sdX bs=1M conv=fsync` with the stick's name in place of `sdX`.

Turn Secure Boot off, because the image is unsigned, and pick the USB stick in the firmware boot menu. Success is two lines at the top left, beginning `NullCycle: kernel entered` and `CPU:`. Power the machine off by holding the power button. Please record the model, the second line and any fault text in [hardware support](hardware-support.md).

## Sequence

1. Firmware loads the file for its processor at an address of its choosing and calls `efi_main`.
2. The kernel finds a linear 32-bit framebuffer, takes the memory map and exits boot services. A stale map is retried up to four times.
3. It masks interrupts and installs its own fault vectors before touching any device.
4. It clears the screen, starts an optional serial port and switches to its own 16 KiB stack.
5. It prints the detected processor and enters the shared `kernel_main`.

The serial port is COM1 on x86-64. On ARM64 the ACPI SPCR table names it, and the MMU is asked whether the address is writable before use. A machine with neither a framebuffer nor a serial port runs silently.

Every exception is fatal. It reports the cause, program counter, error word, fault address and image base on a dedicated stack, so a broken stack is still reported. The cause is the vector on x86-64 and the exception class on ARM64. Narrow screens clip the end of the line.

The firmware's page tables remain in use until M4. Other processor cores stay where the firmware left them. The final memory map is kept but not yet used.

## Evidence

Built with Clang and LLD 18.1.3 on 25 December 2026 and run under QEMU 8.2.2 software emulation with EDK2 firmware. `make test-uefi` runs 16 cases and reads the text back from screen pixels as well as the serial port.

| Family | Normal boots | Injected faults |
| --- | --- | --- |
| x86-64 | Nehalem, Skylake, EPYC Milan, all emulated features | Invalid opcode, general protection, unmapped read, unmapped stack |
| ARM64 | Cortex-A57 at EL1, Cortex-A72 at EL2, Neoverse N1 at EL2, A64FX at EL1 | Undefined instruction, unmapped read at EL1 and EL2, unmapped stack |

The x86-64 file is 6,144 bytes and the ARM64 file 9,728. Each occupies 73,728 bytes in memory, mostly a 32 KiB memory-map buffer and a 16 KiB stack. `make repro-uefi` compares independent builds of both files and the image. The failed firmware-exit path and serial-only operation have no test.

<p align="center"><img src="github/banner.svg" alt="NullCycle — Every cycle counts" width="720"></p>

# NullCycle

**Every cycle counts.**

NullCycle is an experimental operating system project exploring efficient, hardware-aware computing. The aim is to make good use of both resource-constrained systems and modern hardware, without sacrificing software freedom.

## Design goals

- Keep unnecessary overhead low and measure performance rather than assume it.
- Explore support for x86, x86-64 and ARM; RISC-V is a possible future target.
- Make development transparent, reproducible and welcoming to contributors.

## Status

NullCycle is a freestanding 32-bit x86 kernel. A legacy BIOS PC can load the experimental El Torito CD image through GRUB. The kernel installs its own CPU tables, checks the Multiboot handoff, writes `NullCycle: kernel entered` on the first VGA text row and halts. This is the expected end of the test. There is no shell, installer or disk driver. The graphics in [boot/](boot/) remain previews.

The BIOS path has passed in emulation. Physical machines and UEFI remain unverified. QEMU is a test tool only. The memory-map parser is host-tested and compiled separately for i386 pending safe boot-memory ownership checks.

### Build on x86-64 Linux

On Debian 13 install `gcc libc6-dev binutils make python3`. For a bootable CD image add `grub-common grub-pc-bin xorriso`. These commands run without a hypervisor or emulator.

```sh
make native          # build ELF, check CPU tables, run native parser tests
make sanitize        # host address and undefined behavior checks
make iso             # build/nullcycle.iso for legacy BIOS optical boot
make repro repro-iso # compare independent ELF and ISO builds
make bench-ranges    # host memory-map microbenchmark
make bench-policy    # paired host replay of five lookup strategies
make bench-interactive # host redraw and int8 timings, simulated frame deadlines
```

For integration tests install `qemu-system-x86`. The following targets use software emulation without KVM. The interactive target also needs a QEMU display backend.

```sh
make test test-iso            # six direct boots and two BIOS / GRUB boots
make CPU=486 test test-iso    # repeat with QEMU's 486 model
make trace                    # execution blocks from kernel entry to halt
make bench                    # repeated emulator launches including firmware
make run                      # view the halted kernel, then close the VM
```

See [native boot and fault measurements](docs/pc-boot.md), [memory experiments](docs/efficiency.md), [policy replay](docs/policy-replay.md), [UI and AI budgets](docs/interactive.md), [tested configurations](docs/hardware-support.md) and the [roadmap](docs/roadmap.md).

## Licence

The repository contains the GNU GPL version 3 licence in [LICENSE](LICENSE). The precise software SPDX variant (GPL-3.0-only or GPL-3.0-or-later) and the separate licence for logo and brand assets remain to be specified.

## Contributing

Start with [project state](.ai/STATE.md) and the [architecture](docs/architecture.md). Run `make native repro` on a clean build and the boot tests for platform changes. For an optimization include the baseline, workload, resource costs and raw results. Record external code and obligations in [licensing](docs/licensing.md).

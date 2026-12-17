<p align="center"><img src="github/banner.svg" alt="NullCycle — Every cycle counts" width="720"></p>

# NullCycle

**Every cycle counts.**

NullCycle is an experimental operating system project exploring efficient, hardware-aware computing. The aim is to make good use of both resource-constrained systems and modern hardware, without sacrificing software freedom.

## Design goals

- Keep unnecessary overhead low and measure performance rather than assume it.
- Explore support for x86, x86-64 and ARM; RISC-V is a possible future target.
- Make development transparent, reproducible and welcoming to contributors.

## Status

M1 boots a freestanding 32-bit x86 ELF through QEMU's Multiboot loader. It checks the handoff, writes one line to the debug console and halts. There is no shell or disk image. The graphics in [boot/](boot/) remain previews.

M2 adds a host-tested Multiboot memory-map parser. It compiles for i386 but stays out of the boot image until we can validate live memory and handle faults. See the [efficiency experiment](docs/efficiency.md) for measurements and limits.

### Run on x86-64 Linux

On Debian 13 install `gcc binutils make python3 qemu-system-x86`. The kernel uses GCC's 32-bit code generator and link-time optimization. The native parser tests use the host C library. Run these commands from the repository root.

```sh
make test      # ELF checks, parser tests, four QEMU boots
make sanitize  # host parser with address and undefined behavior checks
make trace     # QEMU execution blocks from entry through HLT
make bench-ranges  # host microbenchmark and storage comparison
make repro     # byte comparison against a separate build
make bench     # repeated QEMU runs, including emulator startup
make run       # expect "NullCycle: kernel entered", then Ctrl-C to leave
```

The ELF is written to `build/nullcycle.elf`. See [verified configurations](docs/hardware-support.md), [measurements](docs/benchmarks.md) and the [roadmap](docs/roadmap.md).

## Licence

The repository contains the GNU GPL version 3 licence in [LICENSE](LICENSE). The precise software SPDX variant (GPL-3.0-only or GPL-3.0-or-later) and the separate licence for logo and brand assets remain to be specified.

## Contributing

Start with [project state](.ai/STATE.md) and the [architecture](docs/architecture.md). Run `make test repro` on a clean build. For an optimization include the baseline, workload, resource costs and raw results. Record external code and obligations in [licensing](docs/licensing.md).

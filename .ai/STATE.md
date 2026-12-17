# NullCycle · M1 · 2026-12-17

- Base 682812053087 contained the brand kit, README, ignore file and GPLv3 text. Original assets preserved.
- Implemented i386 Multiboot v1 ELF, private stack, handoff checks, QEMU debug output and HLT. Freestanding C11 and assembly for this port. No kernel topology decision.
- Debian 13 x86-64, GCC 14.2, ld 2.44, QEMU 10.0.13 TCG. Run `make test repro` and `make bench`. Two positive and two negative boots passed. ELF 4,944 B, loaded payload 164 B, span 8 KiB. See [measurements](../docs/benchmarks.md).
- Open limits include unparsed boot information, loader-owned descriptors, no fault recovery or paging, no physical hardware or other ports. Adaptive policy is a research proposal. Software SPDX variant and brand terms remain open.
- Next M2: host-test a bounded memory-map parser and range oracle before connecting it to boot. See [roadmap](../docs/roadmap.md).

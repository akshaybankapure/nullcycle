# NullCycle · M2 · 2026-12-17

- Restored the Makefile and this file missing from dca196c. Original branding and licence preserved.
- M1 i386 Multiboot ELF now uses GCC LTO and counted debug output. Four QEMU 10.0.13 TCG boots and a byte-identical rebuild passed. GCC 14.2, ELF 4,884 B, payload 140 B, span 8 KiB.
- M2 parser is host-tested and separately compiled for i386. 4,096 oracle maps plus edges passed ASan/UBSan with leak checking off. Ordered disjoint maps use one pass, others a bounded rescan. 128 records maximum. Zero returned count invalidates all output.
- Run `make test repro trace`, `make sanitize` and `make bench-ranges`. See [evidence and limits](../docs/efficiency.md). No whole-OS speedup, physical ports or kernel topology decision. SPDX variant and brand terms remain open.
- Next M3a: install GDT/IDT and test a deliberate fault with interrupts masked. No live map access until readable spans and ownership can be established. See [roadmap](../docs/roadmap.md).

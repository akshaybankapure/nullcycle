# What would count as 100×?

For a named workload, hold the hardware, correctness, input, security guarantees and latency requirements fixed. Measure the baseline and candidate cost per successful completion in one unit, such as CPU time or joules. Report throughput, p99 latency, working set, failed work and fairness separately. Specify the workload mix and include cold starts, switching and accounting overhead. Zero completions cannot earn a speedup. An idle interval needs power and wake-up measurements instead of a throughput ratio.

A universal 100× target has a mathematical limit. If the kernel accounts for fraction f of total baseline time, accelerating just that work by a factor s gives

$$S = 1 / ((1-f) + f/s).$$

Even eliminating a 10% kernel share entirely gives at most 1.11×. For 100× end to end, at least 99% of total time must be removable. For any finite s the required share is larger. This model assumes unchanged application work and no new costs. It motivates removing repeated work across application and kernel boundaries.

## Historical M1 boot image

See [M3a measurements](pc-boot.md) for the current VGA path, tables and size gate.

The control is the original M1 tree at `ea2637ef3c5c`. The output, privilege, stack, interrupt state, error handling and VM settings are unchanged. On the [recorded toolchain](benchmarks.md) the original payload occupied 164 bytes. Switching GCC from -Os to -Oz alone kept it at 164. Omitting frame pointers brought it to 155. Switching to counted output with REP OUTSB without link-time optimization gave 171, so that combination was rejected.

GCC link-time optimization, -Os, omitted frame pointers and a counted debug write together produced **140 loaded bytes** (14.6% less), a 4,884-byte ELF and the same 8 KiB physical span. The SHA-256 is `f14bd5cc980d83087bea4263fa637ecd86b051183619799c6ac620e4ce62cba4`. The new file-backed regression limit is 160 bytes. Keep a frame-pointer build available for future debugging if unwinding becomes necessary. Linking now uses the GCC driver without any standard libraries. The four boot cases and separate rebuild passed.

`make trace` uses [QEMU TCG](https://www.qemu.org/docs/master/system/invocation.html) with one instruction per translation block, chaining disabled and a filter on the kernel text page. The control recorded 190 executed blocks. The new image recorded 20–21 across runs for the same 26 debug bytes. REP can send many bytes in one block. Both versions still issue 26 byte transfers. Block counts do not measure cycles, wall time or energy. A smaller payload saves no mapped pages here.

## M2 · Take advantage of input order without assuming it

[Multiboot v1 §3.3](https://courses.cs.washington.edu/courses/cse451/25wi/documentation/multiboot.pdf) describes variable-sized records. [Linux memblock](https://docs.kernel.org/core-api/boot-time-mm.html) is prior art for region-based boot accounting. The implementation here is independent. No novelty claim is made for using ranges.

The reference validates the slice and walks consecutive endpoints. Coverage is constant between endpoints. Each step finds the next larger boundary and gives reservations precedence. With n records, there are at most 2n distinct input endpoints. The scan is O(n²) time and O(1) auxiliary space. The cap of 128 records bounds runtime. Larger inputs fail closed. A sort-based sweep could reduce the worst case with extra scratch memory.

The candidate merges disjoint records in ascending order while validating them in O(n) time. No per-frame initialization, heap or persistent policy process is involved. If order, disjointness or provisional capacity fails, it discards the provisional count and uses the general scan on the validated bytes. Late reservations can therefore invalidate earlier runs. The final count alone controls publication. A cursor experiment that skipped expired records still revisited several boundaries per range and was slower on the ordered trial. The selected parser costs 1,093 versus 613 standalone i386 text bytes. GCC reports 88 versus 64 bytes for the main function's own stack frame, excluding callees. Neither version is linked into M1.

The tests cover 4,096 deterministic maps against a byte-level oracle plus malformed lengths, unaligned records, extensions, empty input, adjacent fragments, late reservations, capacity exhaustion, the record cap, 4 GiB crossings and 64-bit overflow. Host ASan and UBSan passed. Leak detection was disabled because the workspace traces processes. The parser does not allocate dynamically.

### Paired host experiment

GCC 14.2, x86-64 Linux, -O2, separate translation units, no LTO. Synthetic records each describe one available 4 KiB page separated by a one-page hole. Each executable verified the output and timed batches of 262,144 / n calls with process CPU time. One warm-up per binary, 21 randomized pairs, shared host. The two time columns are medians of batch averages. Speedup is the median of paired ratios, so it can differ from dividing the displayed medians.

| Records | Order | Reference ns/map | Candidate ns/map | Paired speedup | Median interval |
| ---: | --- | ---: | ---: | ---: | ---: |
| 1 | ascending | 32.18 | 15.32 | 2.44× | 1.48–3.90× |
| 8 | ascending | 483.25 | 62.10 | 8.90× | 6.83–10.32× |
| 32 | ascending | 5,705.44 | 191.28 | 31.31× | 23.64–38.01× |
| 128 | ascending | 117,365.72 | 728.52 | 177.63× | 138.22–213.28× |
| 8 | descending | 505.77 | 544.04 | 1.01× | 0.72–1.12× |
| 32 | descending | 6,687.13 | 6,464.60 | 1.01× | 0.80–1.27× |
| 128 | descending | 117,619.14 | 143,416.99 | 0.90× | 0.65–1.05× |

The interval uses the 6th and 16th sorted ratios of 21 (about 97.3% coverage for an independent continuous population median). Shared-host noise can violate independence. One record has no distinct ordering. Both runs are retained in [raw samples](range-samples.csv). Even the 128-record ordered trial fell to 69.32× in one pair. The reverse result allows a regression. Revisit the fallback if real maps frequently arrive unordered. This compares two NullCycle parsers on the host, with a deliberately simple repeated-scan baseline. It says nothing about superiority over another OS or the speed of the booting kernel.

To reproduce from this branch with history available, use the same current test harness for both builds.

```sh
make ranges
git show 2408948f2e49:arch/i386/multiboot.c > build/reference.c
cc -std=c11 -Wall -Wextra -Werror -Iarch/i386 -O2 tests/ranges.c build/reference.c -o build/reference
build/reference
python3 tests/compare-ranges.py build/reference build/ranges > build/samples.csv
```

### Storage costs

The harness reserves 128 × 16 = 2,048 output bytes. A flat bitmap needs ceil(frames/8) bytes. At 16 MiB the bitmap costs only 512 bytes. At 512 MiB it costs 16 KiB, at 4 GiB 128 KiB, and at 64 GiB 2 MiB. These are representation costs for synthetic physical spans. The 64 GiB example tests address arithmetic only. A range summary does not support the same constant-time membership updates as a bitmap. Never substitute it unconditionally for a frame allocator.

## Next research question

After fault handling and safe ownership accounting, test whether untouched regions can stay in range form and acquire a local bitmap only on repeated allocation or fragmentation. For a 2 MiB region with 512 frames the bitset is 64 bytes. Four 16-byte runs already cost as much before headers. Measure conversion cost, synchronization, fragmentation and allocation p99 against flat bitmap and fixed-range controls. Convert only when future savings cover the work and the metadata, with a gap between promotion and demotion thresholds. Require identical ownership and failure behavior under replay. No online selector is enabled.

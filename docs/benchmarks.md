# M1 baseline · 17 December 2026

These numbers describe the original M1. See [M3a boot measurements](pc-boot.md) for the current build and [M2 experiments](efficiency.md) for the range parser.

The starting tree contained no executable kernel. These are the first observations, with no comparative speedup claim.

## Reproduce

From a fresh checkout on x86-64 Debian 13 run `make clean`, `make test`, `make repro` and `make bench` in sequence. The recorded environment used Linux 6.18.64, GCC 14.2.0, GNU ld 2.44, GNU Make 4.4.1, Python 3.12.16, QEMU 10.0.13 and SeaBIOS 1.16.3. The host reported a Xeon Platinum 8573C. CPU isolation, frequency and background load were uncontrolled. No KVM. The Makefile at the original M1 revision contains the compiler, linker and VM flags. `QEMU`, `CC`, `LD` and `PYTHON` can select equivalent tools. Clean when changing tools.

| Metric | Observed | M1 regression gate |
| --- | ---: | ---: |
| ELF including symbols and alignment | 4,944 B | ≤ 8,192 B |
| File-backed PT_LOAD bytes including header | 164 B | ≤ 256 B |
| Zero-fill stack reservation | 4,096 B | 4,096 B |
| Physical span including alignment gap | 8,192 B | 8,192 B |
| Handoff cases | 4/4 passed | 4/4, each within 5 s |
| Rebuild in another output directory | identical | byte-for-byte match |

The measured SHA-256 is `74de49c46dca5f69ad2ab9069d496a9a9fee4e951c849c0f878fd921e5686aed`. Reproducibility is scoped to the same toolchain. The memory span includes a gap between RX and RW segments. It excludes the loader, firmware and emulator. Reserved stack space is not peak stack use. These gates guard the M1 scope, not future feature sizes. Change them explicitly with evidence.

`make check` examines the ELF without running it. `make test` requires an exact diagnostic, CPL 0, IF and DF clear, HLT set and the instruction pointer immediately after the kernel's HLT. Separate test entry stubs corrupt EAX or clear EBX. No test-only exit device or stub is in the normal image. Each run uses a fresh log. The monitor parser depends on the x86 register display in QEMU.

## Host timing experiment

One 16 MiB QEMU PC with one qemu32 vCPU per launch, TCG, no NIC or disk. One warm-up discarded, then 21 consecutive process launches. Time starts before spawning QEMU and ends when the monitor reports the expected halt. Observations use a monotonic clock and a 2 ms polling sleep. Every timed run must pass the message and state checks.

Observed milliseconds in order

```text
123.343 105.412 101.249 129.551 129.447 200.769 97.568
164.849 120.730 110.212 103.957 133.140 110.105 158.834
102.324 97.393 93.914 115.094 118.322 103.249 102.855
```

Median **110.212 ms**, nearest-rank p95 **164.849 ms** (20th sorted observation). This includes process startup, firmware, loader, scheduling and monitor overhead. Use it to diagnose the test harness. It cannot establish kernel latency, idle power, minimum memory or hardware speed. The five-second timeout is a hang detector. No timing threshold is inferred from one noisy sample.

## Interactive host experiment

Run `make interactive` for correctness and `make bench-interactive` to collect a new trace. [Method, raw samples and replay results](interactive.md) distinguish native host durations from simulated deadlines and memory capacity. No boot target depends on these measurements.

## Future performance decisions

Freeze tool versions, CPU model, RAM, workload seed and offered load. Alternate reference and candidate in randomized pairs after warm-up, retain raw data and failures, and report median, tail, sample count and paired uncertainty. For p99 collect at least 1,000 operations per trial and repeat independent trials. Require a positive lower 95% confidence bound on the primary improvement and no hard-constraint violations. Increase samples if inconclusive. Report bytes, CPU cost of the measurement itself and the worst case separately. Use real counters and calibrated energy measurements on authorized hardware before making cycle or power claims.

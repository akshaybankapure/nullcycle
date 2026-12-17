# Dependency roadmap

M1 and the host-only M2 parser are implemented. Each row has an exit test. Update the baseline and the decision record when a change alters a measured budget or protection boundary.

| ID | Requires | Exit test |
| --- | --- | --- |
| M1 boot | Toolchain, QEMU | Verify ELF and reproducibility, two RAM configurations, two rejected handoffs, exact diagnostics and CPU halt. Passed. |
| M2 ranges | M1 | Host-test a bounded parser over supplied Multiboot memory-map bytes. Check record sizes, bounds, arithmetic overflow and reserved overlaps. Output sorted, disjoint usable page ranges or fail closed. Passed on synthetic inputs. |
| M3a faults | M1 | Own GDT and IDT. Inject a deliberate exception in QEMU, report its vector and halt deterministically. Keep external interrupts masked. |
| M3b frames | M2, M3a | Request memory information, validate readable spans and reserve the kernel, boot structures, modules and firmware. Exercise exhaustion, free/reuse and invalid frees against a host oracle and in both VMs. |
| M4 protection | M3b | Install page tables and guard pages. Fault on a guard access and a forbidden write. Compare resident pages and boot costs with M1. |
| P1 portability | M2, M3a | Repeat the entry, failure and fault tests on an independently built x86-64 port. Follow with ARM64 virt, then ARM32. Add RISC-V only with a board contract and tests. |
| M5 scheduling | M4 | Verify monotonic time, interrupt delivery, context save and bounded service for two runnable tasks. Capture overhead and wait distributions against round robin. |
| M6 services | M5 | Run an unprivileged task, reject invalid pointers, measure a service call across a protection boundary and contain a failed service. Revisit kernel placement. |
| R1 policy | M5, repeatable workload traces | Replay fixed versus adaptive policies offline. Require measurable net gain and no safety or fairness violations before a bounded online experiment. |
| R2 devices | M6, R1, safe device access | Test storage, networking or one accelerator individually. Measure transfer and isolation costs, unplug/failure behavior and CPU fallback before expanding support. |

Next is M3a. Use an emulated fault in an isolated test image to verify the exception vector, saved instruction pointer and deterministic halt. Keep interrupts masked. M3b must establish a readable, immutable map slice and exclude everything owned by the kernel and loader before publishing a single free frame. Never treat an absent map or parser failure as usable RAM.

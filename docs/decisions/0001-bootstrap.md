# 0001 · A reversible boot experiment

**Decision** — Use Multiboot v1, an i386 ELF, a small GNU assembly entry and freestanding C11 for M1. Defer the kernel protection model and long-term implementation language.

QEMU can load this ELF without a custom boot sector, disk, GRUB installation or a long-mode transition. A UEFI loader would exercise modern firmware but add a separate image format, boot-services lifecycle and memory map protocol. Starting on ARM virt would require a different toolchain, board contract and console. Neither is ruled out. A debug port is adequate for the emulator and has no hardware support implications.

## Kernel alternatives

| Option | What to measure | Security and development cost |
| --- | --- | --- |
| Modular monolithic | A direct call provides the reference cost. Measure shared code and private per-driver state. | Straightforward early interfaces and driver integration. A bad pointer in a privileged driver can corrupt the whole system. |
| Microkernel | Charge IPC, scheduling, buffer mapping, copies and server stacks per request. Batching may trade latency for throughput. | Enables isolated services and recovery with appropriate memory and DMA protection. Requires capabilities, IPC, service startup and failure protocols early. |
| Hybrid | Measure both paths and the resources of the bridge. | Can isolate risky services selectively. Two calling conventions, privilege decisions and recovery paths increase test and maintenance work. |

For a request with n crossings and b copied bytes, estimate extra CPU time as n times measured crossing cost plus b times copy cost per byte plus dispatch cost. Measure queue delay separately. At rate r requests/s the extra core fraction is r times extra CPU seconds/request. Validate the estimate with matched traces including contention and tail latency. The single privileged M1 call cannot answer this question.

After address spaces and IPC exist, compare one in-memory service using the same payloads in both placements. Inject a service fault, verify integrity and restart, and measure resident pages, p99 latency and throughput. Reject placements that violate the workload's isolation requirement regardless of speed. Decide per service only with evidence.

## Language alternatives

- C11 has a small freestanding toolchain here and a predictable assembly interface. Undefined behavior, bounds and lifetime errors remain our responsibility. Keep parsing isolated and exercise it with host sanitizers and malformed inputs.
- Rust with `no_std` merits a trial for the range parser. Compare target availability, unsafe surface, binary and stack sizes, compile time and identical test vectors. Hardware access and ABI glue still need review.
- Freestanding C++ offers value types and RAII. Define a policy for initialization, exceptions, RTTI and allocation before adopting it. A second runtime or toolchain needs a demonstrated benefit.
- Assembly is limited to CPU state and device access. Expanding it would multiply review and porting work.

Prior art and contracts consulted include [Multiboot 0.6.96, chapter 3](https://courses.cs.washington.edu/courses/cse451/25wi/documentation/multiboot.pdf), [xv6, chapter 2](https://pdos.csail.mit.edu/6.S081/2021/xv6/book-riscv-rev2.pdf), [seL4 IPC](https://docs.sel4.systems/Tutorials/ipc.html) and [Rust's embedded book](https://doc.rust-lang.org/embedded-book/intro/no-std.html). These are design references. No implementation code was imported.

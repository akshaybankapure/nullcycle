# Measuring the cost of a policy

The [host replay](policy-replay.md) evaluates the weighted objective on a read-only page lookup. The kernel contains no optimizer, workload classifier or sampling loop.

## Baseline and feasible decisions

Use a fixed policy b on a replayable workload and hardware configuration. For the same offered work and interval measure p99 response time L, joules per correct completion E, peak resident bytes M, CPU time spent measuring and deciding O, and useful completions per second T. Report failures and unfinished work separately so dropping requests cannot improve the score. With no completions, reject a throughput trial.

Let s_i be positive, frozen scales for this workload, such as a latency budget, available RAM or baseline throughput. Normalize x̂_i = x_i / s_i without clipping. For an unavailable measurement, omit its term and renormalize the remaining weights before a trial. Never treat an unknown cost as zero. A missing measurement needed for a hard constraint makes the candidate ineligible.

Minimize over feasible policies

$$J(π) = w_L L̂ + w_E Ê + w_M M̂ + w_O Ô - w_T T̂, \qquad w_i ≥ 0,\quad \sum_i w_i = 1.$$

Use dimensions once. L, E and T are end-to-end results including control costs. O separately prices scarce CPU time only when that is a specific objective. Report all raw metrics alongside J. A lower score cannot override memory reservations, access rules, thermal limits, correctness, deadlines or a minimum service share. Check weighted service for each continuously runnable task over an agreed window W. Its delivered CPU time must be at least its configured minimum fraction of available CPU time minus one quantum of slack. Admit only feasible shares.

Start with user-selected profiles and a fixed baseline. A small-memory profile can impose a tighter memory cap. A latency-sensitive workload can reserve CPU time. A many-core machine can price migrations and remote memory. Change weights only at a documented workload or capability boundary and re-score both options with the same weights.

## Cost of adaptation

Try a fixed set of k rules over d counters already collected at events. An offline scan costs O(kd) time, O(d) working space if candidates stream. Compare against a fixed O(1) decision before moving any computation into the kernel. With k and d bounded, still measure cycles, cache misses and state per core. No new polling thread.

For comparable windows, let G be the conservative lower bound on the improvement in score per window after recurring costs. Let C be the one-time switching cost expressed in the same normalized window units. Require H G > C plus a noise margin over H expected windows and a minimum residence time. Otherwise stay on the baseline. Revert if a constraint fails. If future dwell time is unknown, continue offline testing. Proposed gate for a first online trial is control CPU time below 1% of available CPU time, with positive net improvement in paired trials. This is a target, not a result.

## Experiments in dependency order

| Problem | Reference and candidate | Measurement and invariant |
| --- | --- | --- |
| Physical memory | Compare a frame bitmap (N frames cost ceil(N/8) bytes, worst scan N bits) with a sorted list of R free runs (O(R) storage and worst search). | Only complete usable pages, never reserved memory or duplicate live allocations. Track search steps, metadata, allocation failures and 1 − largest free run / total free pages. Report exhaustion separately. |
| Scheduling | Round robin with a FIFO queue has O(1) enqueue and dequeue. Compare weighted deficit accounting on identical arrivals. | Track ready wait, service shares and p99. For a stable queue check mean queue length ≈ admitted arrival rate × mean queue wait. This identity gives no tail guarantee. |
| Cache and SMP | Local queues first. Score a bounded number of steal candidates by saved queue time less migration, cache refill and remote access time. | Compare with no stealing. Only use idle capacity when expected savings are positive. Test starvation and lock contention under asymmetric load. |
| Power | Fixed operating point versus a hysteresis controller with two thresholds, rate limits and minimum dwell. | Measure joules per job, transitions, thermal excursions and deadline misses on instrumented hardware. Never infer watts from TCG time. |
| Offload | Compare CPU time with queue + setup + input bytes/bandwidth + device compute + return transfer + synchronization. | For linear per-item costs a CPU and b device including transfers, setup F breaks even only for a > b and batch size > F/(a−b). Validate results, buffer limits and tail latency. |
| Storage and network | Compare raw blocks with compression only when saved I/O time exceeds encode and decode time. Compare fixed queue limits with feedback under burst traces. | Check exact round trips, bounded expansion, loss, retransmission, goodput and p99 delay. |

Use checked integer arithmetic for sizes and counters. Test zero, boundary, overflow and wrap cases against a wider host reference before replacing division or introducing fixed-point arithmetic. Machine learning needs a reproducible win over the cheapest deterministic rule including model storage, inference, updates and fallback.

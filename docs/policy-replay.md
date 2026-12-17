# Adaptive resource selection · host experiment

**Decision** — Keep the scorer out of the kernel. A table learned the same choices as a simple batch-size rule, and collecting the data cost more than the rule saved. A change in the price of memory did change the preferred lookup method. Test infrequent profile updates against real traces before adding a controller.

## Decision and constraints

For each batch, answer whether each queried frame belongs to a supplied set of usable ranges. The two candidates are binary search over those ranges and a 64-byte bitmap built from scratch. Both use the same input and return one byte per query. This tests read-only membership, with no allocation, freeing, ownership transfer or frame writes.

[The host scorer](../research/policy.c) accepts nonnegative weights and positive scales from its caller. For a profile p and feasible methods F, it minimizes

$$J_p(a) = \frac{w_L L_a/s_L + w_E E_a/s_E + w_M M_a/s_M + w_O O_a/s_O - w_T T_a/s_T}{\sum_i w_i}, \qquad a \in F.$$

A caller must first verify correctness, safety and any service obligations. A required upper bound or throughput floor applies even to a zero-weight metric. Missing required readings reject the candidate. Drop unavailable soft metrics across the entire profile before comparison. Invalid profiles or no feasible method return the option count as a sentinel. Lower scores win. Scores may cross zero, so only compare differences within a profile.

For k actions and d metrics a scan takes O(kd) time and O(1) additional storage. For a feasible incumbent and uniform switching cost C, switch only if the estimated improvement over H windows exceeds C plus a margin. Keep the incumbent on a tie. The test suite checks this rule against 3,645 small integer cases. Real migrations can have asymmetric costs. They would need per-transition estimates and a fresh feasibility check.

In this test each independent batch can use either method without carrying state across batches. Bitmap construction and dispatch are timed in every call. Additional switching cost is zero. For q queries, r runs, f free frames and N addressable frames, search takes O(q log r) time. Building and using the bitmap takes O(N/word_bits + f + q) time. The replay uses doubles on the host only.

## Workload and assumptions

Each input is a synthetic 2 MiB region of 512 4 KiB frames with 32 sorted runs of eight free frames. The offset within each 16-frame slot varies. A separate byte oracle checks every answer outside the timed lookup. All strategies receive identical held-out queries within each pair. Training and testing use different maps. This small workload is designed to test the cost crossover, not to represent an application distribution.

| Term | Host measurement | Scale | Raw weight |
| --- | --- | ---: | ---: |
| L | Nearest-rank p99 batch service time | 2,000 ns | 45 |
| E | Unavailable, omitted for everyone | unused | 0 |
| M | Extra bitmap storage per batch, capped at 64 bytes | 64 bytes | 10 |
| O | Calibration wall time divided by 6,144 evaluated batches | 1,000 ns/batch | 5 |
| T | Correct queries divided by summed timed batch durations | 250 million/s | 40 |

These scales and weights are experimental choices. M excludes common input/output buffers, compiler stack layout, table bytes and benchmark data. O is a setup-time proxy, not an energy or CPU reading. It includes timing, correctness verification and sorting the calibration samples. Run-time decision cost is already in L and T. T excludes setup and verification. The separate setup charge avoids counting calibration twice. The fixed cutoff receives its pilot tuning for free as an offline rule. Cached scores can only be reused while the profile, capability limits and class definitions remain valid.

## Results from 17 December 2026

The pilot used seed 1729 and suggested bitmap lookup for 32 and 512 queries, search for four. Freeze the cutoff at 32 for the comparison. Only three sizes were tested. The precise crossover is unknown.

GCC 14.2.0, -O2, x86-64 Linux, host-reported Xeon Platinum 8573C, shared machine, CLOCK_MONOTONIC. The [replay](../research/replay.c) uses seed 0x4e430002, 21 paired trials and randomized evaluation order. Each trial calibrates both methods with 512 batches per class. It then interleaves 2,048 new batches per class. The adaptive versions use identical frozen calibration data. One evaluates both estimated scores per batch, the other precomputes three choices. We charge each adaptive strategy its own equivalent setup cost. Timing includes the clock boundary, which matters for short batches.

| Strategy | Median J with setup | Median J excluding setup | Median setup ns/batch |
| --- | ---: | ---: | ---: |
| Search every time | 4.7926 | 4.7926 | 0 |
| Rebuild bitmap every time | −0.0880 | −0.0880 | 0 |
| Pilot cutoff | **−0.1561** | **−0.1561** | 0 |
| Recompute scores per batch | −0.0077 | −0.1008 | 1,736.3 |
| Cache three choices | −0.0420 | −0.1359 | 1,736.4 |

Each trial averages the three class scores equally. Columns are separate medians. Across the 21 pairs, cutoff J minus adaptive J had median −0.1281 for rescoring and −0.1068 for caching. The sixth and sixteenth ordered paired differences were [−0.1751, −0.0987] and [−0.1426, −0.0532]. Shared-host variability limits generalization. Setup consumed a median 77.31% of cached setup plus measured service time at this short horizon. That is a wall-time fraction. The [proposed CPU budget](math-models.md) remains unverified.

### Which choices depend on the weights?

Retrospectively score the two fixed methods on each paired observation. With unchanged scales and other weights, the bitmap is preferable when

$$45(L_{search}-L_{bitmap})/2000 + 40(T_{bitmap}-T_{search})/(250\cdot10^6) > w_M.$$

The extra bitmap is one full memory scale. Equal setup costs and the common weight denominator cancel. For 32 queries the bitmap wins in 21/21 pairs at memory weight 10, and 0/21 at weight 50. Four queries always favor search, and 512 always favor the bitmap under these two profiles. A zero-byte scratch cap excludes the bitmap regardless of score. This sensitivity check uses held-out measurements after the fact. It is not a prediction result.

## Reproduce and decide

```sh
make policy
make bench-policy
python3 research/report.py docs/policy-samples.csv
```

The second command writes fresh observations to `build/policy.csv`. The last command verifies and summarizes the [recorded sample](policy-samples.csv). The kernel does not link these files.

Next, use recorded allocation traces, variable run counts, contention and a longer reuse horizon. Measure total metadata, instrumented energy and control CPU time. A viable controller should reuse existing counters, refresh choices on material input changes, invalidate stale choices immediately on hard limits, and outperform a tuned fixed rule after all costs. Do not generalize the cutoff to real hardware.

Prior work consulted includes [Lin et al. on switching costs](https://www.microsoft.com/en-us/research/publication/dynamic-right-sizing-for-power-proportional-data-centers/) and [Linux energy-aware scheduling](https://docs.kernel.org/7.2/scheduler/sched-energy.html). No implementation code was imported.

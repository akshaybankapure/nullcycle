# UI frame deadlines under CPU inference load

**Decision** — Keep per-buffer damage tracking as the first compositor candidate. Leave AI chunk size open. Two captures agreed on the rendering result and disagreed on whether smaller inference units improved responsiveness. All experiments run on a development host. No display server, inference engine or scheduler runs in the boot image.

## Reproduce

Run from the repository root with a C11 host compiler and Python 3.

```sh
make interactive
python3 -B research/frame_budget.py docs/interactive-samples.csv
python3 -B research/frame_budget.py docs/interactive-repeat.csv
make bench-interactive
```

The first command tests correctness. The next two replay [capture A](interactive-samples.csv) and [capture B](interactive-repeat.csv). The last collects new data in `build/interactive.csv`. The host reported AMD EPYC 9V74, Linux 6.18.64, GCC 14.2.0 at `-O3` and Python 3.12.16. CPU placement, frequency and competing work were uncontrolled. Each capture uses a fixed seed, 64 warm-up iterations for calibration and 1,024 evaluation iterations. The clock measures elapsed monotonic time, including any host stalls. Report medians and nearest-rank p99. Two captures on one shared host are exploratory.

## Where the UI work went

The [C harness](../research/interactive.c) paints two translucent rectangles (480×300 and 192×120) over a 1920×1080 background. Each 128-frame cycle includes movement, overlap, a stationary interval and a background replacement. Each strategy alternates two destination buffers. Order rotates from a seeded starting strategy each frame. Background generation and output comparisons are outside the timed section.

| Strategy | Average destination pixels written per frame | A median / p99 µs | B median / p99 µs |
| --- | ---: | ---: | ---: |
| Restore full background and repaint | 2,240,640 | 1,044.70 / 5,168.60 | 1,075.57 / 4,018.90 |
| Restore one bounding box and repaint | 733,074 | 403.63 / 4,120.71 | 407.45 / 3,957.92 |
| Restore old footprints separately and repaint | 285,570 | 193.51 / 1,947.19 | 201.89 / 1,996.44 |

Each destination remembers its own previous layer positions and background generation. Restore the old areas from the base, then paint both current layers back to front. This erases stale pixels even when layers cross. Skip identical scenes. A new background forces a full restore on **both** buffers as each returns. Every output matched the full redraw byte for byte. A real compositor also needs clipping, content change tracking, transforms, effects and invalidation after buffer loss.

Split redraw reduced logical destination stores by **87.3%** on this scene. The ratios of median full to split time were **5.40× and 5.33×**. Counts include overlap, exclude reads and scanout, and say nothing directly about DRAM traffic or joules. For summed layer area A, split work on a moving frame costs O(A) with O(number of layers) history per buffer. Full invalidation costs O(width × height + A). Many overlapping or fullscreen layers can erase the benefit. Test a full redraw fallback before extending this strategy to larger scenes.

## When to interrupt AI work

The synthetic work unit is a 4096×4096 signed int8 matrix-vector projection. Reuse 16 MiB of weights with fresh inputs. Compare a whole projection against 16 chunks of 256 complete output rows, alternating measurement order. Each int32 sum is bounded in magnitude by 4096 × 127² = 66,064,384. All results matched exactly, with an independent int64 check for the first three inputs. Both paths do the same arithmetic. Chunking adds scheduling opportunities and dispatch costs.

| Native projection | A median / p99 µs | B median / p99 µs |
| --- | ---: | ---: |
| Whole | 1,369.12 / 5,825.46 | 1,342.23 / 4,961.79 |
| Sum of 16 slice times | 1,369.17 / 5,009.94 | 1,338.43 / 6,470.63 |

The [offline replay](../research/frame_budget.py) serializes the separately timed operations on one worker. Release frame i at floor(i × 10⁹ / Hz) ns. Its deadline is the next release. A ready frame wins at the next chunk boundary. Carry late work forward without dropping frames. Fill slack with backlogged AI work, counting only whole projections completed by the horizon. The guarded variant starts a slice only if remaining slack covers the training p99 (372,479 ns A, 423,383 ns B) plus dispatch. The next actual duration is unknown at admission.

Sweep 60, 120 and 240 Hz, dispatch costs of 0, 1 and 10 µs per compute unit, three redraw strategies and three compute policies. Rotate the repeated AI sequence by offsets of 0, 64, …, 960 projections. These 16 alignments test sensitivity and reuse the same observations. They are not independent trials. Replay costs O(frames + issued chunks) plus O(frames log frames) to sort responses for p99. Each admission is O(1). No online optimizer is assumed.

### Simulated 120 Hz results with 1 µs assumed dispatch

All rows use split redraw. Report median p99 release-to-render time, median completed projections per second and the full range of missed frames across offsets.

| Capture | AI policy | p99 ms | Projections/s | Misses per 1,024 |
| --- | --- | ---: | ---: | ---: |
| A | Whole | 5.943 | 603.2 | 0–3 |
| A | Sliced | 3.214 | 584.8 | 0–1 |
| A | Guarded | 2.856 | 566.1 | 0–2 |
| B | Whole | 4.644 | 590.0 | 0 |
| B | Sliced | 25.760 | 562.7 | 19–28 |
| B | Guarded | 24.324 | 542.8 | 17–26 |

The largest slice took 8.60 ms in A and **43.38 ms** in B. The trace cannot distinguish CPU execution from descheduling. A single long sample recurs when replay wraps the AI sequence. A guard calibrated on ordinary slices cannot stop one already in progress. Replaying independent timings omits cache disruption at a real context switch, actual input queues, GPU contention and display scanout. Projections/s cannot predict model tokens/s.

For a sensitivity test, reserve half a period for the rest of the display pipeline. Require render p99 within the other half and at most one miss per 1,024 frames **at every offset**, then maximize median completed work. At 1 µs dispatch both captures picked split/whole at 60 Hz. At 120 Hz only A found a feasible candidate (split/sliced). Neither did at 240 Hz. Requiring zero misses ruled out every candidate at 120 Hz in both captures. These are experimental targets.

Using the [blocking bound](math-models.md#interactive-workloads) with observed split maxima and 1 µs dispatch leaves 2.973 ms in A and 5.027 ms in B for one uninterrupted compute unit at 120 Hz. Both observed slice maxima exceeded their respective budgets. Next measure CPU time alongside wall time, run the workloads together with timer preemption, and validate on separate traces before deciding how to schedule work.

## What fits in memory

A single strategy with two packed 32-bit surfaces and a base image needs 24,883,200 bytes at 1080p. Redrawing fewer pixels does not shrink this reservation. The validation harness keeps all three strategies for comparison. The [capacity model](math-models.md#memory-admission) uses one. For illustration reserve 384 MiB of a 512 MiB budget for all other costs. Assume 24 layers, 8 KV heads, dimension 128, two-byte elements and 16-token blocks. This gives 96 KiB per token.

| Surface size | Single stream tokens | Tokens each for two streams |
| --- | ---: | ---: |
| 1280×720 | 1,248 | 624 |
| 1920×1080 | 1,104 | 544 |
| 3840×2160 | 352 | 176 |

This is a capacity example. No model was loaded or shown to fit the fixed reserve. Measure weights and peak workspace first. Refuse an over-budget request or offer a smaller context explicitly. Account for additional surfaces and device copies before admitting more work.

## Prior work

- [Wayland surface damage](https://wayland.freedesktop.org/docs/html/apa.html) and [DRM plane damage](https://docs.kernel.org/6.18/gpu/drm-kms.html) motivate tracking changed regions and preserving a full repaint path.
- [Deadline scheduling and bandwidth isolation](https://docs.kernel.org/scheduler/sched-deadline.html) and [RTGPU](https://arxiv.org/abs/2101.10463) inform the distinction between time reservations and blocking on compute work.
- [PagedAttention](https://arxiv.org/abs/2309.06180) motivates block-based KV accounting. [Sarathi-Serve](https://arxiv.org/abs/2403.02310) studies chunked prefill. The experiment here uses simple CPU row partitions and a capacity calculation. It implements neither serving system.

These are design references. No external source code, model weights or runtime was imported.

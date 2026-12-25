"""Serial deadline replay over measured host service times. No kernel linkage."""
import csv
from dataclasses import dataclass
import statistics
import sys

NS = 1_000_000_000
UI = ("full", "box", "split")
SLICES = 16


def p99(values):
    return sorted(values)[(99 * len(values) + 99) // 100 - 1]


def context_budget(available, fixed, width, height, layers, heads, dim,
                   element_bytes, streams=1, block=16):
    """Equal token capacity per stream after two buffers and a base image."""
    dimensions = (width, height, layers, heads, dim, element_bytes, streams, block)
    if min(available, fixed) < 0 or min(dimensions) <= 0:
        raise ValueError("invalid capacity or dimensions")
    slack = available - fixed - 3 * width * height * 4
    if slack < 0:
        return None  # the base workload itself does not fit
    per_block = block * streams * 2 * layers * heads * dim * element_bytes
    return (slack // per_block) * block


@dataclass(frozen=True)
class Result:
    missed: int
    response_p99_ns: int
    completed: int
    frames: int
    horizon_ns: int

    @property
    def rate(self):
        return self.completed * NS / self.horizon_ns


def replay(ui, chunks, per_job, hz, dispatch_ns, guard_ns=0, offset_jobs=0):
    """Render first at each release. An AI chunk in flight cannot be interrupted."""
    if (not ui or not chunks or per_job < 1 or len(chunks) % per_job or
            not 0 < hz <= NS or min(dispatch_ns, guard_ns, offset_jobs) < 0 or
            min(ui) < 0 or min(chunks) <= 0):
        raise ValueError("invalid trace")
    horizon = len(ui) * NS // hz
    offset = offset_jobs * per_job
    now = issued = completed = missed = 0
    responses = []
    for i, cost in enumerate(ui):
        release = i * NS // hz
        deadline = (i + 1) * NS // hz
        now = max(now, release) + cost
        responses.append(now - release)
        missed += now > deadline
        # Only the guard estimated on the training prefix can influence admission.
        # Duration of this chunk is revealed after the decision.
        while now < deadline and deadline - now >= guard_ns + dispatch_ns:
            now += dispatch_ns + chunks[(offset + issued) % len(chunks)]
            issued += 1
            if issued % per_job == 0 and now <= horizon:
                completed += 1
    return Result(missed, p99(responses), completed, len(ui), horizon)


def load(path):
    with open(path, newline="") as stream:
        rows = [{k: int(v) for k, v in row.items()} for row in csv.DictReader(stream)]
    if len(rows) != 1088 or any(row["frame"] != i for i, row in enumerate(rows)):
        raise ValueError("expected 64 warm-up and 1024 evaluation frames in order")
    for row in rows:
        if (min(row.values()) < 0 or row["full_px"] != 2240640
                or not 0 <= row["split_px"] <= row["full_px"]
                or not 0 <= row["box_px"] <= row["full_px"]):
            raise ValueError("invalid pixel counts or times")
    return rows[:64], rows[64:]


def chunks(rows):
    return [row[f"s{s}_ns"] for row in rows for s in range(SLICES)]


def blocking_budget(ui_bound_ns, hz, dispatch_ns):
    """Sufficient per-chunk time limit, conditional on a valid UI cost bound."""
    if min(ui_bound_ns, dispatch_ns) < 0 or not 0 < hz <= NS:
        raise ValueError("invalid timing budget")
    return max(0, NS // hz - ui_bound_ns - dispatch_ns)


def select(candidates, allowed_misses):
    """Offline only. Maximize median goodput after every offset clears both limits."""
    best, rate = None, 0
    for name, trials in candidates.items():
        if any(r.missed > allowed_misses or
               2 * r.response_p99_ns * r.frames > r.horizon_ns for r in trials):
            continue
        median = statistics.median(r.rate for r in trials)
        if median > rate:
            best, rate = name, median
    return best


def report(path):
    warm, rows = load(path)
    guard = p99(chunks(warm))
    whole = [r["whole_ns"] for r in rows]
    sliced = chunks(rows)
    print("native path   median_us    p99_us    average destination pixels")
    ui = {}
    for name in UI:
        ui[name] = values = [r[name + "_ns"] for r in rows]
        pixels = statistics.mean(r[name + "_px"] for r in rows)
        print(f"{name:12} {statistics.median(values)/1000:10.2f} {p99(values)/1000:9.2f} {pixels:12.0f}")
    for name, values in (("whole", whole), ("sliced", [sum(sliced[i:i+SLICES])
                                                       for i in range(0, len(sliced), SLICES)])):
        print(f"{name:12} {statistics.median(values)/1000:10.2f} {p99(values)/1000:9.2f}")
    print(f"training slice p99 = {guard} ns")
    print("largest observed whole and slice (ns)", max(whole), max(sliced))
    print("conditional slice budgets (ns), split redraw sample maximum, 1 us dispatch")
    for hz in (60, 120, 240):
        print(hz, "Hz", blocking_budget(max(ui["split"]), hz, 1000))
    print("modeled Hz dispatch_us redraw AI misses(median/min/max) p99_ms(median) jobs/s(median)")
    for hz in (60, 120, 240):
        for charge in (0, 1000, 10000):
            candidates = {}
            for name in UI:
                for policy, work, pieces, reserve in (
                    ("whole", whole, 1, 0),
                    ("sliced", sliced, SLICES, 0),
                    ("guard", sliced, SLICES, guard),
                ):
                    trials = [replay(ui[name], work, pieces, hz, charge, reserve, offset)
                              for offset in range(0, len(rows), 64)]
                    candidates[name + "/" + policy] = trials
                    misses = [r.missed for r in trials]
                    p99_ms = statistics.median(r.response_p99_ns for r in trials) / 1e6
                    rate = statistics.median(r.rate for r in trials)
                    print(hz, charge // 1000, name, policy,
                          f"{statistics.median(misses):g}/{min(misses)}/{max(misses)}",
                          f"{p99_ms:.3f}", f"{rate:.1f}")
            for limit in (0, 1):
                choice = select(candidates, limit)
                print(f"half-period p99, {hz} Hz, {charge//1000} us, <= {limit} misses:",
                      choice or "infeasible")
    print("illustrative 512 MiB envelope, 384 MiB other costs, tokens per stream")
    for width, height in ((1280, 720), (1920, 1080), (3840, 2160)):
        print(width, height, *(context_budget(512 << 20, 384 << 20, width, height,
                                             24, 8, 128, 2, streams)
                               for streams in (1, 2)))


if __name__ == "__main__":
    report(sys.argv[1])

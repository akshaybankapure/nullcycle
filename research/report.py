"""Summarize paired replays. Negative scores are valid. Never divide scores."""
import csv
from math import isclose, isfinite
from statistics import mean, median
import sys

policies = ("search", "bitmap", "cutoff", "rescore", "cached")
pairs = range(1, 22)
classes = (4, 32, 512)
rows = {}
with open(sys.argv[1], newline="") as stream:
    for row in csv.DictReader(stream):
        key = int(row["pair"]), row["policy"], int(row["queries"])
        if key in rows or key[0] not in pairs or key[1] not in policies or key[2] not in classes:
            raise ValueError(f"unexpected row {key}")
        latency, memory, setup, throughput, score = (float(row[name]) for name in (
            "p99_ns", "scratch_bytes", "setup_ns_per_batch", "queries_per_s", "score"))
        expected = .45*latency/2000 + .10*memory/64 + .05*setup/1000 - .40*throughput/250e6
        if (not all(map(isfinite, (latency, memory, setup, throughput, score)))
                or min(latency, setup) < 0 or throughput <= 0
                or memory != {"search": 0, "bitmap": 64}[row["choice"]]
                or not isclose(score, expected, rel_tol=0, abs_tol=1e-8)):
            raise ValueError(f"invalid score or observation {key}")
        rows[key] = latency, memory, setup, throughput, score

scores = {}
print("median over 21 trials, equal batch counts per class")
print("strategy  J       warm J  setup ns/batch  setup %  bitmap uses (4/32/512)")
for policy in policies:
    full, warm, costs, shares = [], [], [], []
    for pair in pairs:
        batch = [rows[pair, policy, n] for n in classes]
        setup = mean(r[2] for r in batch)
        service = mean(n * 1e9 / r[3] for n, r in zip(classes, batch))
        full.append(mean(r[4] for r in batch))
        warm.append(full[-1] - .05*setup/1000)
        costs.append(setup)
        shares.append(100 * setup / (setup + service))
    counts = [sum(rows[i, policy, n][1] == 64 for i in pairs) for n in classes]
    scores[policy] = full
    print(f"{policy:8} {median(full):7.4f} {median(warm):7.4f} {median(costs):13.1f}"
          f" {median(shares):8.2f}   " + "/".join(map(str, counts)))

print("paired J gain vs cutoff (positive favors adaptive), median [6th, 16th]")
for policy in ("rescore", "cached"):
    gains = sorted(ref - test for ref, test in zip(scores["cutoff"], scores[policy]))
    print(f"{policy:8} {median(gains):+.4f} [{gains[5]:+.4f}, {gains[15]:+.4f}]")

# Counterfactual sensitivity only. Keep the other raw weights at 45, 5 and 40.
# Both static candidates have zero calibration cost. Division by the common
# total weight cannot change the preferred policy.
print("offline bitmap choices out of 21 pairs at memory weights 10, 50 and cap 0")
for n in classes:
    savings = []
    for i in pairs:
        a, b = rows[i, "search", n], rows[i, "bitmap", n]
        savings.append(45 * (a[0] - b[0]) / 2000 + 40 * (b[3] - a[3]) / 250e6)
    print(n, *(sum(g > w for g in savings) for w in (10, 50)),
          sum(rows[i, "bitmap", n][1] <= 0 and g > 10
              for i, g in enumerate(savings, 1)))

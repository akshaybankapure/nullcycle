"""Print paired process CPU times in ns/map. Pass baseline and candidate binaries."""
import random
import subprocess
import sys


def sample(exe):
    lines = subprocess.check_output([exe, "--bench"], text=True).splitlines()
    values = {}
    for line in lines:
        if line.endswith(" ns/map"):
            n, order, value, _ = line.split()
            values[n + "_" + order] = float(value)
    if len(values) != 8 or min(values.values()) <= 0:
        raise RuntimeError("invalid sample")
    return values


_, baseline, candidate = sys.argv
randomizer = random.Random(1729)
keys = list(sample(baseline))
if list(sample(candidate)) != keys:
    raise RuntimeError("mismatched cases")
print("pair,build," + ",".join(keys))
for pair in range(1, 22):
    runs = [("reference", baseline), ("candidate", candidate)]
    randomizer.shuffle(runs)
    for name, binary in runs:
        result = sample(binary)
        print(pair, name, *(result[k] for k in keys), sep=",", flush=True)

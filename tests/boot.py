"""Exercise the actual halt loop via QEMU's monitor, with no in-kernel test exit."""
import json
from pathlib import Path
import re
import signal
import statistics
import subprocess
import sys
import tempfile
import time

build, mode, *vm = sys.argv[1:]
ok = b"NullCycle: kernel entered\n"
reject = b"NullCycle: invalid handoff\n"


def timeout(*_):
    raise TimeoutError("QEMU exceeded the 5 second boot deadline")


def command(proc, name, **kwargs):
    print(json.dumps({"execute": name, "arguments": kwargs}), file=proc.stdin, flush=True)
    for line in proc.stdout:
        reply = json.loads(line)
        if "event" in reply:
            continue
        if "error" in reply:
            raise RuntimeError(reply["error"])
        return reply["return"]
    raise RuntimeError("unexpected QEMU exit")


def boot(name, ram, expected):
    image = Path(build) / (name + ".elf")
    symbols = subprocess.check_output(["nm", str(image)], text=True)
    target = re.search(r"^([0-9a-f]+) T after_halt$", symbols, re.M)[1]
    with tempfile.TemporaryDirectory() as directory:
        log = Path(directory) / "debug"
        args = vm + ["-m", ram, "-kernel", str(image), "-debugcon", "file:" + str(log),
                     "-qmp", "stdio"]
        if mode == "trace":
            trace = Path(directory) / "trace"
            args[args.index("-accel") + 1] = "tcg,one-insn-per-tb=on"
            args += ["-d", "exec,nochain", "-dfilter", "0x100000..0x100fff", "-D", str(trace)]
        start = time.monotonic_ns()
        with subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              text=True) as proc:
            signal.alarm(5)
            try:
                if "QMP" not in json.loads(proc.stdout.readline()):
                    raise RuntimeError("missing QMP greeting")
                command(proc, "qmp_capabilities")
                while True:
                    if log.exists() and log.stat().st_size:
                        regs = command(proc, "human-monitor-command",
                                       **{"command-line": "info registers"})
                        if "EIP=" + target in regs and "HLT=1" in regs:
                            break
                    if proc.poll() is not None:
                        raise RuntimeError("guest stopped before halt")
                    time.sleep(0.002)
                ms = (time.monotonic_ns() - start) / 1e6
                flags = int(re.search(r"EFL=([0-9a-f]+)", regs)[1], 16)
                if flags & 0x600 or "CPL=0" not in regs:
                    raise RuntimeError("wrong privilege or IF/DF set")
                actual = log.read_bytes()
                if actual != expected:
                    raise RuntimeError(f"{name}: unexpected output {actual!r}")
                if mode == "trace":
                    # QEMU logs one execution block per instruction here. REP can
                    # perform multiple I/O operations in a single block.
                    pcs = [int(pc, 16) for pc in re.findall(
                        r"^Trace 0: .*?\[[0-9a-f]+/([0-9a-f]+)/", trace.read_text(), re.M)]
                    entry = int(re.search(r"^([0-9a-f]+) T _start$", symbols, re.M)[1], 16)
                    if not pcs or pcs[0] != entry or pcs[-1] != int(target, 16) - 1:
                        raise RuntimeError("incomplete kernel trace")
                    print(f"entry through HLT: {len(pcs)} TCG blocks, {len(actual)} debug bytes")
                return ms
            finally:
                signal.alarm(0)
                proc.kill()


signal.signal(signal.SIGALRM, timeout)
if mode == "test":
    for case in [("nullcycle", "16M", ok), ("nullcycle", "512M", ok),
                 ("bad_magic", "16M", reject), ("null_info", "16M", reject)]:
        boot(*case)
        print("PASS", *case[:2], "message and halt")
elif mode == "trace":
    boot("nullcycle", "16M", ok)
elif mode == "bench":
    print(subprocess.check_output([vm[0], "--version"], text=True).splitlines()[0])
    boot("nullcycle", "16M", ok)  # exclude one warm-up
    samples = [boot("nullcycle", "16M", ok) for _ in range(21)]
    print("launch to observed halt (ms):", *(round(x, 3) for x in samples))
    print(f"median={statistics.median(samples):.3f} ms p95={sorted(samples)[19]:.3f} ms")
else:
    raise SystemExit("expected test, trace or bench")

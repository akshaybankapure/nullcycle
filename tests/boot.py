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


def symbol(symbols, name):
    return re.search(rf"^([0-9a-f]+) T {name}$", symbols, re.M)[1]


def fault(vector, error):
    def expected(symbols):
        eip = int(symbol(symbols, "fault_site"), 16)
        return f"NullCycle: exception {vector} error 0x{error:08x} eip 0x{eip:08x}\n".encode()
    return expected


def check_descriptors(regs):
    for pattern, detail in [(r"^CS =0008 ", "CS is not the kernel code selector"),
                            (r"^SS =0010 ", "SS is not the kernel data selector"),
                            (r"^DS =0010 ", "DS is not the kernel data selector"),
                            (r"^GDT=\s+[0-9a-f]+ 00000017\r?$", "GDT limit is not three entries"),
                            (r"^IDT=\s+[0-9a-f]+ 000000ff\r?$", "IDT limit is not 32 gates")]:
        if not re.search(pattern, regs, re.M):
            raise RuntimeError(detail)


def boot(name, ram, expected):
    image = Path(build) / (name + ".elf")
    symbols = subprocess.check_output(["nm", str(image)], text=True)
    target = symbol(symbols, "after_halt")
    if callable(expected):
        expected = expected(symbols)
    with tempfile.TemporaryDirectory() as directory:
        log = Path(directory) / "debug"
        args = vm + ["-m", ram, "-kernel", str(image), "-debugcon", "file:" + str(log),
                     "-qmp", "stdio"]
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
                check_descriptors(regs)
                actual = log.read_bytes()
                if actual != expected:
                    raise RuntimeError(f"{name}: unexpected output {actual!r}")
                return ms
            finally:
                signal.alarm(0)
                proc.kill()


signal.signal(signal.SIGALRM, timeout)
if mode == "test":
    for case in [("nullcycle", "16M", ok), ("nullcycle", "512M", ok),
                 ("bad_magic", "16M", reject), ("null_info", "16M", reject),
                 ("fault_de", "16M", fault(0, 0)), ("fault_bp", "16M", fault(3, 0)),
                 ("fault_ud", "16M", fault(6, 0)), ("fault_gp", "16M", fault(13, 0x18))]:
        boot(*case)
        print("PASS", *case[:2], "message, descriptors and halt")
elif mode == "bench":
    print(subprocess.check_output([vm[0], "--version"], text=True).splitlines()[0])
    boot("nullcycle", "16M", ok)  # exclude one warm-up
    samples = [boot("nullcycle", "16M", ok) for _ in range(21)]
    print("launch to observed halt (ms):", *(round(x, 3) for x in samples))
    print(f"median={statistics.median(samples):.3f} ms p95={sorted(samples)[19]:.3f} ms")
else:
    raise SystemExit("expected test or bench")

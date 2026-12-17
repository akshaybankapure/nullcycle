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
ok = b"NullCycle: kernel entered"
reject = b"NullCycle: invalid handoff"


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
    addresses = {key: int(addr, 16) for addr, key in
                 re.findall(r"^([0-9a-f]+) \w (\w+)$", symbols, re.M)}
    target = f"{addresses['after_halt']:08x}"
    if name.startswith("fault_"):
        vector, error = expected
        expected = (f"NullCycle: fault {vector:02X} EIP={addresses['fault_site']:08X} "
                    f"ERR={error:08X}").encode()
    with tempfile.TemporaryDirectory() as directory:
        screen = Path(directory) / "vga"
        args = vm + ["-m", ram, "-display", "none", "-qmp", "stdio"]
        if mode == "iso":
            args += ["-boot", "d", "-cdrom", str(image.with_suffix(".iso"))]
        else:
            args += ["-kernel", str(image)]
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
                for key, limit in (("gdt", 23), ("idt", 255)):
                    pattern = rf"{key.upper()}=\s+{addresses[key]:08x} {limit:08x}"
                    if not re.search(pattern, regs):
                        raise RuntimeError(f"unexpected {key} base or limit")
                for segment in ("CS", "SS", "DS", "ES", "FS", "GS"):
                    selector = "0008" if segment == "CS" else "0010"
                    if f"{segment} ={selector}" not in regs:
                        raise RuntimeError(f"wrong {segment} selector")
                command(proc, "pmemsave", val=0xb8000, size=160, filename=str(screen))
                cells = screen.read_bytes()
                attributes = bytearray([0x0f] * 80)
                if name.startswith("fault_"):
                    for column, length in ((17, 2), (24, 8), (37, 8)):
                        attributes[column:column + length] = bytes([0x0c] * length)
                if cells[::2] != expected.ljust(80) or cells[1::2] != attributes:
                    raise RuntimeError(f"{name}: unexpected VGA row {cells[::2]!r}")
                if mode == "trace":
                    # A repeated string instruction can cover multiple transfers.
                    pcs = [int(pc, 16) for pc in re.findall(
                        r"^Trace 0: .*?\[[0-9a-f]+/([0-9a-f]+)/", trace.read_text(), re.M)]
                    entry = addresses["_start"]
                    if not pcs or pcs[0] != entry or pcs[-1] != int(target, 16) - 1:
                        raise RuntimeError("incomplete kernel trace")
                    print(f"entry through HLT: {len(pcs)} TCG blocks, {len(expected)} status bytes")
                return ms
            finally:
                signal.alarm(0)
                proc.kill()


signal.signal(signal.SIGALRM, timeout)
if mode == "test":
    for case in [("nullcycle", "16M", ok), ("nullcycle", "512M", ok),
                 ("bad_magic", "16M", reject), ("null_info", "16M", reject),
                 ("fault_ud", "16M", (6, 0)), ("fault_gp", "16M", (13, 0x18))]:
        boot(*case)
        print("PASS", *case[:2], "message and halt")
elif mode == "iso":
    for ram in ["16M", "512M"]:
        boot("nullcycle", ram, ok)
        print("PASS BIOS / GRUB", ram, "VGA, CPU tables and halt")
elif mode == "trace":
    boot("nullcycle", "16M", ok)
elif mode == "bench":
    print(subprocess.check_output([vm[0], "--version"], text=True).splitlines()[0])
    boot("nullcycle", "16M", ok)  # exclude one warm-up
    samples = [boot("nullcycle", "16M", ok) for _ in range(21)]
    print("launch to observed halt (ms):", *(round(x, 3) for x in samples))
    print(f"median={statistics.median(samples):.3f} ms p95={sorted(samples)[19]:.3f} ms")
else:
    raise SystemExit("expected test, iso, trace or bench")

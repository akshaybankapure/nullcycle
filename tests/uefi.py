"""Check the 64-bit UEFI images, then boot them on emulated machines.

QEMU stands in for hardware here. The kernel has no emulator-specific code.
"""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
from struct import unpack_from
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parent.parent
GREETING = "NullCycle: kernel entered"
DEADLINE = 90                       # firmware dominates; this only detects hangs
BUDGET = 12288                      # file bytes per processor family
MACHINES = {"x86_64": 0x8664, "aarch64": 0xAA64}
FIRMWARE = {
    "x86_64": ("/usr/share/OVMF/OVMF_CODE_4M.fd", "/usr/share/OVMF/OVMF_VARS_4M.fd"),
    "aarch64": ("/usr/share/AAVMF/AAVMF_CODE.no-secboot.fd", "/usr/share/AAVMF/AAVMF_VARS.fd"),
}


def require(condition, detail):
    if not condition:
        raise RuntimeError(detail)


def check(path):
    """Structural rules: right processor, no imports, no writable code, bounded size."""
    data = path.read_bytes()
    arch = path.parent.name
    pe = unpack_from("<I", data, 60)[0]
    require(data[:2] == b"MZ" and data[pe:pe + 4] == b"PE\0\0", "not a PE image")
    machine, count, stamp = unpack_from("<HHI", data, pe + 4)
    optional = unpack_from("<H", data, pe + 20)[0]
    magic, subsystem = (unpack_from("<H", data, pe + 24 + at)[0] for at in (0, 68))
    require((machine, magic, subsystem) == (MACHINES[arch], 0x20B, 10), "wrong image kind")
    require(stamp == 0, "timestamp breaks reproducibility")
    require(unpack_from("<Q", data, pe + 24 + 112 + 8)[0] == 0, "unexpected imports")
    memory = unpack_from("<I", data, pe + 24 + 56)[0]
    for i in range(count):
        flags = unpack_from("<I", data, pe + 24 + optional + 40 * i + 36)[0]
        require(flags & 0xA0000000 != 0xA0000000, "section is writable and executable")
    require(len(data) <= BUDGET, f"{len(data)} bytes exceeds {BUDGET}")
    print(f"PASS {arch} image: file={len(data)} memory={memory} bytes sha256={sha256(data).hexdigest()}")


def symbol(path, name):
    """Offset of a symbol from the image base, from lld's map."""
    found = re.search(rf"^([0-9a-f]+) .* {name}$", path.read_text(), re.M)
    require(found, f"{name} missing from {path}")
    return int(found[1], 16)


def font():
    text = (ROOT / "arch/uefi/font.h").read_text()
    rows = re.findall(r"^    \{(0x.*?)\}", text, re.M)
    require(len(rows) == 95, "font table")
    return [[int(v, 16) for v in row.split(",")] for row in rows]


def screen_text(ppm, row, glyphs):
    """Read one text row back from the pixels, independent of the serial port."""
    head = re.match(rb"P6\n(\d+) (\d+)\n255\n", ppm)
    width, pixels = int(head[1]), ppm[head.end():]
    names = {tuple(glyph): chr(32 + i) for i, glyph in enumerate(glyphs)}
    out = ""
    for left in range(8, width - 11, 12):
        glyph = []
        for y in range(7):
            bits = 0
            for x in range(5):
                at = 3 * ((8 + 18 * row + 2 * y) * width + left + 2 * x)
                require(pixels[at:at + 3] in (b"\0\0\0", b"\xff\xff\xff"), "unexpected color")
                bits = bits << 1 | (pixels[at] != 0)
            glyph.append(bits)
        out += names.get(tuple(glyph), "\N{REPLACEMENT CHARACTER}")
    return out.rstrip()


def machine(arch, cpu, media, image, directory, extra=()):
    code, variables = FIRMWARE[arch]
    copy = Path(directory) / "vars.fd"
    shutil.copy(variables, copy)
    args = ["qemu-system-" + arch, "-accel", "tcg", "-cpu", cpu, "-m", "256M", "-nodefaults",
            "-nic", "none", "-no-reboot",
            "-drive", f"if=pflash,format=raw,readonly=on,file={code}",
            "-drive", f"if=pflash,format=raw,file={copy}",
            "-drive", f"if=none,id=boot,format=raw,readonly=on,file={image}"]
    if arch == "x86_64":
        args += ["-machine", "q35", "-vga", "std"]
    else:
        args += ["-machine", "virt" + "".join(extra), "-device", "ramfb"]
    args += ["-device", "qemu-xhci"]
    if media == "usb":
        args += ["-device", "usb-storage,drive=boot"]
    else:
        args += ["-device", "virtio-scsi-pci", "-device", "scsi-cd,drive=boot"]
    return args


def boot(case):
    build, arch, name, cpu, media, extra, expected = case
    image = build / "nullcycle.iso" if name == "nullcycle" else build / arch / f"{name}.iso"
    layout = build / arch / f"{name}.map"
    with tempfile.TemporaryDirectory() as directory:
        serial, shot = Path(directory) / "serial", Path(directory) / "screen.ppm"
        args = machine(arch, cpu, media, image, directory, extra)
        args += ["-display", "none", "-serial", f"file:{serial}", "-qmp", "stdio"]
        with subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, text=True) as proc:
            def command(execute, **arguments):
                print(json.dumps({"execute": execute, "arguments": arguments}),
                      file=proc.stdin, flush=True)
                for line in proc.stdout:
                    reply = json.loads(line)
                    if "event" not in reply:
                        require("error" not in reply, reply)
                        return reply["return"]
                raise RuntimeError("QEMU exited: " + proc.stderr.read()[-500:])

            try:
                proc.stdout.readline()
                command("qmp_capabilities")
                end = time.monotonic() + DEADLINE
                lines = []
                while not any(line.startswith("NullCycle: ") for line in lines):
                    require(time.monotonic() < end, f"no kernel output, last: {lines[-3:]}")
                    time.sleep(0.1)
                    # Firmware shares the port and may leave a partial line first.
                    raw = serial.read_bytes().decode("ascii", "replace")
                    lines = [part for line in raw.split("\r\n")[:-1]
                             for part in re.findall(r"(?:NullCycle: |CPU: ).*", line)]
                halt = symbol(layout, "after_halt") & 0xFFF
                pattern = r"RIP=([0-9a-f]+)" if arch == "x86_64" else r"PC=([0-9a-f]+)"
                while True:         # stopped at the halt instruction, not merely slow
                    registers = command("human-monitor-command",
                                        **{"command-line": "info registers"})
                    pc = int(re.search(pattern, registers)[1], 16)
                    if pc & 0xFFF == halt and (arch != "x86_64" or "HLT=1" in registers):
                        break
                    require(time.monotonic() < end, "kernel did not halt")
                    time.sleep(0.05)
                if arch == "x86_64":
                    flags = int(re.search(r"RFL=([0-9a-f]+)", registers)[1], 16)
                    require(flags & 0x600 == 0 and "CPL=0" in registers, "IF, DF or privilege")
                    require("CS =0008" in registers and "TR =0018" in registers, "selectors")
                    require(re.search(r"GDT=\s+[0-9a-f]+ 00000027", registers) and
                            re.search(r"IDT=\s+[0-9a-f]+ 000001ff", registers), "tables")

                message, processor = lines[-1], lines[0]
                require(processor.startswith("CPU: "), "processor line missing")
                if isinstance(expected, str):
                    require(message == GREETING and expected in processor, lines)
                else:
                    cause, error, address = expected
                    got = re.fullmatch(r"NullCycle: fault (\w\w) PC=(\w{16}) ERR=(\w{8}) "
                                       r"ADDR=(\w{16}) BASE=(\w{16})", message)
                    require(got, message)
                    fault, pc, err, addr, base = (int(v, 16) for v in got.groups())
                    require(fault == cause and error in (None, err), message)
                    require(address is None or addr == address, message)
                    require(pc - base == symbol(layout, "fault_site"), message)

                command("screendump", filename=str(shot))
                pixels, glyphs = shot.read_bytes(), font()
                for row, text in enumerate((message, processor)):
                    seen = screen_text(pixels, row, glyphs)
                    require(seen and text.startswith(seen) and len(seen) >= min(60, len(text)),
                            f"screen row {row}: {seen!r}")
                keep = os.environ.get("SCREENSHOTS")
                if keep:
                    shutil.copy(shot, Path(keep) / f"{arch}-{name}-{cpu}{''.join(extra)}.ppm")
            finally:
                proc.kill()
    return f"PASS {arch} {name} on {cpu}{''.join(extra)} from {media}: {processor}"


def cases(build):
    usb, disc, el2 = "usb", "disc", (",virtualization=on",)
    top = 0x7FFFFFFFF000
    high = 0xFFFFFFFFF000
    x86, arm = "x86_64", "aarch64"
    listed = [
        (x86, "nullcycle", "Nehalem", usb, (), "GenuineIntel"),
        (x86, "nullcycle", "Skylake-Client", usb, (), "GenuineIntel"),
        (x86, "nullcycle", "EPYC-Milan", usb, (), "AuthenticAMD"),
        (x86, "nullcycle", "max", disc, (), "+la57"),
        (x86, "fault_ud", "max", usb, (), (6, 0, None)),
        (x86, "fault_gp", "max", usb, (), (13, 0x28, None)),
        (x86, "fault_pf", "max", usb, (), (14, 0, top)),
        (x86, "fault_stack", "max", usb, (), (14, 2, top - 8)),
        (arm, "nullcycle", "cortex-a57", usb, (), "Arm ARM64"),
        (arm, "nullcycle", "cortex-a72", disc, el2, "EL2"),
        (arm, "nullcycle", "neoverse-n1", usb, el2, "EL2 +lse +pan"),
        (arm, "nullcycle", "a64fx", usb, (), "Fujitsu ARM64"),
        (arm, "fault_ud", "cortex-a57", usb, (), (0, 0x02000000, None)),
        (arm, "fault_pf", "cortex-a57", usb, (), (0x25, None, high)),
        (arm, "fault_stack", "cortex-a57", usb, (), (0x25, None, high - 16)),
        (arm, "fault_pf", "neoverse-n1", usb, el2, (0x25, None, high)),
    ]
    return [(build, *case) for case in listed]


def attempt(case):
    try:
        return True, boot(case)
    except Exception as error:      # report every case, then fail the run
        return False, f"FAIL {' '.join(map(str, case[1:5]))}: {error}"


mode, *rest = sys.argv[1:]
if mode == "check":
    for name in rest:
        check(Path(name))
elif mode == "test":
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 1)) as pool:
        failed = 0
        for passed, line in pool.map(attempt, cases(Path(rest[0]))):
            print(line, flush=True)
            failed += not passed
    raise SystemExit(f"{failed} failed" if failed else 0)
elif mode == "run":
    with tempfile.TemporaryDirectory() as directory:
        subprocess.run(machine("x86_64", "max", "usb", Path(rest[0]) / "nullcycle.iso",
                               directory) + ["-serial", "stdio"], check=False)
else:
    raise SystemExit("expected check, test or run")

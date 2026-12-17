"""Check M3a's ELF contract and deterministic size budgets without third-party modules."""
from hashlib import sha256
from pathlib import Path
from struct import unpack_from
import sys
import subprocess


def require(condition, detail):
    if not condition:
        raise SystemExit("FAIL: " + detail)


image = Path(sys.argv[1]).read_bytes()
require(52 <= len(image) <= 8192, "ELF outside 52..8192 bytes")
require(image[:7] == b"\x7fELF\x01\x01\x01", "expected ELF32 little endian")
kind, machine, version, entry, phoff = unpack_from("<HHIII", image, 16)
stride, count = unpack_from("<HH", image, 42)
require((kind, machine, version) == (2, 3, 1), "expected i386 executable")
require((stride, count) == (32, 2) and phoff + 64 <= len(image), "bad program table")

segments = []
for index, flags in enumerate((5, 6)):  # RX, RW
    typ, off, va, pa, size, mem, perms, align = unpack_from("<8I", image, phoff + 32*index)
    require((typ, va, perms, align) == (1, pa, flags, 4096), "load segment layout")
    require(off + size <= len(image) and size <= mem, "segment size")
    require(off % align == pa % align, "alignment")
    segments.append((off, pa, size, mem))

offset, base, code, text_mem = segments[0]
_, stack, data, stack_mem = segments[1]
require(base == 0x100000 and stack == base + 4096, "physical placement")
require(code == text_mem <= 960 and data == 0 and stack_mem == 4096, "M3a size regression")
require(base + 12 <= entry < base + code, "entry outside executable payload")
require(offset % 4 == 0 and offset + 12 <= 8192, "Multiboot header placement")
header = unpack_from("<III", image, offset)
require(header[:2] == (0x1BADB002, 0) and sum(header) % 2**32 == 0, "Multiboot header")
print(f"ELF={len(image)} load={code + data} stack={stack_mem} span={stack + stack_mem - base} bytes")
print("sha256=" + sha256(image).hexdigest())

symbols = {}
for line in subprocess.check_output(["nm", sys.argv[1]], text=True).splitlines():
    addr, _, name = line.split()
    symbols[name] = int(addr, 16)


def table(name, length):
    ptr = offset + symbols[name + "_ptr"] - base
    limit, address = unpack_from("<HI", image, ptr)
    require(limit + 1 == length and address == symbols[name], name + " descriptor")
    require(base <= address <= base + code - length, name + " location")
    return offset + address - base


require(entry == symbols["_start"] == base + 12, "unexpected entry")
gdt = table("gdt", 24)
require(unpack_from("<3Q", image, gdt) == (0, 0xcf9b000000ffff, 0xcf93000000ffff), "GDT")
idt = table("idt", 256)
for n in range(32):
    lo, selector, access, hi = unpack_from("<4H", image, idt + n * 8)
    target = (hi << 16) | lo
    require((selector, access) == (8, 0x8e00), f"gate {n} access")
    require(target == symbols[f"vector_{n}"] and entry <= target < base + code,
            f"gate {n} target")
    # Each stub normalizes the error slot and uses a short jump to fault.
    cpu_error = n in (8, 10, 11, 12, 13, 14, 17, 21, 29, 30)
    prefix = (b"" if cpu_error else b"\x6a\x00") + bytes([0x6a, n, 0xeb])
    stub = offset + target - base
    require(image[stub:stub + len(prefix)] == prefix, f"vector {n} stack or branch")
    delta = unpack_from("<b", image, stub + len(prefix))[0]
    require(target + len(prefix) + 1 + delta == symbols["fault"], f"vector {n} handler")
print("PASS GDT, 32 exception gates and entry stubs")

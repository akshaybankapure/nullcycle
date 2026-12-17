"""Check M1's ELF contract and deterministic size budgets without third-party modules."""
from hashlib import sha256
from pathlib import Path
from struct import unpack_from
import sys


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
require(code == text_mem <= 256 and data == 0 and stack_mem == 4096, "M1 size regression")
require(base + 12 <= entry < base + code, "entry outside executable payload")
require(offset % 4 == 0 and offset + 12 <= 8192, "Multiboot header placement")
header = unpack_from("<III", image, offset)
require(header[:2] == (0x1BADB002, 0) and sum(header) % 2**32 == 0, "Multiboot header")
print(f"ELF={len(image)} load={code + data} stack={stack_mem} span={stack + stack_mem - base} bytes")
print("sha256=" + sha256(image).hexdigest())

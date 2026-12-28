"""Builds tests/demo as 3DS code and writes it the way ctrx unpacks a dump (code.bin and
exheader.bin), ready for `recomp emit`. No game data is involved.

usage: make_demo.py <out_dir>   (VITASDK must be set: its GCC can target the 3DS's ARMv6K)"""
import os, struct, subprocess, sys
from pathlib import Path

here = Path(__file__).resolve().parent / "demo"
out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
tool = str(Path(os.environ["VITASDK"]) / "bin" / "arm-vita-eabi-")
flags = ("-O2 -march=armv6k -mtune=arm1176jzf-s -mfpu=vfpv2 -mfloat-abi=softfp -ffreestanding -fno-math-errno "
         "-ffp-contract=off -fno-tree-loop-distribute-patterns -fno-common -fno-jump-tables -mthumb-interwork").split()
objects = []
for name, mode in (("start.S", "-marm"), ("table.S", "-marm"), ("demo.c", "-marm"), ("thumb.c", "-mthumb")):
    obj = out / (name + ".o")
    subprocess.run([tool + "gcc", *flags, mode, "-c", str(here / name), "-o", str(obj)], check=True)
    objects.append(str(obj))
elf = out / "demo.elf"
subprocess.run([tool + "ld", "-T", str(here / "link.ld"), "--no-warn-rwx-segments", *objects, "-o", str(elf)], check=True)
code = out / "code.bin"
subprocess.run([tool + "objcopy", "-O", "binary", "-R", ".bss", str(elf), str(code)], check=True)

names = subprocess.run([tool + "nm", str(elf)], check=True, capture_output=True, text=True).stdout.split("\n")
sym = {p[2]: int(p[0], 16) for p in (l.split() for l in names) if len(p) == 3}
base, ro, data, data_end, bss_end = 0x100000, sym["__ro"], sym["__data"], sym["__data_end"], sym["__bss_end"]
image = code.read_bytes()
code.write_bytes(image + bytes(-len(image) % 0x1000))
x = bytearray(0x800)
x[0:4] = b"demo"
pages = lambda n: (n + 0xFFF) >> 12
struct.pack_into("<4I", x, 0x10, base, pages(ro - base), ro - base, 0x4000)      # .text; stack size
struct.pack_into("<3I", x, 0x20, ro, pages(data - ro), data - ro)                # .rodata
struct.pack_into("<4I", x, 0x30, data, pages(data_end - data), data_end - data, bss_end - data_end)
x[0x20F] = 0x30  # main thread priority
(out / "exheader.bin").write_bytes(x)
print(f"demo: {len(image)} bytes of code and data")

# the same as a decrypted .cxi (NCCH), to try build_game.ps1 without any game
unit = 0x200
image = code.read_bytes()
exefs = bytearray(0x200)
struct.pack_into("<8s2I", exefs, 0, b".code", 0, len(image))
exefs += image + bytes(-len(image) % unit)
ncch = bytearray(0x200)
ncch[0x100:0x104] = b"NCCH"
struct.pack_into("<Q", ncch, 0x118, 0x000400000FF3FF00)
ncch[0x150:0x15A] = b"CTR-P-DEMO"
struct.pack_into("<I", ncch, 0x180, 0x400)
ncch[0x18D], ncch[0x18F] = 3, 4  # executable; not encrypted
struct.pack_into("<2I", ncch, 0x1A0, 0xA00 // unit, len(exefs) // unit)
(out / "demo dump (Test) (En,Fr).cxi").write_bytes(ncch + x + exefs)

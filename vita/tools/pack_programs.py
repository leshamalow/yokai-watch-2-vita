# The sources that headless.exe has written (sources=<folder>), of any number of runs, in one file: ux0:data/ykw2/rom/programs.bin on the console.
# python pack_programs.py <programs.bin> <folder>...
import pathlib
import struct
import sys

out, folders = sys.argv[1], sys.argv[2:]
seen = {}  # how many of the runs had each
for folder in folders:
    for f in pathlib.Path(folder).glob("*.[vf]p"):
        key = (f.suffix == ".vp", f.read_bytes())
        seen[key] = seen.get(key, 0) + 1
# the short ones for colors first: soon compiled, and what the others are drawn with until they are there. Then what every run has needed
order = sorted(seen, key=lambda k: (k[0] or len(k[1]) > 600, -seen[k], k[0], len(k[1]), k[1]))
with open(out, "wb") as f:
    for vertex, text in order:
        f.write((b"V" if vertex else b"F") + struct.pack("<I", len(text)) + text)
print(f"{len(order)} programs, {sum(k[0] for k in order)} of them for vertices, {sum(len(k[1]) for k in order) >> 10} KB")

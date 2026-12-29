# A 24-bit PNG as one of at most 256 colors, which is all the console's home screen takes: python indexed_png.py <in.png> <out.png> [...]
# The colors by median cut; what each pixel is off by goes to its neighbors, or the skies would show steps.
import struct, sys, zlib


def read(path):
    b = open(path, "rb").read()
    assert b[:8] == b"\x89PNG\r\n\x1a\n", path
    at, data = 8, b""
    while at < len(b):
        n = struct.unpack(">I", b[at:at + 4])[0]
        kind, d = b[at + 4:at + 8], b[at + 8:at + 8 + n]
        at += 12 + n
        if kind == b"IHDR":
            w, h, bits, color = struct.unpack(">IIBB", d[:10])
            assert bits == 8 and color in (2, 6) and d[12] == 0, "8 bits a channel, RGB or RGBA"
        if kind == b"IDAT": data += d
    size, raw = 3 if color == 2 else 4, zlib.decompress(data)
    line, rows, before = w * size, [], bytes(w * size)
    for y in range(h):
        f, r = raw[y * (line + 1)], bytearray(raw[y * (line + 1) + 1:(y + 1) * (line + 1)])
        for i in range(line if f else 0):
            a, u, c = r[i - size] if i >= size else 0, before[i], before[i - size] if i >= size else 0
            if f == 4:
                p = a + u - c
                guess = min((abs(p - a), 0, a), (abs(p - u), 1, u), (abs(p - c), 2, c))[2]
            else: guess = a if f == 1 else u if f == 2 else (a + u) // 2
            r[i] = (r[i] + guess) & 255
        before = bytes(r)
        rows.append([tuple(r[i:i + 3]) for i in range(0, line, size)])
    return w, h, rows


def palette(rows, count):
    seen = {}
    for r in rows:
        for c in r: seen[c] = seen.get(c, 0) + 1
    boxes = [list(seen.items())]
    def spread(box):
        s = [max(c[0][k] for c in box) - min(c[0][k] for c in box) for k in range(3)]
        return max(s), s.index(max(s))
    todo = [(spread(boxes[0]), sum(n for _, n in boxes[0]), boxes[0])]
    while len(todo) < count:
        todo.sort(key=lambda t: t[0][0] * t[1] ** 0.35)
        (wide, k), n, box = todo[-1]
        if len(box) < 2: break
        todo.pop()
        box.sort(key=lambda c: c[0][k])
        half, so_far = n / 2, 0
        for i, (_, m) in enumerate(box):
            so_far += m
            if so_far >= half: break
        i = min(max(i, 0) + 1, len(box) - 1)
        for part in (box[:i], box[i:]): todo.append((spread(part), sum(m for _, m in part), part))
    return [tuple(sum(c[k] * m for c, m in box) // sum(m for _, m in box) for k in range(3)) for _, _, box in todo]


def indexed(rows, colors):
    near, out = {}, []
    w = len(rows[0])
    later = [[0.0] * 3 for _ in range(w + 2)]
    for y, r in enumerate(rows):
        now, later, line = later, [[0.0] * 3 for _ in range(w + 2)], bytearray(w)
        for x, c in enumerate(r):
            e = now[x + 1]
            want = [min(max(c[k] + e[k], 0), 255) for k in range(3)]
            key = (int(want[0]) >> 1, int(want[1]) >> 1, int(want[2]) >> 1)
            i = near.get(key)
            if i is None:
                i = near[key] = min(range(len(colors)), key=lambda j: sum((colors[j][k] - key[k] * 2 - 1) ** 2 * (2, 4, 1)[k] for k in range(3)))
            line[x] = i
            for k in range(3):
                off = (want[k] - colors[i][k]) * 0.85 / 16
                now[x + 2][k] += off * 7
                later[x][k] += off * 3
                later[x + 1][k] += off * 5
                later[x + 2][k] += off
        out.append(bytes(line))
    return out


def write(path, w, h, colors, rows):
    def part(kind, d): return struct.pack(">I", len(d)) + kind + d + struct.pack(">I", zlib.crc32(kind + d))
    data = zlib.compress(b"".join(b"\0" + r for r in rows), 9)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0)) + part(b"PLTE", b"".join(bytes(c) for c in colors)) + part(b"IDAT", data) + part(b"IEND", b""))


for a, b in zip(sys.argv[1::2], sys.argv[2::2]):
    w, h, rows = read(a)
    colors = palette(rows, 256)
    write(b, w, h, colors, indexed(rows, colors))
    print("%s: %d by %d, %d colors, %d bytes" % (b, w, h, len(colors), len(open(b, "rb").read())))

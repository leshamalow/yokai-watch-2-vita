# Sums up headless's profile.txt: python profile.py <headless.map> <profile.txt>
# Per guest thread: samples in the game's own code, in each file of the runtime, and waiting (in Windows).
import bisect, collections, re, sys
syms = []
for l in open(sys.argv[1], errors="replace"):
    m = re.match(r"\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{8})\s+(?:f )?(?:i )?\s*(\S+)\s*$", l)
    if m: syms.append((int(m[2], 16), m[1], m[3]))
syms.sort(); addrs = [s[0] for s in syms]
lines = open(sys.argv[2]).read().split("\n"); head = lines[0].split(); frames, secs = int(head[1]), float(head[3])
by, fn, n = collections.defaultdict(collections.Counter), collections.defaultdict(collections.Counter), collections.Counter()
for l in lines[1:]:
    if not l: continue
    t, a = l.split(); a = int(a, 16); n[t] += 1
    i = bisect.bisect_right(addrs, a) - 1
    if a > addrs[-1] + 0x100000 or i < 0: by[t]["(waiting)"] += 1; continue
    obj = syms[i][2].split(":")[-1]
    by[t]["GAME CODE" if obj.startswith("recomp_0") else obj] += 1; fn[t][syms[i][1]] += 1
rate = max(n.values()) / secs
print("%d frames in %.0f s, %.0f samples a second" % (frames, secs, rate))
for t in sorted(by, key=int):
    busy = n[t] - by[t]["(waiting)"]
    if busy < n[t] * 0.01: continue
    print("thread %s, ms a frame:" % t, ", ".join("%s %.1f" % (k, v / rate * 1000 / max(frames, 1)) for k, v in by[t].most_common(9)))
    print("    most in:", ", ".join("%s %.0f%%" % (k[:46], 100 * v / busy) for k, v in fn[t].most_common(9)))

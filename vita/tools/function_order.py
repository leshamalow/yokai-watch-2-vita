# Writes a section ordering file for GNU ld that puts the game's functions which run while playing next to each
# other: they are a small part of it, spread over 10 MB of code, and the Vita's caches are small.
#
#   python function_order.py <out.ld> <calls.txt>...
#
# calls.txt: "address count" lines, from a build of the generated C with RECOMP_TRACE_CALLS whose
# recomp_trace_enter() counts. Then: cmake ... -DFUNCTION_ORDER=<out.ld>
import sys

often, seldom = set(), set()
for path in sys.argv[2:]:
    calls = {}
    for line in open(path):
        address, count = line.split()
        calls[int(address, 16)] = int(count)
    most = max(calls.values())
    for address, count in calls.items():
        (often if count * 500 > most else seldom).add(address)
seldom -= often
with open(sys.argv[1], "w", newline="\n") as f:
    f.write(".text : {\n")
    for group in (sorted(often), sorted(seldom)): # as they were in the game: its files keep related ones together
        for address in group:
            f.write("*(.text.f_%08x)\n" % address)
    f.write("}\n")
print("%d functions called often, %d now and then" % (len(often), len(seldom)))

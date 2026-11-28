"""Summarise unattended runs (Tools/tree_test.sh auto20 / auto20hold) for the flies (N3).
Usage: py -3 Tools/n3_auto_summary.py <log> [<log> ...]
Per day: haul, tree/day on tree, pieces dropped to flies (recruits', scouts'), guarded passes, swarms placed and
scattered; then the haul over all days and over days 1 to 15, the end card day, rescues and Fatal lines."""
import re
import sys


def summarise(path):
    text = open(path, encoding="utf-8", errors="replace").read()
    days = {}
    tree = {}
    for m in re.finditer(r"Day (\d+) starts: tree (\d+) \([^)]*\), day (\d+) on this tree", text):
        tree[int(m[1])] = f"{m[2]}/{m[3]}"
    for m in re.finditer(r"Day (\d+): all workers home \(hauled ([\d.]+)", text):
        days[int(m[1])] = float(m[2])
    flies = {}
    for m in re.finditer(r"Flies: day (\d+) summary: (\d+) swarm placements, (\d+) scattered, (\d+) pieces dropped "
                         r"\((\d+) recruits', (\d+) scouts'\), (\d+) guarded pieces passed", text):
        flies[int(m[1])] = tuple(int(v) for v in m.groups()[1:])
    wind = {}
    for m in re.finditer(r"Day (\d+): all workers home \(hauled [\d.]+, recruits (\d+) pieces home and (\d+) lost", text):
        wind[int(m[1])] = (int(m[2]), int(m[3]))
    end = re.search(r"AutoPlay: end card after (\d+) days", text)
    rescues = len(re.findall(r"rescued after", text))
    fatal = len(re.findall(r"Fatal|Assertion failed|Unhandled Exception", text))
    ended = len(re.findall(r"AutoPlay: day \d+ ended normally", text))
    print(f"== {path}")
    print("day  tree  haul    recruits home/lost  flies: placed scattered dropped (rec, scout) guarded")
    for d in sorted(days):
        f = flies.get(d)
        w = wind.get(d, (0, 0))
        fs = f"{f[0]:6} {f[1]:9} {f[2]:7} ({f[3]}, {f[4]}) {f[5]:7}" if f else "     -"
        print(f"{d:3}  {tree.get(d, '?'):5} {days[d]:6.1f}  {w[0]:5} / {w[1]:<5}        {fs}")
    total = sum(days.values())
    first15 = sum(v for d, v in days.items() if d <= 15)
    dropped = sum(f[2] for f in flies.values())
    print(f"haul all days {total:.1f}, days 1-15 {first15:.1f}; {ended} days ended; end card after "
          f"{end[1] if end else '?'} days; rescues {rescues}; Fatal {fatal}; pieces lost to flies {dropped}")
    return total, first15


if __name__ == "__main__":
    for p in sys.argv[1:]:
        summarise(p)

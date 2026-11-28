"""Counts what the flies' stretch rule leaves each fly-day line, from AFlySystem::LogLineCheck's lines.

Usage: py -3 Tools/n3_line_check.py <log or folder> [...]
A folder means its *.log files (Tools/auto20_seeds.sh writes Saved/RefShots/seeds/<label>/<scenario>-s<seed>.log).

Every line laid on a fly day logs, from its route alone (other swarms and walking scouts ignored):
  Flies: line check: day D, tree T, Trail N, route L m: at 15 m from the patch yes|no, at 12 m yes|no,
         fallback range (8 m) yes|no -> normal|fallback|none
normal: a stretch MinFromPatch (15 m) from the patch; fallback: none there, so the stretch farthest from the patch
FallbackMinFromPatch (8 m) from it; none: no stretch at all (also none under the old 8 m rule).
Prints per log and per tree: lines, normal, fallback (split by whether 12 m would have had a stretch), none, the
share of fallback lines, and the swarms that settled on a fallback stretch.
"""
import os
import re
import sys
from collections import defaultdict

CHECK = re.compile(r"Flies: line check: day (\d+), tree (\d+), Trail (\d+), route ([\d.]+) m: at (\d+) m from the patch (yes|no), "
                   r"at 12 m (yes|no), fallback range \((\d+) m\) (yes|no) -> (\w+)")
SETTLE = re.compile(r"Flies: swarm \d+ settles on Trail (\d+) \(([^)]*)\).*?(, fallback:)?\s*$")
DAY = re.compile(r"Day (\d+) starts: tree (\d+)")


def logs(args):
    for a in args:
        if os.path.isdir(a):
            for f in sorted(os.listdir(a)):
                if f.endswith(".log"):
                    yield os.path.join(a, f)
        else:
            yield a


def new_counts():
    return {"lines": 0, "normal": 0, "fb12": 0, "fb": 0, "none": 0, "settle": 0, "settle_fb": 0, "short": []}


def add(c, kind, at12, length):
    c["lines"] += 1
    if kind == "normal":
        c["normal"] += 1
    elif kind == "fallback":
        c["fb12" if at12 else "fb"] += 1
        c["short"].append(length)
    else:
        c["none"] += 1


def row(name, c):
    fb = c["fb12"] + c["fb"]
    share = f"{100.0 * fb / c['lines']:.0f}%" if c["lines"] else "-"
    with_stretch = c["lines"] - c["none"]
    share2 = f"{100.0 * fb / with_stretch:.0f}%" if with_stretch else "-"
    return (f"| {name} | {c['lines']} | {c['normal']} | {fb} ({c['fb12']} / {c['fb']}) | {c['none']} | {share} | {share2} | "
            f"{c['settle']} / {c['settle_fb']} |")


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    total = defaultdict(new_counts)
    print("| log | fly-day lines | 15 m stretch | fallback (12 m would have one / not) | no stretch | fallback share | of lines with a stretch | swarms settled / on a fallback stretch |")
    print("|---|---|---|---|---|---|---|---|")
    per_log = []
    for path in logs(sys.argv[1:]):
        per_tree = defaultdict(new_counts)
        tree = 0
        with open(path, encoding="utf-8", errors="replace") as f:
            for raw in f:
                if "LogLeafline: " not in raw:
                    continue
                s = raw.rstrip("\r\n").split("LogLeafline: ", 1)[1]
                m = DAY.match(s)
                if m:
                    tree = int(m.group(2))
                    continue
                m = CHECK.match(s)
                if m:
                    t = int(m.group(2))
                    add(per_tree[t], m.group(10), m.group(7) == "yes", float(m.group(4)))
                    add(total[t], m.group(10), m.group(7) == "yes", float(m.group(4)))
                    continue
                if s.startswith("Flies: swarm ") and " settles on Trail " in s:
                    fb = ", fallback:" in s
                    for c in (per_tree[tree], total[tree]):
                        c["settle"] += 1
                        c["settle_fb"] += 1 if fb else 0
        name = os.path.basename(path)
        all_c = new_counts()
        for t in sorted(per_tree):
            for k in ("lines", "normal", "fb12", "fb", "none", "settle", "settle_fb"):
                all_c[k] += per_tree[t][k]
            print(row(f"{name} tree {t}", per_tree[t]))
        print(row(f"{name} all", all_c))
        per_log.append(name)
    print()
    print("| tree (all logs) | fly-day lines | 15 m stretch | fallback (12 m would have one / not) | no stretch | fallback share | of lines with a stretch | swarms settled / on a fallback stretch |")
    print("|---|---|---|---|---|---|---|---|")
    for t in sorted(total):
        print(row(f"tree {t}", total[t]))
    for t in sorted(total):
        if total[t]["short"]:
            ls = sorted(total[t]["short"])
            print(f"tree {t}: fallback lines' route lengths (m): {', '.join(f'{x:.1f}' for x in ls)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

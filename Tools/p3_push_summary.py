"""Summarise a P3 wind push test log (Tools/p3_wind_test.sh push): mean speeds per move from the Input view speed lines.

Usage: python Tools/p3_push_summary.py Saved/Logs/P3Test-push.log
Each move starts at the command that begins it (Leaf.AutoStrafe 1 / -1, Leaf.AutoMove 1, Leaf.AutoMove 0, Leaf.Hold grip);
its first speed line (the ant getting going) is left out. Angles: 0 deg = into the wind along the bark, 90 across, 180 with it.
"""
import re
import sys

SPEED = re.compile(r"Input view speed: walk (\d+) cm/s at (\S+?)(?: deg)?, wind push (\d+) \(target (\d+)\), net (\d+) cm/s at (.+?)(?: deg)? from upwind; "
                   r"exposure ([\d.]+), force/hold ([\d.]+)")


def main(path):
    rows = []
    spot, switch, move, samples = "?", "?", None, []

    def flush():
        nonlocal samples
        if move and len(samples) > 1:
            s = samples[1:]
            n = len(s)
            angles = [a for a in (x[5] for x in s) if a is not None]
            rows.append((switch, spot, move, sum(x[0] for x in s) / n, sum(x[2] for x in s) / n, sum(x[4] for x in s) / n,
                         sum(angles) / len(angles) if angles else float("nan"), sum(x[6] for x in s) / n, sum(x[7] for x in s) / n, n))
        samples = []

    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if "LogLeafline" not in line:
                continue
            msg = line.split("LogLeafline: ", 1)[-1].strip()
            m = re.match(r"Leaf\.WindSpot (\S+) deg at \S+ cm: exposure ([\d.]+)", msg)
            if m:
                flush()
                move = None
                spot = f"{m.group(1)} deg (exposure {m.group(2)})"
                continue
            m = re.match(r"wind\.bEmptyPush = (\w+)", msg)
            if m:
                switch = "on" if m.group(1) == "True" else "off"
                continue
            starts = {"Leaf.AutoStrafe 1.00": "strafe +", "Leaf.AutoStrafe -1.00": "strafe -", "Leaf.AutoMove 1.00": "climb",
                      "Leaf.AutoMove 0.00": "stand", "Leaf.Hold grip": "grip"}
            started = next((v for k, v in starts.items() if msg.startswith(k)), None)
            if started:
                flush()
                move = started
                continue
            if msg.startswith("Leaf.AutoStrafe 0.00"):
                continue
            m = SPEED.search(msg)
            if m and move:
                def ang(t):
                    try:
                        return float(t)
                    except ValueError:
                        return None
                samples.append((int(m.group(1)), ang(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5)), ang(m.group(6)),
                                float(m.group(7)), float(m.group(8))))
    flush()
    print(f"{'push':5} {'spot':26} {'move':9} {'walk':>5} {'push':>5} {'net':>5}  {'net dir':>8}  {'expo':>5} {'F/H':>5}  n")
    for r in rows:
        print(f"{r[0]:5} {r[1]:26} {r[2]:9} {r[3]:5.0f} {r[4]:5.0f} {r[5]:5.0f}  {r[6]:6.0f} d  {r[7]:5.2f} {r[8]:5.2f}  {r[9]}")


if __name__ == "__main__":
    main(sys.argv[1])

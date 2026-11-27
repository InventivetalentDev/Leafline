"""Summarise a P3 wind push test log (Tools/p3_wind_test.sh push): mean speeds per move from the Input view speed lines.

Usage: py -3 Tools/p3_push_summary.py Saved/Logs/P3Test-push.log
A move starts at its command (Leaf.AutoStrafe 1 / -1, Leaf.AutoMove 1, Leaf.AutoMove 0 right after the ant is placed,
Leaf.Hold grip) and ends at the stop command or the next Leaf.WindSpot. Its first speed line (the ant getting going) is
left out, and only lines in the move's own state count (Walking, or Gripping for the grip).
Columns: walk, wind push and net speed (cm/s, from the movement component), measured (cm/s, the ant's real displacement
since the previous line), the net direction (0 deg = into the wind along the bark, 90 across, 180 with it), exposure and
the empty ant's force over hold; where the log has them (review fixes, 27 Nov), head: the net motion against the drift
(cm/s, positive when the ant gains on it) and round: where the ant is round its branch from the windward line (degrees);
opp: the lowest and the mean head over the lines where the walk runs against the drift (its part against the drift over
half the walk) and the drift is over 5 cm/s, with their walk and drift: full input gains on the drift where opp > 0.
Twig runs (p3_wind_test.sh twig) name the twig instead of the trunk spot and the drift limit instead of the switch.
"""
import math
import re
import sys

SPEED = re.compile(r"Input view speed: walk (\d+) cm/s at (.+?), wind push (\d+) \(target (\d+)\), net (\d+) cm/s at (.+?) from upwind; "
                   r"exposure ([\d.]+), force/hold ([\d.]+); measured (-?\d+) cm/s, EAntState::(\w+)")
HEAD = re.compile(r"against the push ([+-]?\d+) cm/s, round the branch (.+?) from windward")


def angle(text):
    m = re.match(r"(-?[\d.]+) deg", text)
    return float(m.group(1)) if m else None


def main(path):
    rows = []
    spot, switch, move, samples = "?", "?", None, []

    def flush():
        nonlocal samples, move
        want = "Gripping" if move == "grip" else "Walking"
        s = [x for x in samples[1:] if x["state"] == want]
        if move and spot != "?" and s:
            n = len(s)
            angles = [x["net_dir"] for x in s if x["net_dir"] is not None]
            measured = [x["measured"] for x in s if x["measured"] >= 0]
            heads = [x["head"] for x in s if x["head"] is not None]
            # Lines where the walk opposes the drift: head = -(walk . p + |p|), so walk . (-p) = head + |p|.
            opp = [x for x in s if x["head"] is not None and x["push"] > 5 and x["walk"] > 0 and x["head"] + x["push"] > 0.5 * x["walk"]]
            opp_text = (f"{min(x['head'] for x in opp):+d} / {sum(x['head'] for x in opp) / len(opp):+.0f} "
                        f"(walk {sum(x['walk'] for x in opp) / len(opp):.0f}, drift {sum(x['push'] for x in opp) / len(opp):.0f}, {len(opp)} lines)") if opp else "-"
            rounds = [x["round"] for x in s if x["round"] is not None]
            rows.append((switch, spot, move, sum(x["walk"] for x in s) / n, sum(x["push"] for x in s) / n, sum(x["net"] for x in s) / n,
                         sum(measured) / len(measured) if measured else math.nan, sum(angles) / len(angles) if angles else math.nan,
                         sum(x["exposure"] for x in s) / n, sum(x["ratio"] for x in s) / n, n,
                         sum(heads) / len(heads) if heads else math.nan, " > ".join(f"{r:.0f}" for r in rounds), opp_text))
        samples = []
        move = None

    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if "LogLeafline" not in line:
                continue
            msg = line.split("LogLeafline: ", 1)[-1].strip()
            m = re.match(r"Leaf\.WindSpot (\S+) deg at \S+ cm: exposure ([\d.]+)", msg)
            if m:
                flush()
                spot = f"{m.group(1)} deg (exposure {m.group(2)})"
                continue
            m = re.match(r"Leaf\.WindTwig: branch (\d+) .*?radius ([\d.]+) cm, .*?exposure ([\d.]+)", msg)
            if m:
                flush()
                spot = f"twig {m.group(1)} r {m.group(2)} (exp {m.group(3)})"
                continue
            m = re.match(r"wind\.bEmptyPush = (\w+)", msg)
            if m:
                flush()
                switch = "on" if m.group(1) == "True" else "off"
                continue
            m = re.match(r"wind\.EmptyPushCounterShare = ([\d.]+)", msg)
            if m:
                flush()
                switch = f"cap{float(m.group(1)):.2f}"
                continue
            if msg.startswith("Leaf.AutoStrafe 0.00"):
                flush()
                continue
            if msg.startswith("Leaf.AutoMove 0.00"):
                was = move
                flush()
                if was is None:
                    move = "stand"
                continue
            starts = {"Leaf.AutoStrafe 1.00": "strafe +", "Leaf.AutoStrafe -1.00": "strafe -", "Leaf.AutoMove 1.00": "climb", "Leaf.Hold grip": "grip"}
            started = next((v for k, v in starts.items() if msg.startswith(k)), None)
            if started:
                flush()
                move = started
                continue
            m = SPEED.search(msg)
            if m and move:
                h = HEAD.search(msg)
                samples.append({"walk": int(m.group(1)), "push": int(m.group(3)), "net": int(m.group(5)), "net_dir": angle(m.group(6)),
                                "exposure": float(m.group(7)), "ratio": float(m.group(8)), "measured": int(m.group(9)), "state": m.group(10),
                                "head": int(h.group(1)) if h else None, "round": angle(h.group(2)) if h else None})
    flush()
    print(f"{'push':7} {'spot':30} {'move':9} {'walk':>5} {'push':>5} {'net':>5} {'meas':>5}  {'net dir':>7}  {'expo':>5} {'F/H':>5}  {'n':>2} {'head':>5}  opp (min / mean)  round (deg from windward, per line)")
    for r in rows:
        print(f"{r[0]:7} {r[1]:30} {r[2]:9} {r[3]:5.0f} {r[4]:5.0f} {r[5]:5.0f} {r[6]:5.0f}  {r[7]:5.0f} d  {r[8]:5.2f} {r[9]:5.2f}  {r[10]:2} {r[11]:5.0f}  {r[13]}  {r[12]}")


if __name__ == "__main__":
    main(sys.argv[1])

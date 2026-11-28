"""When could the colony first afford a price at the nest? (Sunday combined run, 28 Nov.)

py -3 Tools/afford_days.py <AutoPlay log>... [--price 80] [--guards]

AutoPlay buys greedily, so the leaf at the nest after day N (before buying) is rebuilt from the log: every day's
"Recap, day N: hauled X" added, every "AutoPlay: bought <row> level L" taken off at its cost (Game/Upgrades.cpp:
the shared ladder 14/32/68/144/304/640, Guards 32/68/144, Puffballs 80). Prints, per log, the first nest whose
balance (whole leaf, rounded down as the nest shows it) reaches 80 (Puffballs) and 32 from the first fly day (day 4;
Guards 1), the end card day, and the day Guards 1 was actually bought.
"""
import re
import sys

LADDER = (14, 32, 68, 144, 304, 640)
GUARDS = (32, 68, 144)
PUFF = (80,)
FIRST_FLY_DAY = 4


def cost(row, level):
    table = GUARDS if row == "Guards" else PUFF if row == "Puffballs" else LADDER
    return table[level - 1]


def analyse(path):
    day = 0
    balance = 0.0
    before = {}       # nest after day N: balance before buying
    bought = {}       # row level -> day
    end = None
    rx_recap = re.compile(r"Recap, day (\d+): hauled ([\d.]+)")
    rx_buy = re.compile(r"AutoPlay: bought (\w+) level (\d+)")
    rx_end = re.compile(r"end card after (\d+) days")
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = rx_recap.search(line)
            if m:
                day = int(m[1])
                balance += float(m[2])
                before[day] = balance
                continue
            m = rx_buy.search(line)
            if m and day:
                balance -= cost(m[1], int(m[2]))
                bought.setdefault(f"{m[1]} {m[2]}", day)
                continue
            m = rx_end.search(line)
            if m and end is None:
                end = int(m[1])
    puff = next((d for d in sorted(before) if int(before[d]) >= 80), None)
    guard = next((d for d in sorted(before) if d >= FIRST_FLY_DAY and int(before[d]) >= 32), None)
    return puff, guard, end, bought.get("Guards 1"), before


def main():
    paths = [a for a in sys.argv[1:] if not a.startswith("--")]
    print("log | Puffballs (80) first affordable at the nest after day | Guards 1 (32) affordable after day | Guards 1 bought after day | end card after day | nest balance days 1-6")
    for p in paths:
        puff, guard, end, gb, before = analyse(p)
        bal = " ".join(f"{before[d]:.0f}" for d in sorted(before)[:6])
        print(f"{p.replace(chr(92), '/').split('/')[-1]} | {puff} | {guard} | {gb} | {end} | {bal}")


if __name__ == "__main__":
    main()

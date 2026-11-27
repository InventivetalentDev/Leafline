#!/usr/bin/env bash
# P8, controls where trunk meets branch: scripted walks onto and off limbs (Leaf.JunctionSweep, Leaf.JunctionTest) from
# this checkout's editor binaries, in the save slot JunctionTest so the owner's colony is never touched. Runs go through
# the Unreal lock; the editor must be closed.
# Usage: Tools/junction_test.sh <label> "<junction command>" [seconds]
#   Tools/junction_test.sh base "Leaf.JunctionSweep quit" 1800
#   Tools/junction_test.sh ab "Leaf.JunctionSweep ab=bJunctionSteer quit" 3600
#   Tools/junction_test.sh shot-r120-side "Leaf.JunctionTest 120 side 1 shots=0.6/1.8" 40
# Environment: PRE (commands before the test, comma-separated, e.g. "Leaf.Tune move bExactScreenDir False"), SEED (tree
# seed for day 1; default the day's own), VIZ=0 (no input view in screenshots), HOLDER (name on the lock).
# Output: Saved/Logs/JunctionTest-<label>.log (the lock's own output in .lock.log); the Junction lines are printed; screenshots are copied to
# Saved/RefShots/p8/<label>-<n>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LABEL=${1:?usage: junction_test.sh <label> "<junction command>" [seconds]}
TEST=${2:?usage: junction_test.sh <label> "<junction command>" [seconds]}
T=${3:-1800}
LOG=JunctionTest-$LABEL.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/p8
mkdir -p "$OUT" "$SHOTDIR"
MARK=$OUT/.marker-$LABEL
touch "$MARK"
FREE=$(df -k /c | awk 'NR==2{print int($4/1024)}')
if [ "$FREE" -lt 1536 ]; then echo "C: has only $FREE MB free; not running"; exit 9; fi
CMDS="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.StartDay 1${SEED:+ $SEED},Leaf.Bird 0"
[ "${VIZ:-1}" != 0 ] && CMDS="$CMDS,Leaf.InputViz 1"
[ -n "${PRE:-}" ] && CMDS="$CMDS,$PRE"
CMDS="$CMDS,Leaf.Delay 4 $TEST,Leaf.QuitAfter $T"
# MSYS_NO_PATHCONV: Git Bash passes /c and the game arguments to cmd.exe as written. The lock is machine-wide.
(MSYS_NO_PATHCONV=1 "$HERE/Scripts/unreal-lock.sh" "${HOLDER:-p8-junction-$LABEL}" -- timeout $((T + 120)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
	"$CMDS" "-LeafSlot=JunctionTest -unattended" >"$ROOT/Saved/Logs/$LOG.lock.log" 2>&1)
RC=$?
F=$ROOT/Saved/Logs/$LOG
if [ ! -f "$F" ] || [ "$F" -ot "$MARK" ]; then echo "no game log (exit $RC); the lock said:"; tail -3 "$ROOT/Saved/Logs/$LOG.lock.log"; exit 1; fi
grep -a "LogLeafline" "$F" | grep -a -E "Junction|Day 1 starts|Control trace" | sed 's/^.*LogLeafline: //'
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 -name '*.png' -newer "$MARK" | sort); do
	n=$((n + 1)); cp "$f" "$OUT/$LABEL-$n.png"; echo "$(cygpath -w "$OUT/$LABEL-$n.png")"
done
rm -f "$MARK"

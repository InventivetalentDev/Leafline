#!/usr/bin/env bash
# F6 tests: meet a knot before being told to use one (FDayTuning::bKnotFirstSight; docs/tech.md, shelter knots).
# Tree 1 of base seed 1112, day 2 (no first-day goals), calm held, no bird, a fresh colony in the slot F6Test.
#   walk    the ant 9 m below trunk knot 2, walking up past it: the first-sight hint shows once (shots while it shows);
#           the day ends (saved), Leaf.ReloadColony reads the save again, the same walk past knot 2 and one past knot 5:
#           no first-sight hint
#   relaunch  no reset: a new game on the slot walk left (its save says the first sight was met): the walks again, no hint
#   gust    a gust warning with the ant on the far side of the trunk from a trunk knot (the lowest whose far side is within
#           5 m), 3 m down the trunk facing up, so the knot is within 6 m and inside the view but hidden by the wood: no knot hint; then a gust warning with the ant 3 m below
#           knot 2 facing it: the knot hint shows (shots) and counts as the first sight, so a later calm walk past knot 5
#           shows no first-sight hint
# OFF=1 runs the same plan with the switch off (Leaf.Tune day bKnotFirstSight False): no first-sight hint, the gust knot
# hint by the old rule (a knot within 8 m as the warning starts).
# Usage: Tools/f6_knot_sight_test.sh <walk|relaunch|gust> [label]
# Standalone game from this tree's editor binaries through the lock (set UNREAL_LOCK_SLOTS / FOREST_LOCK_DIR as told).
# Output: Saved/Logs/F6Test-<mode>-<label>.log, Saved/RefShots/f6/f6-<mode>-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: f6_knot_sight_test.sh <walk|relaunch|gust> [label]}
LABEL=${2:-${OFF:+off}}
LABEL=${LABEL:-on}
RX=1920; RY=1080
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${RX}x${RY}"; NAMES+=("$2"); }
CALM="Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune wind StreakCount 0,Leaf.Bird 0"
SWITCH="Leaf.Tune day bKnotFirstSight $([ -n "${OFF:-}" ] && echo False || echo True)"
FRESH="Leaf.Tune day BaseSeed 1112,Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,$CALM,$SWITCH,Leaf.StartDay 2"
# walkpast <t> <knot>: 9 m below the knot along its branch, facing it, walking up past it for 9 s, logging the test.
walkpast() {
	local t=$1 k=$2
	add "$t" "Leaf.GoKnot $k 0 900"
	add "$(awk "BEGIN{print $t+0.5}")" "Leaf.KnotSight"
	add "$(awk "BEGIN{print $t+1}")" "Leaf.AutoMove 1"
	add "$(awk "BEGIN{print $t+3}")" "Leaf.KnotSight"
	add "$(awk "BEGIN{print $t+5}")" "Leaf.KnotSight"
	add "$(awk "BEGIN{print $t+10}")" "Leaf.AutoMove 0"
	add "$(awk "BEGIN{print $t+10.2}")" "Leaf.GoKnot where"
}
case "$MODE" in
walk)
	CMDS="$FRESH"
	add 2 "Leaf.BuildLine 0"
	add 2.5 "Leaf.GoKnot list"
	walkpast 3 2
	shot 6 "sight-a"
	shot 7.5 "sight-b"
	shot 9.5 "sight-c"
	walkpast 16 5
	add 28 "Leaf.KnotSight"
	add 29 "Leaf.Harvest"
	add 36 "Leaf.Harvest"
	add 44 "Leaf.ReloadColony"
	add 48 "Leaf.KnotSight"
	walkpast 49 2
	shot 53 "reload-a"
	walkpast 62 5
	add 74 "Leaf.KnotSight"
	T=76 ;;
relaunch)
	CMDS="$CALM,$SWITCH"
	add 1.5 "Leaf.Confirm"
	add 3 "Leaf.BuildLine 0"
	add 3.5 "Leaf.KnotSight"
	walkpast 4 2
	shot 8 "relaunch-a"
	walkpast 17 5
	add 29 "Leaf.KnotSight"
	T=31 ;;
gust)
	CMDS="$FRESH"
	add 2 "Leaf.BuildLine 0"
	add 2.5 "Leaf.GoKnot list"
	add 3 "Leaf.KnotSight behind trunk 300"
	add 4.5 "Leaf.KnotSight"
	add 5 "Leaf.Gust 0.3"
	shot 6.5 "behind-warning"
	add 7 "Leaf.KnotSight"
	shot 10 "behind-gust"
	add 20 "Leaf.KnotSight"
	# The ant 3 m below knot 2, facing it, and the warning at once (before the first-sight hold of 1 s). The camera glides
	# down from the far side for about 2.5 s, so this warning lasts 6 s instead of 3 (the knot is on screen during it).
	add 21.9 "Leaf.Tune wind Warning 6"
	add 22 "Leaf.GoKnot 2 0 300"
	add 22 "Leaf.Gust 0.3"
	add 22.6 "Leaf.KnotSight"
	add 25 "Leaf.KnotSight"
	shot 26 "front-warning"
	shot 30.5 "front-gust"
	add 39 "Leaf.KnotSight"
	walkpast 40 5
	add 52 "Leaf.KnotSight"
	T=54 ;;
*) echo "usage: f6_knot_sight_test.sh <walk|relaunch|gust> [label]"; exit 1 ;;
esac
LOG=F6Test-$MODE-$LABEL.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/f6
MARK=$OUT/.f6-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-f6-knot}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=F6Test -unattended -ResX=$RX -ResY=$RY -windowed" >"$ROOT/Saved/Logs/F6Test-$MODE-$LABEL.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Knot|knot|Queue|Gust|gust warning|Day [0-9]+ starts|all workers home|Colony loaded|Tune day|HighResShot|AutoMove" | sed 's/^.*LogLeafline: //' | cut -c1-260 | head -160
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	mv "$f" "$OUT/f6-$MODE-$LABEL-$name.png"; echo "$OUT/f6-$MODE-$LABEL-$name.png"
	n=$((n + 1))
done
echo "$n shots (expected ${#NAMES[@]})"

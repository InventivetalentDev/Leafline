#!/usr/bin/env bash
# O2 tests (owner feedback 28 Nov: flies from day 4; a gust pins them to the bark, in sight).
# Usage: Tools/o2_flies_test.sh <days|cling|prompt|early|flight> [label]
#   days    the schedule: day 3 no flies; day 4 on tree 1 one swarm, the first fly day (hint shot); bFliesFromDay off,
#           day 4 again: no flies (tree 1; they come from tree 2); back on, one tree off, day 4: flies; one tree on,
#           day 6 after two moves (tree 3): two swarms.
#   cling   day 4, two trails, a swarm on trail 1: the controlled ant 6 m on the nest side looking at it (the usual
#           follow camera), calm and then down in a held weak gust, the wind panel's row and the wind map's patch; the
#           same at 2 m; then a test swarm on the trunk at four angles round it (sunlit and shaded), 10 m away, calm and
#           down. EXTRA="Leaf.Tune flies bClingInGust False" for the old look.
#   prompt  the own-ant prompt: the controlled scout cuts a piece, is put 6 m on the patch side of the swarm facing
#           home, walks at it (shot, log line "Prompt: flies ahead"), scatters it; then again in a held gust (down).
# Standalone game from this tree's editor binaries (ROOT, default this tree), save slot O2Test-<mode>, through the lock.
# Output: Saved/Logs/O2Test-<mode>.log, Saved/RefShots/o2/o2-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: o2_flies_test.sh <days|cling|prompt> [label]}
LABEL=${2:-t}
SLOT=O2Test-$MODE
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune flies bFlies True,Leaf.Tune flies bGuards True"
# A gust that blows nobody off and lasts: the swarm stays down while it holds.
GUSTON() { add "$1" "Leaf.Tune wind HoldMin 400"; add "$1" "Leaf.Tune wind HoldMax 400"; add "$1" "Leaf.Tune wind PeakForceDay1 0.01"; add "$1" "Leaf.Gust 0.01"; }
case "$MODE" in
days)
	CMDS="$FRESH,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Cues 0,Leaf.StartDay 3"
	add 3 "Leaf.FliesInfo"
	add 4 "Leaf.StartDay 4"
	add 7 "Leaf.TestLines 2 0.6 climb 7"
	add 9 "Leaf.FliesInfo trail"
	shot 12 "day4-hint"
	add 14 "Leaf.Tune flies bFliesFromDay False"
	add 15 "Leaf.StartDay 4"
	add 18 "Leaf.FliesInfo"
	add 19 "Leaf.Tune flies bFliesFromDay True"
	add 20 "Leaf.OneTree 0"
	add 21 "Leaf.StartDay 4"
	add 24 "Leaf.FliesInfo"
	add 25 "Leaf.OneTree 1"
	add 26 "Leaf.StartDay 6"
	add 29 "Leaf.Move"
	add 33 "Leaf.Move"
	add 38 "Leaf.StartDay 6"
	add 41 "Leaf.TestLines 3 0.6 climb 11"
	add 44 "Leaf.FliesInfo"
	T=50
	;;
cling)
	# Calm first (a held gust cannot be ended), then the same in a held gust.
	CMDS="$FRESH,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.StartDay 4"
	add 2 "Leaf.Tune flies ScatterRadius 0"
	add 3 "Leaf.TestLines 2 0.6 climb 7"
	add 5 "Leaf.FliesNow 1"
	add 6 "Leaf.FliesInfo"
	add 7 "Leaf.FliesGoto 6 0 aim"
	shot 11 "ontrail-ahead-calm"
	add 12 "Leaf.FliesGoto -6 0 aim"
	shot 16 "ontrail-behind-calm"
	add 17 "Leaf.WindSpot 90 1500"
	add 18 "Leaf.Aim up 10"
	shot 21 "offtrail-edge-calm"
	B=23
	for deg in ${ANGLES:-0 90 180 270}; do
		add $B "Leaf.WindSpot $deg 1500"
		add $((B + 1)) "Leaf.FliesNow ant 1000"
		add $((B + 1)) "Leaf.Aim up ${AIMPITCH:-10}"
		shot $((B + 5)) "a${deg}-10m-calm"
		B=$((B + 7))
	done
	add $B "Leaf.FliesNow 1"
	add $((B + 1)) "Leaf.FliesGoto 6 0 aim"
	GUSTON $((B + 4))
	shot $((B + 8)) "ontrail-ahead-down"
	add $((B + 9)) "Leaf.FliesGoto 2 0 aim"
	shot $((B + 13)) "near-down"
	add $((B + 14)) "Leaf.WindMap 1"
	shot $((B + 17)) "windmap-down"
	add $((B + 18)) "Leaf.WindMap 0"
	add $((B + 19)) "Leaf.WindSpot 90 1500"
	add $((B + 20)) "Leaf.Aim up 10"
	shot $((B + 23)) "offtrail-edge-down"
	add $((B + 24)) "Leaf.FliesInfo"
	B=$((B + 26))
	for deg in ${ANGLES:-0 90 180 270}; do
		add $B "Leaf.WindSpot $deg 1500"
		add $((B + 1)) "Leaf.FliesNow ant 1000"
		add $((B + 1)) "Leaf.Aim up ${AIMPITCH:-10}"
		shot $((B + 5)) "a${deg}-10m-down"
		B=$((B + 7))
	done
	T=$((B + 3))
	;;
early)
	# O2b: day 3 played by AutoPlay (its trails are yesterday's on day 4); day 4: a swarm is out on yesterday's trails
	# from the start; the controlled ant is put 6 m before it (shot; the hint shows when it is in sight); the scout lays
	# a line and the swarm flies over to it (shots during the flight). EXTRA="Leaf.Tune flies bEarlySwarm False": N3.
	CMDS="$FRESH,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Cues 0,Leaf.StartDay 3"
	add 2 "Leaf.AutoPlay 1 3 skip"
	add 45 "Leaf.Confirm"
	add 48 "Leaf.Confirm"
	add 51 "Leaf.Confirm"
	add 55 "Leaf.FliesInfo"
	shot 56 "early-daystart"
	add 57 "Leaf.FliesGoto 6 0 aim"
	shot 61 "early-oldtrail"
	add 62 "Leaf.FliesInfo"
	add 63 "Leaf.TestLines 1 0.6 climb 7"
	add 63.5 "Leaf.FliesGoto 6 0 aim"
	shot 64.5 "early-flight1"
	shot 66 "early-flight2"
	shot 69 "early-arrived"
	add 70 "Leaf.FliesInfo"
	T=75
	;;
flight)
	# O2b, the overseer's check: a swarm moving between trails on different sides of the trunk flies along the bark (frame
	# log: "in flight ... cm clear of the wood") or fades out and in; never through the wood. Day 3 by AutoPlay, day 4:
	# three test lines, then Leaf.FliesNow 2, 3, 1 (each a move between lines), shots during each.
	# (Test lines pick the lowest leaves, which an AutoPlay day before has cut: so a fresh day 4, three lines round the
	# trunk, and moves between them, which take the same flight code as a move from an old trail.)
	CMDS="$FRESH,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Cues 0,Leaf.StartDay 4"
	add 3 "Leaf.TestLines 3 0.6 ${FSIDE:-climb} ${FSEED:-11}"
	add 5 "Leaf.FliesInfo trail"
	# The test lines share their first metres up the trunk, so each move is forced with "here": the controlled ant is
	# put on the trunk at an angle round it (Leaf.WindSpot) and the swarm takes the stretch of that trail nearest it.
	B=7
	for m in 0:1 180:2 90:3 270:1 0:2; do
		deg=${m%%:*}; t=${m##*:}
		add $B "Leaf.WindSpot $deg ${FHEIGHT:-800}"
		add $((B + 1)) "Leaf.Aim trunk -10"
		add $((B + 1)) "Leaf.FliesNow $t here"
		shot $((B + 2)) "flight-a$deg-t$t-mid"
		shot $((B + 4)) "flight-a$deg-t$t-end"
		add $((B + 5)) "Leaf.FliesInfo"
		B=$((B + 7))
	done
	T=$((B + 3))
	;;
prompt)
	CMDS="$FRESH,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Cues 0,Leaf.StartDay 4"
	add 3 "Leaf.TestLines 2 0.6 climb 7"
	add 5 "Leaf.FliesNow 1"
	add 6 "Leaf.GoLeaf"
	add 7 "Leaf.Cut 0.3"
	add 9 "Leaf.FliesGoto -6 0 aim"
	shot 12 "own-calm"
	add 13 "Leaf.AutoMove 1"
	add 20 "Leaf.AutoMove 0"
	add 21 "Leaf.FliesInfo"
	add 85 "Leaf.FliesInfo"
	add 86 "Leaf.FliesGoto -6 0 aim"
	GUSTON 87
	shot 91 "own-down"
	T=95
	;;
*) echo "unknown mode $MODE"; exit 1 ;;
esac
[ -n "${EXTRA:-}" ] && CMDS="$CMDS,$EXTRA"
LOG=O2Test-$MODE.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/o2
MARK=$OUT/.o2-marker-$MODE
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-o2-flies-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\Scripts\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended -ResX=1920 -ResY=1080" >"$ROOT/Saved/Logs/O2Test-$MODE.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Flies|flies|scatters|Prompt|Day [0-9]+ starts|moves to|Leaf.Tune" | sed 's/^.*LogLeafline: //' | cut -c1-240
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/o2-$LABEL-$name.png"; echo "$OUT/o2-$LABEL-$name.png"
	n=$((n + 1))
done
if [ ${#NAMES[@]} -gt 0 ]; then echo "$n shots (expected ${#NAMES[@]})"; fi

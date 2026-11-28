#!/usr/bin/env bash
# O3 acceptance tests (puffball findability; docs/tech.md, Puffball, "Finding them").
# Usage: Tools/o3_puffball_test.sh <day2|walk|motes|days|off> [label]
#   day2   a fresh colony with Puffballs 1, day 2 (the first bird day; no trail yet): the placement log, then shots with
#          the HUD: from the nest (the pointer), 10 m from puffball 0 and 2 m from it (the motes and the pointer on it),
#          the wind panel's "Puffball N m", and today's first line laid (Leaf.TestLines) to grow the late one.
#   days   a fresh colony with Puffballs 1, AutoPlay six days (it never bursts one): each bird day's placement with
#          yesterday's trails (band, branch base, distance from trail bark).
#   off    as day2 with bPuffballNearWork, bPuffballMotes and bPuffballPointer off (the old rule, no motes, no pointer).
# Standalone game from this tree's editor binaries (ROOT, default this tree), save slot O3Test-<mode>, through the lock.
# Output: Saved/Logs/O3Test-<mode>.log, Saved/RefShots/o3/o3-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: o3_puffball_test.sh <day2|days|off> [label]}
LABEL=${2:-t}
SLOT=O3Test-$MODE
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune bird bPuffball True,Leaf.Puffballs 1"
CALM="Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400"
OFF=""
case "$MODE" in
day2|off)
	[ "$MODE" = off ] && OFF="Leaf.Tune bird bPuffballNearWork False,Leaf.Tune bird bPuffballMotes False,Leaf.Tune bird bPuffballPointer False,"
	CMDS="$FRESH,${OFF}$CALM,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.StartDay 2"
	add 2 "Leaf.BuildLine 0"
	add 3 "Leaf.Puffballs"
	add 3.5 "Leaf.BirdInfo"
	# From the nest: the shift's first worker, the follow camera as it starts.
	shot 5 "nest"
	add 6 "Leaf.Aim up 25"
	shot 8 "nest-up"
	# 10 m off puffball 0 (the ant 3 m before it on its branch), then 2 m.
	add 9 "Leaf.PuffballGo 0 300"
	add 10 "Leaf.PuffballLook 0 near 1000"
	shot 13 "10m"
	shot 17 "10m-b"
	add 18 "Leaf.PuffballLook 0 near 200"
	shot 21 "2m"
	add 22 "Leaf.PuffballLook off"
	add 22.5 "Leaf.PuffballGo 0 1000"
	shot 25 "follow-10m"
	add 26 "Leaf.Puffballs"
	# Today's first line: the late puffball beside it.
	add 27 "Leaf.TestLines 1 0.4 climb 7"
	add 34 "Leaf.Puffballs"
	add 35 "Leaf.LineInfo"
	T=40
	;;
walk)
	# Follow the pointer from the nest (Leaf.PuffballWalk steers at the puffball it shows), burst it, the bird leaves.
	CMDS="$FRESH,$CALM,Leaf.StartDay 2"
	add 2 "Leaf.BuildLine 0"
	add 3 "Leaf.Puffballs"
	add 4 "Leaf.PuffballWalk ${WALK:-walk} 150"
	for k in 1 2 3 4 5 6; do shot $((4 + k * 15)) "walk-$k"; done
	add 158 "Leaf.Puffballs"
	add 159 "Leaf.BirdInfo"
	T=165
	;;
motes)
	# The motes at distance: the camera held 6, 12, 20 and 30 m off each puffball (above and behind along its branch), and
	# from 1.5 m over the nest; HUD hidden.
	CMDS="$FRESH,$CALM,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.StartDay 2"
	add 2 "Leaf.BuildLine 0"
	t=3
	for n in 0 1; do
		for d in 600 1200 2000 3000; do
			add $t "Leaf.PuffballLook $n near $d"; shot $((t + 2)) "p$n-$((d / 100))m"; t=$((t + 3))
		done
		add $t "Leaf.PuffballLook $n nest"; shot $((t + 2)) "p$n-nest"; t=$((t + 3))
	done
	T=$((t + 3))
	;;
days)
	CMDS="$FRESH,Leaf.Delay 2 Leaf.AutoPlay 6 3 skip reload report quit"
	T=900
	;;
*) echo "unknown mode $MODE"; exit 1 ;;
esac
[ -n "${EXTRA:-}" ] && CMDS="$CMDS,$EXTRA"
LOG=O3Test-$MODE.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/o3
MARK=$OUT/.o3-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-o3-puffball-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended -ResX=1920 -ResY=1080" >"$ROOT/Saved/Logs/O3Test-$MODE.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Puffball|puffball|Bird: day|Day [0-9]+ starts|AutoPlay|Line [0-9]+ laid|Leaf.PuffballGo|Leaf.PuffballLook|Colony loaded" | sed 's/^.*LogLeafline: //' | cut -c1-700
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/o3-$LABEL-$name.png"; echo "$OUT/o3-$LABEL-$name.png"
	n=$((n + 1))
done
if [ ${#NAMES[@]} -gt 0 ]; then echo "$n shots (expected ${#NAMES[@]})"; fi

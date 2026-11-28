#!/usr/bin/env bash
# U1 shots: the wind panel at its worst (docs/ui-text.md, "Wind panel"). A fresh colony with the Puffballs level, day 5
# (a bird day; flies forced onto today's trails), two test lines, the ant put in the nearest knot, a gust, the wind map
# held. Shots in the gust warning and in the gust, then the text HUD (Leaf.HudIcons 0).
# Usage: Tools/u1_panel_shots.sh <lean 0|1> <720|1080> [label]
# Standalone game from this tree's editor binaries, save slot U1Test, through the lock (FOREST_LOCK_DIR / UNREAL_LOCK_SLOTS
# from the caller). Output: Saved/Logs/U1Test-<label>.log, Saved/RefShots/u1/u1-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
LEAN=${1:?usage: u1_panel_shots.sh <lean 0|1> <720|1080> [label]}
RES=${2:-1080}
LABEL=${3:-lean$LEAN-$RES}
case "$RES" in 720) RX=1280; RY=720 ;; *) RX=1920; RY=1080 ;; esac
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${RX}x${RY}"; NAMES+=("$2"); }
LEANB=$([ "$LEAN" = 1 ] && echo True || echo False)
CMDS="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune bird bPuffball True,Leaf.Puffballs 1,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune day bLeanWindPanel $LEANB,Leaf.StartDay 5"
add 2 "Leaf.BuildLine 0"
add 3 "Leaf.TestLines 2 0.4 any"
add 12 "Leaf.FliesNow 1"
add 14 "Leaf.GoKnot"
add 15 "Leaf.WindMap 1"
add 15.5 "Leaf.BirdInfo"
add 15.6 "Leaf.FliesInfo"
add 16 "Leaf.Gust 1"
shot 18 "warning"
shot 23 "gust-a"
shot 27 "gust-b"
add 28 "Leaf.WindMap 0"
shot 29 "gust-nomap"
add 30 "Leaf.HudIcons 0"
add 30.5 "Leaf.WindMap 1"
shot 32 "text"
add 33 "Leaf.WindMap 0"
shot 34 "text-nomap"
add 35 "Leaf.HudIcons 1"
# The urgent line: the own laden ant with the swarm ahead on its way home, then a dive.
add 36 "Leaf.FliesGoto -4 0"
add 37 "Leaf.Carry 0.5"
shot 39 "flies-ahead"
add 39.5 "Leaf.GoKnot windward 120"
add 40 "Leaf.BirdNow"
shot 41.5 "dive"
add 42 "Leaf.HudIcons 0"
shot 43 "dive-text"
add 44 "Leaf.HudIcons 1"
T=47
[ -n "${EXTRA:-}" ] && CMDS="$CMDS,$EXTRA"
LOG=U1Test-$LABEL.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/u1
MARK=$OUT/.u1-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-u1-panel}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=U1Test -unattended -ResX=$RX -ResY=$RY -windowed" >"$ROOT/Saved/Logs/U1Test-$LABEL.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Bird|Flies|flies|swarm|Knot|knot|Gust|gust|Wind panel|Day [0-9]+ starts|Line [0-9]+ laid|Puffball|Tune" | sed 's/^.*LogLeafline: //' | cut -c1-300 | head -60
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	mv "$f" "$OUT/u1-$LABEL-$name.png"; echo "$OUT/u1-$LABEL-$name.png"
	n=$((n + 1))
done
echo "$n shots (expected ${#NAMES[@]})"

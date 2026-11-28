#!/usr/bin/env bash
# U1 nest findability shots: the follow camera looking down the trunk, as an ant coming home sees it, at 20, 10 and 5 m
# above the ground, on four sides of the trunk (0, 90, 180, 270 degrees round from its windward side; Leaf.WindSpot), on
# the three trees of the one-tree game (Leaf.Move, Leaf.Confirm), with two test lines laid on each.
# Usage: Tools/u1_nest_shots.sh [label]   (EXTRA: more commands after the setup, e.g. switches; LADEN=1 hands the ant a
# piece before each shot so the nest pointer shows; PITCH: the camera pitch, default 20; RES: 720 or 1080)
# Output: Saved/Logs/U1Nest-<label>.log, Saved/RefShots/u1nest/<label>-t<tree>-<h>m-<deg>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
LABEL=${1:-base}
PITCH=${PITCH:-20}
case "${RES:-1080}" in 720) RX=1280; RY=720 ;; *) RX=1920; RY=1080 ;; esac
CMDS="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune wind CalmMin 900,Leaf.Tune wind CalmMax 900,Leaf.Bird 0,Leaf.StartDay 1${EXTRA:+,$EXTRA}"
NAMES=()
add() { CMDS="$CMDS,Leaf.Delay $1 $2"; }
t=2
add $t "Leaf.BuildLine 0"
for tree in 1 2 3; do
	if [ $tree -gt 1 ]; then
		add $t "Leaf.Move"; t=$((t + 4))
		add $t "Leaf.Confirm"; t=$((t + 6))
		add $t "Leaf.Bird 0"; t=$((t + 1))
	fi
	add $t "Leaf.TestLines 2 0.4 any"; t=$((t + 12))
	if [ "${FOOT:-0}" = 1 ]; then
		# On the ground at the trunk's foot, 0/90/180/270 degrees round from the nest's side, facing round toward the nest.
		for deg in 0 90 180 270; do
			add $t "Leaf.NestFoot $deg ${OUT:-150} ${PITCH:-10}"
			[ "${LADEN:-0}" = 1 ] && add $t "Leaf.Carry 0.4"
			add $((t + 2)) "HighResShot ${RX}x${RY}"
			NAMES+=("t$tree-foot-$deg")
			t=$((t + 3))
		done
		continue
	fi
	for h in ${HEIGHTS:-20 10 5}; do
		for deg in 0 90 180 270; do
			add $t "Leaf.WindSpot $deg $(awk "BEGIN{print int($h*100)}")"
			[ "${LADEN:-0}" = 1 ] && add $t "Leaf.Carry 0.4"
			add "$t.6" "Leaf.Aim down $PITCH"
			add $((t + 2)) "HighResShot ${RX}x${RY}"
			NAMES+=("t$tree-${h}m-$deg")
			t=$((t + 3))
		done
	done
done
T=$((t + 3))
LOG=U1Nest-$LABEL.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/u1nest
MARK=$OUT/.marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-u1-nest}" -- timeout $((T + 200)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=U1Nest -unattended -ResX=$RX -ResY=$RY -windowed" >"$ROOT/Saved/Logs/U1Nest-$LABEL.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Day [0-9]+ starts|Line [0-9]+ laid|WindSpot|NestFoot|Nest pointer|Nest file|Leaf.Move|Nest growth" | sed 's/^.*LogLeafline: //' | cut -c1-220 | head -80
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	mv "$f" "$OUT/$LABEL-$name.png"
	n=$((n + 1))
done
echo "$n shots (expected ${#NAMES[@]}) in $OUT"

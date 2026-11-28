#!/usr/bin/env bash
# O8 tests (overseer 28 Nov: the flies found in the world, not by a HUD marker).
# Usage: Tools/o8_flies_test.sh <look|pester|seen> [label]
#   pester the harm shown (bShowPester): the controlled scout pestered from the follow camera (in a x1 harvest), recruits
#         pestered seen from 10 m, then the recap and the nest screen. EXTRA="Leaf.Tune flies bShowPester False" before.
#   look  day 4, two test trails, a swarm on trail 1: the controlled ant 20, 12, 6 and 2 m from it on the trail (patch side,
#         facing home toward it) with the follow camera as it is after the teleport (no aim) and again aimed at the swarm, calm, each
#         with Leaf.FliesInfo (the hum's distance and volume); the same at 12 and 6 m down in a held gust; then test swarms
#         on the trunk at four angles round it (sunlit and shaded), 20, 12, 6 and 2 m up the bark from the ant with the
#         camera looking up the trunk, calm, and at 12 m down. EXTRA="Leaf.Tune flies bSwarmReads False" for the O2 look.
#   seen  SEED=<n>: a fresh colony played by AutoPlay for six days (safecut); every line laid on a fly day logs
#         "Flies: seen check" (does its scout's way up pass within 12 m of a swarm, with a line of sight).
# Standalone game from this tree's editor binaries (ROOT, default this tree), its own save slot, through the lock
# (LOCKDIR/LOCKSLOTS pass FOREST_LOCK_DIR/UNREAL_LOCK_SLOTS). Output: Saved/Logs/O8Test-<mode>[-s<seed>].log,
# Saved/RefShots/o8/o8-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: o8_flies_test.sh <look|seen> [label]}
LABEL=${2:-t}
SUF=""; [ -n "${SEED:-}" ] && SUF="-s$SEED"
SLOT=O8Test-$MODE$SUF
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune flies bFlies True,Leaf.Tune flies bGuards True"
GUSTON() { add "$1" "Leaf.Tune wind HoldMin 400"; add "$1" "Leaf.Tune wind HoldMax 400"; add "$1" "Leaf.Tune wind PeakForceDay1 0.01"; add "$1" "Leaf.Gust 0.01"; }
case "$MODE" in
look)
	# Recruits off (the trail keeps its pieces, so the swarm stays on it). The swarm's stretch lies about 11 m from the
	# nest and 57 m from the patch, so on the trail the ant stands on the patch side, facing home down the trail toward
	# it (a scout walking home).
	CMDS="$FRESH,Leaf.Recruits 0,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.StartDay 4"
	add 2 "Leaf.Tune flies ScatterRadius 0"
	add 3 "Leaf.TestLines 2 0.6 climb 7"
	add 5 "Leaf.FliesNow 1"
	B=7
	for m in 20 12 6 2; do
		add $B "Leaf.FliesGoto -$m 0"
		shot $((B + 4)) "trail-${m}m-calm"
		add $((B + 5)) "Leaf.FliesInfo"
		add $((B + 6)) "Leaf.FliesGoto -$m 0 aim"
		shot $((B + 10)) "trail-${m}m-calm-aim"
		B=$((B + 12))
	done
	add $B "Leaf.FliesNow ant ${ANT_UP:-1200}"
	B=$((B + 1))
	for deg in ${ANGLES:-0 90 180 270}; do
		for m in 20 12 6 2; do
			add $B "Leaf.WindSpot $deg ${SPOTH:-600}"
			add $((B + 1)) "Leaf.FliesNow ant $((m * 100))"
			add $((B + 1)) "Leaf.Aim up ${AIMPITCH:-18}"
			shot $((B + 5)) "a${deg}-${m}m-calm"
			B=$((B + 7))
		done
	done
	add $B "Leaf.FliesNow 1"
	add $((B + 1)) "Leaf.FliesGoto -12 0 aim"
	GUSTON $((B + 4))
	shot $((B + 8)) "trail-12m-down"
	add $((B + 9)) "Leaf.FliesInfo"
	add $((B + 10)) "Leaf.FliesGoto -6 0 aim"
	shot $((B + 14)) "trail-6m-down"
	add $((B + 15)) "Leaf.FliesInfo"
	B=$((B + 17))
	for deg in ${ANGLES:-0 90 180 270}; do
		add $B "Leaf.WindSpot $deg ${SPOTH:-600}"
		add $((B + 1)) "Leaf.FliesNow ant 1200"
		add $((B + 1)) "Leaf.Aim up ${AIMPITCH:-18}"
		shot $((B + 5)) "a${deg}-12m-down"
		B=$((B + 7))
	done
	T=$((B + 3))
	;;
pester)
	# The harm shown, from 10 m: the controlled ant 10 m on the nest side of a swarm on trail 1, aimed at it, while the
	# test trails' scouts walk home through it on their own (pestered in the shift); a shot every 0.6 s. Then the recap
	# and the nest screen (the Guards row after the first fly day). The bird is off (it would take pieces too).
	CMDS="$FRESH,Leaf.Bird 0,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.StartDay 4"
	add 2 "Leaf.Tune flies ScatterRadius 0"
	add 3 "Leaf.TestLines 2 0.6 climb 7"
	add 5 "Leaf.FliesNow 1"
	add 8 "Leaf.FliesGoto 10 0 aim"
	add 22 "Leaf.FliesGoto 10 0 aim"
	for k in $(seq 0 74); do shot "$(awk -v k=$k 'BEGIN{printf "%.1f", 25 + 0.6 * k}')" "far-$(printf %02d $k)"; done
	add 71 "Leaf.FliesInfo"
	add 72 "Leaf.Harvest"
	add 73 "Leaf.SkipHarvest"
	shot 78 "recap"
	add 80 "Leaf.Confirm"
	shot 83 "nest"
	T=87
	;;
pesterf)
	# The harm shown, from the follow camera: in a harvest held at x1 no ant is the player's, so after the cycle key moves
	# the camera onto a test scout walking home with its piece, the flies pester it like any other; a shot every 0.6 s.
	CMDS="$FRESH,Leaf.Bird 0,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.Tune line HarvestSpeed 1,Leaf.StartDay 4"
	add 3 "Leaf.TestLines 2 0.6 climb 7"
	add 5 "Leaf.FliesNow 1"
	add 6 "Leaf.Harvest"
	add 8 "Leaf.Hold cycle 0.1"
	for k in $(seq 0 74); do shot "$(awk -v k=$k 'BEGIN{printf "%.1f", 25 + 0.6 * k}')" "follow-$(printf %02d $k)"; done
	add 71 "Leaf.FliesInfo"
	T=74
	;;
seen)
	CMDS="${SEED:+Leaf.Tune day BaseSeed $SEED,}$FRESH,Leaf.StartDay 1,Leaf.Delay 2 Leaf.AutoPlay 6 3 skip buy reload safecut quit"
	T=${T:-900}
	;;
*) echo "unknown mode $MODE"; exit 1 ;;
esac
[ -n "${EXTRA:-}" ] && CMDS="$CMDS,$EXTRA"
LOG=O8Test-$MODE$SUF.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/o8
MARK=$OUT/.o8-marker-$MODE$SUF
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
QUIT=",Leaf.QuitAfter $T"; [ "$MODE" = seen ] && QUIT=""
for try in 1 2 3 4 5; do
	(export ${LOCKDIR:+FOREST_LOCK_DIR=$LOCKDIR} ${LOCKSLOTS:+UNREAL_LOCK_SLOTS=$LOCKSLOTS}; MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-o8-flies-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\Scripts\RunGame.bat" "$LOG" \
		"$CMDS$QUIT" "-LeafSlot=$SLOT -unattended -ResX=1920 -ResY=1080" >"$ROOT/Saved/Logs/O8Test-$MODE$SUF.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
if [ "$MODE" = seen ]; then
	grep -a "LogLeafline" "$F" | grep -a -E "Day [0-9]+ starts|seen check|settles on|flies over|fades out and in|day [0-9]+ summary" | sed 's/^.*LogLeafline: //' | cut -c1-260
else
	grep -a "LogLeafline" "$F" | grep -a -E "Flies|Leaf.Tune" | grep -a -v "in flight" | sed 's/^.*LogLeafline: //' | cut -c1-240
fi
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/o8-$LABEL-$name.png"; echo "$OUT/o8-$LABEL-$name.png"
	n=$((n + 1))
done
if [ ${#NAMES[@]} -gt 0 ]; then echo "$n shots (expected ${#NAMES[@]})"; fi

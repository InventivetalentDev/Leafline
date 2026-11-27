#!/usr/bin/env bash
# P3 acceptance test (docs/briefs/gameoff-weekend.md): wind on an empty ant, and the screen-edge warnings.
# Usage: Tools/p3_wind_test.sh <push|shots> [label]
#   push    one forced gust held 150 s on day 1; on a red, an amber and a green spot of the trunk (Leaf.WindSpot; SPOTS
#           overrides "50:red 90:amber 165:green"), with FWindTuning::bEmptyPush on and off: strafe round the trunk one
#           way and the other, climb, stand, grip, 2 s each from the spot, with Leaf.InputViz logging the speeds. Prints
#           the mean speeds per move (Tools/p3_push_summary.py: into / with / across the wind).
#   shots   HighResShot screenshots of both warnings: the wind's across the screen (calm, warning, gust), the same
#           gust on sheltered bark, the bird's sweep (Leaf.Carry, Leaf.BirdNow) and the grip prompt of a pushed empty ant.
# Standalone game from this tree's editor binaries (ROOT, default this tree), save slot P3Test, through the Unreal lock
# (LOCK, default Scripts/unreal-lock.sh of this tree). SEED (default 517192). Output: Saved/Logs/P3Test-<mode>.log,
# Saved/RefShots/p3/p3-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: p3_wind_test.sh <push|shots> [label]}
LABEL=${2:-t}
SEED=${SEED:-517192}
CMDS="Leaf.ResetSave,Leaf.StartDay 1 $SEED"
NAMES=()
add() { CMDS="$CMDS,Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
case "$MODE" in
push)
	# Natural gusts out of the way (long calm), one forced gust held 150 s (strength steady at the peak).
	add 2 "Leaf.InputViz 1"
	add 2 "Leaf.Tune wind HoldMin 150"
	add 2 "Leaf.Tune wind HoldMax 150"
	add 2 "Leaf.Tune wind CalmMin 400"
	add 2 "Leaf.Tune wind CalmMax 400"
	add 4 "Leaf.Gust 1"
	# Each move starts from the spot (placed again, camera facing the trunk, so screen right runs round it): strafe
	# right, strafe left, climb, stand, grip, 2 s each. 50 deg is red (exposure about 0.8), 90 the flank (amber, 0.5),
	# 165 the lee (green; from about 103 deg the trunk itself shelters the bark).
	B=10
	for spot in ${SPOTS:-50:red 90:amber 165:green}; do
		deg=${spot%%:*}
		for sw in True False; do
			add $B "Leaf.Tune wind bEmptyPush $sw"
			for move in "AutoStrafe 1|AutoStrafe 0" "AutoStrafe -1|AutoStrafe 0" "AutoMove 1|AutoMove 0" "AutoMove 0|" "Hold grip 2|"; do
				start=${move%%|*}; stop=${move#*|}
				add $B "Leaf.WindSpot $deg"
				add $(awk "BEGIN { print $B + 0.2 }") "Leaf.WindAim $deg -10"
				add $(awk "BEGIN { print $B + 0.8 }") "Leaf.$start"
				[ -n "$stop" ] && add $(awk "BEGIN { print $B + 2.8 }") "Leaf.$stop"
				B=$((B + 3))
			done
		done
	done
	T=$((B + 3))
	;;
shots)
	add 2 "Leaf.Vignette 1"
	add 2 "Leaf.Tune wind bEmptyPush True"
	add 2 "Leaf.Tune wind CalmMin 400"
	add 2 "Leaf.Tune wind CalmMax 400"
	add 2 "Leaf.Tune wind HoldMin 6"
	add 2 "Leaf.Tune wind HoldMax 6"
	# Wind across the screen: the trunk's flank (exposure about 0.5), camera facing the trunk, so the wind runs across.
	add 4 "Leaf.WindSpot 90"
	add 4.3 "Leaf.WindAim 90 -10"
	shot 6 wind-calm
	add 7 "Leaf.Gust 1"
	shot 8.5 wind-warning-1.5s
	shot 9.9 wind-warning-2.9s
	shot 10.6 wind-rising
	shot 12 wind-gust
	# The same on sheltered bark (lee): nothing at the edges.
	add 22 "Leaf.WindSpot 175"
	add 22.3 "Leaf.WindAim 175 -10"
	add 24 "Leaf.Gust 1"
	shot 29 wind-gust-sheltered
	# A pushed empty ant (red spot, wind across): the grip prompt.
	add 40 "Leaf.WindSpot 60"
	add 40.3 "Leaf.WindAim 60 -10"
	add 41 "Leaf.Gust 1"
	shot 47.5 push-prompt
	# The bird: a laden ant on exposed bark, the dive called at once (2.5 s to the pass).
	add 58 "Leaf.WindSpot 40"
	add 58.3 "Leaf.WindAim 40 -10"
	add 59 "Leaf.Carry 0.5"
	add 61 "Leaf.BirdNow"
	shot 61.2 bird-0.2s
	shot 61.5 bird-0.5s
	shot 61.7 bird-0.7s
	shot 62.0 bird-1.0s
	shot 62.8 bird-1.8s
	shot 63.4 bird-2.4s
	T=70
	;;
*) echo "unknown mode $MODE"; exit 1 ;;
esac
LOG=P3Test-$MODE.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/p3
MARK=$OUT/.p3-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" && touch "$MARK"
(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-p3-wind-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
	"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=P3Test -unattended -ResX=1920 -ResY=1080" >"$ROOT/Saved/Logs/P3Test-$MODE.lock.log" 2>&1)
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "WindSpot|Vignette|pushed along|push eased|blown off|rode out|Leaf.Tune wind b|BirdNow|knocked off" | sed 's/^.*LogLeafline: //' | cut -c1-220
[ "$MODE" = push ] && py -3 "$HERE/Tools/p3_push_summary.py" "$F"
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/p3-$LABEL-$name.png"; echo "$OUT/p3-$LABEL-$name.png"
	n=$((n + 1))
done
if [ ${#NAMES[@]} -gt 0 ]; then echo "$n shots (expected ${#NAMES[@]})"; fi

#!/usr/bin/env bash
# P3 acceptance test (docs/briefs/gameoff-weekend.md): wind on an empty ant, and the screen-edge warnings.
# Usage: Tools/p3_wind_test.sh <push|shots> [label]
#   push    one forced gust held 150 s on day 1; on a red, an amber and a green spot of the trunk (Leaf.WindSpot; SPOTS
#           overrides "50:red 90:amber 165:green"), with FWindTuning::bEmptyPush on and off: strafe round the trunk one
#           way and the other, climb, stand, grip, 2 s each from the spot, with Leaf.InputViz logging the speeds. Prints
#           the mean speeds per move (Tools/p3_push_summary.py: into / with / across the wind).
#   shots   HighResShot screenshots of both warnings: the wind's across the screen (calm, warning, gust), the same
#           gust on sheltered bark, the bird's sweep (Leaf.Carry, Leaf.BirdNow) and the grip prompt of a pushed empty ant.
#   twig    (review fixes) the same held gust on a level 4 cm twig across the wind (Leaf.WindTwig; TWIG overrides "4"):
#           strafe round it one way and the other and stand, with the drift held to what full input can counter
#           (EmptyPushCounterShare 0.65) and without that limit (0). The summary's "head" column is the net motion
#           against the drift (positive: full input gains on it), "round" where the ant is round the twig from windward.
#   switch  (review fixes) worker 1 standing on a red spot in a held gust; Leaf.Cycle switches to worker 0 (sent home
#           high on the trunk) and Leaf.PushWatch logs how far worker 1 moves every 0.1 s; then back to worker 1 and
#           the push switched off mid-gust (Leaf.Tune wind bEmptyPush False) with the same watch.
#   day50   (review fixes) tree 3, day 50 on it (Leaf.Move twice, Leaf.StartDay 50): an empty ant on the windward face
#           in a full gust, with FWindTuning::bEmptyNeverBlownOff on (holds on) and then off (the old rule).
#   perf    (review fixes) the screen-edge warnings' cost: a held gust, the ant on a red spot (the push off, so it
#           stays there), camera Leaf.WindAim ${AIM:-180 -10}; CsvProfile captures of 12 s with Leaf.Vignette 1, 0, 1, 0
#           (t.MaxFPS 0, r.VSync 0) and Leaf.VignetteStat; prints each capture's frame and thread times and the
#           vignette's own columns (game-thread ms a frame, triangles).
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
twig)
	add 2 "Leaf.InputViz 1"
	add 2 "Leaf.Tune wind HoldMin 150"
	add 2 "Leaf.Tune wind HoldMax 150"
	add 2 "Leaf.Tune wind CalmMin 400"
	add 2 "Leaf.Tune wind CalmMax 400"
	add 4 "Leaf.Gust 1"
	# Round the twig at full input the ant laps it about once a second, so each strafe passes the side where it walks
	# against the drift several times: 6 s each, and the summary's "opp" column takes only those lines.
	B=10
	for share in 0.65 0; do
		add $B "Leaf.Tune wind EmptyPushCounterShare $share"
		for move in "AutoStrafe 1|AutoStrafe 0" "AutoStrafe -1|AutoStrafe 0" "AutoMove 0|"; do
			start=${move%%|*}; stop=${move#*|}
			add $B "Leaf.WindTwig ${TWIG:-4}"
			# 0.8 s for the camera to settle along the twig (standing meanwhile, the drift carries the ant toward its lee).
			add $(awk "BEGIN { print $B + 0.8 }") "Leaf.$start"
			[ -n "$stop" ] && add $(awk "BEGIN { print $B + 6.8 }") "Leaf.$stop"
			B=$((B + 7))
		done
	done
	add $B "Leaf.Tune wind EmptyPushCounterShare 0.65"
	T=$((B + 3))
	;;
switch)
	add 2 "Leaf.InputViz 1"
	add 2 "Leaf.Tune wind HoldMin 150"
	add 2 "Leaf.Tune wind HoldMax 150"
	add 2 "Leaf.Tune wind CalmMin 400"
	add 2 "Leaf.Tune wind CalmMax 400"
	# Worker 0 high on the lee side, a few steps, a piece, sent home: it walks home for a while (Returning), and
	# worker 1 comes out 1.4 s later.
	add 3 "Leaf.WindSpot 165 3000"
	add 3.5 "Leaf.AutoMove 1"
	add 5.5 "Leaf.AutoMove 0"
	add 6 "Leaf.Carry 0.5"
	add 6.5 "Leaf.SendHome"
	add 9 "Leaf.Gust 1"
	# Worker 1 stands on a red spot in the gust (drift about 60 cm/s), then the camera switches to worker 0.
	add 14 "Leaf.WindSpot 50"
	add 14.2 "Leaf.WindAim 50 -10"
	add 16 "Leaf.PushWatch 1 2.5"
	add 16.55 "Leaf.Cycle"
	# Back to worker 1, pushed again; the push switched off mid-gust.
	add 20 "Leaf.Cycle"
	add 22 "Leaf.PushWatch -1 2.5"
	add 22.55 "Leaf.Tune wind bEmptyPush False"
	add 26 "Leaf.Tune wind bEmptyPush True"
	T=28
	;;
day50)
	CMDS="Leaf.ResetSave,Leaf.OneTree 1,Leaf.StartDay 1 $SEED"
	add 2 "Leaf.Move"
	add 4 "Leaf.Move"
	add 6 "Leaf.StartDay 50"
	add 9 "Leaf.InputViz 1"
	add 9 "Leaf.Tune wind HoldMin 12"
	add 9 "Leaf.Tune wind HoldMax 12"
	add 9 "Leaf.Tune wind CalmMin 400"
	add 9 "Leaf.Tune wind CalmMax 400"
	add 9.5 "Leaf.TreeReport"
	# The windward face of the trunk (exposure about 1): the empty ant's force passes its hold at the gust.
	add 10 "Leaf.WindSpot 0"
	add 10.2 "Leaf.WindAim 0 -10"
	add 11 "Leaf.Gust 1"
	add 40 "Leaf.Tune wind bEmptyNeverBlownOff False"
	add 41 "Leaf.WindSpot 0"
	add 41.2 "Leaf.WindAim 0 -10"
	add 42 "Leaf.Gust 1"
	add 70 "Leaf.Tune wind bEmptyNeverBlownOff True"
	T=72
	;;
perf)
	# The push off, so the ant stays on the red spot (pushed, it drifts into the lee within seconds and the warning
	# fades there); a held gust; captures of 12 s with the warnings on, off, on, off.
	CMDS="$CMDS,t.MaxFPS 0,r.VSync 0"
	add 2 "Leaf.Tune wind HoldMin 300"
	add 2 "Leaf.Tune wind HoldMax 300"
	add 2 "Leaf.Tune wind CalmMin 400"
	add 2 "Leaf.Tune wind CalmMax 400"
	add 2 "Leaf.Tune wind bEmptyPush False"
	add 3 "Leaf.Vignette 1"
	add 4 "Leaf.WindSpot 50"
	add 4.3 "Leaf.WindAim ${AIM:-180 -10}"
	add 5 "Leaf.Gust 1"
	B=13
	for v in 1 0 1 0; do
		add $B "Leaf.Vignette $v"
		add $((B + 1)) "CsvProfile START"
		add $((B + 1)) "Leaf.VignetteStat 12"
		add $((B + 13)) "CsvProfile STOP"
		B=$((B + 15))
	done
	add $B "Leaf.Tune wind bEmptyPush True"
	T=$((B + 2))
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
grep -a "LogLeafline" "$F" | grep -a -E "WindSpot|WindTwig|Vignette|pushed along|push eased|push stops|held on|blown off|rode out|Leaf.Tune wind|BirdNow|knocked off|PushWatch|Camera switched|Day [0-9]+ starts|Leaf.Move|CsvProfile" | sed 's/^.*LogLeafline: //' | cut -c1-220
case "$MODE" in push|twig) py -3 "$HERE/Tools/p3_push_summary.py" "$F" ;; esac
if [ "$MODE" = perf ]; then
	for c in $(find "$ROOT/Saved/Profiling/CSV" -maxdepth 1 -name '*.csv' -newer "$MARK" 2>/dev/null | sort); do
		py -3 "$HERE/Tools/csv_fps.py" --skip 1 --extra "LeafVignette/GameThread/Draw" "LeafVignette/Tris" --label "$(basename "$c")" "$c"
	done
fi
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/p3-$LABEL-$name.png"; echo "$OUT/p3-$LABEL-$name.png"
	n=$((n + 1))
done
if [ ${#NAMES[@]} -gt 0 ]; then echo "$n shots (expected ${#NAMES[@]})"; fi

#!/usr/bin/env bash
# F5 "Chamber walls" (FNestGrowthTuning::bNestScreenArt2, UI/NestArt.cpp): the nest screen with Codex's art against the
# switch off, at three colony sizes, keyboard and pad prompts. Git Bash; one game run through the lock wrapper.
#   Tools/f5_nest_art_shots.sh [label]
# Sizes: small (10 hauled, no milestone), mid1 (105, one), mid2 (200, two), large (340, all three); each with the art
# on and off, then the large one with pad prompts (Leaf.PadIcons 1), and reaching milestone 3 from 320 (log line + shot).
# PERF=1: no shots; frame time on the large colony's nest screen, off and on alternated three times (CSV captures).
# Env: ROOT (checkout), HOLDER, RES (WxH, default 1920x1080), FOREST_LOCK_DIR / UNREAL_LOCK_SLOTS, EXTRA (commands at
# the start). Shots: Saved/RefShots/f5/f5-<label>-<RES>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
LABEL=${1:-t}
RES=${RES:-1920x1080}
RX=${RES%x*}
RY=${RES#*x}
SLOT=F5NestArt
CMDS="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.Bird 0,Leaf.StartDay 1,Leaf.NestGrowth 1,Leaf.PadIcons 0${EXTRA:+,$EXTRA}"
NAMES=()
add() { CMDS="$CMDS,Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot $RES"; NAMES+=("$2"); }
ART="Leaf.Tune nest bNestScreenArt2"
pair() { # t name: the art on, then off
	add "$1" "$ART True"
	shot "$(awk "BEGIN{print $1+1}")" "$2-on"
	add "$(awk "BEGIN{print $1+1.6}")" "$ART False"
	shot "$(awk "BEGIN{print $1+2.6}")" "$2-off"
	add "$(awk "BEGIN{print $1+3.2}")" "$ART True"
}
add 2 "Leaf.BuildLine 0"
if [ "${PERF:-0}" = 1 ]; then
	# Frame time on the nest screen (large colony): CSV captures of SECS (default 8) s, off and on alternated three times.
	SECS=${SECS:-8}
	add 3 "Leaf.Give 340"
	add 4.5 "Leaf.Harvest"
	add 16 "Leaf.Hold cut 0.2"
	add 18 "Leaf.Hold cut 0.2"
	t=22
	PERFORDER=()
	for k in 1 2 3; do
		for v in False True; do
			add $t "$ART $v"; add $((t + 2)) "CsvProfile START"; add $((t + 2 + SECS)) "CsvProfile STOP"
			PERFORDER+=("$v"); t=$((t + 4 + SECS))
		done
	done
	T=$((t + 2))
	add 3.5 "Leaf.NestGrowth 1"
	CMDS="$CMDS"
fi
if [ "${PERF:-0}" != 1 ]; then
add 3 "Leaf.Give 10"
add 4.5 "Leaf.Harvest"
add 16 "Leaf.Hold cut 0.2"
pair 19 small
add 23 "Leaf.Give 95"
pair 24 mid1
add 28 "Leaf.Give 95"
pair 29 mid2
add 33 "Leaf.Give 120"
pair 34 m3almost
add 38 "Leaf.Give 20"
pair 39 large
add 43 "Leaf.PadIcons 1"
shot 44 large-pad
add 44.6 "$ART False"
shot 45.6 large-pad-off
T=48
fi
LOG=F5NestArt-$RY.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/f5
MARK=$OUT/.f5-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-f5-nest}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\Scripts\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended -windowed -ResX=$RX -ResY=$RY" >"$ROOT/Saved/Logs/F5NestArt.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Nest screen|Nest art|Milestone|milestone|Leaf.Tune nest|Recap" | sed 's/^.*LogLeafline: //' | cut -c1-260
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	mv "$f" "$OUT/f5-$LABEL-$RES-$name.png"; echo "$OUT/f5-$LABEL-$RES-$name.png"
	n=$((n + 1))
done
echo "$n shots (expected ${#NAMES[@]})"
if [ "${PERF:-0}" = 1 ]; then
	k=0
	for c in $(find "$ROOT/Saved/Profiling/CSV" -name '*.csv' -newer "$MARK" | sort); do
		py -3 "$HERE/Tools/csv_fps.py" --skip 1 --label "art ${PERFORDER[$k]:-?}" "$c"
		k=$((k + 1))
	done
fi

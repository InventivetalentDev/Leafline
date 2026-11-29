#!/usr/bin/env bash
# F7 shots: the bottom prompts' size (FDayTuning::bPromptSizeMatch; owner, 29 Nov: "the tab hint is way oversized").
# A fresh colony, day 1 on the trunk, calm, two test lines (so the panels have lines). Each prompt is drawn through
# Leaf.PromptShot (the real draw call, the text forced): the usual prompt line (cut, gust grip, ride, fire), the large
# prompt (shift, ride) and the urgent "Grip!" hint; first with the switch off, then on. The log gets each size
# ("PromptShot sizes at ...").
# Usage: Tools/f7_prompt_shots.sh <1080|1440|2000> [label]
# Standalone game from this tree's editor binaries, save slot F7Test, through the lock (LOCKDIR / LOCKSLOTS for a named slot).
# Output: Saved/Logs/F7Test-<label>.log, Saved/RefShots/f7/f7-<label>-<off|on>-<prompt>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
RES=${1:-1080}
LABEL=${2:-$RES}
case "$RES" in 1440) RX=2560; RY=1440 ;; 2000) RX=2000; RY=1125 ;; *) RX=1920; RY=1080 ;; esac
CMDS="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Bird 0,Leaf.PadIcons 0,Leaf.StartDay 1"
NAMES=()
add() { CMDS="$CMDS,Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${RX}x${RY}"; NAMES+=("$2"); }
add 2 "Leaf.BuildLine 0"
add 3 "Leaf.TestLines 2 0.4 any"
add 7 "Leaf.WindSpot 0"
T=9
for SW in off on; do
	[ "$SW" = on ] && add $T "Leaf.Tune day bPromptSizeMatch True"
	for P in "line|cut|Hold {Cut}: cut a piece" "line|grip|Gust! Hold {Grip} to grip" "line|follow|Hold {Follow}: ride the trail" \
		"line|fire|Release {Cut}: fire   {Cancel}: keep it" "big|shift|{Cycle}: shift to another ant" \
		"big|ride|Hold {Follow}: ride the trail" "grip|urgent|Grip! {Grip}"; do
		KIND=${P%%|*}; REST=${P#*|}; NAME=${REST%%|*}; TEXT=${REST#*|}
		add "$T.2" "Leaf.PromptShot $KIND $TEXT"
		shot "$((T + 1))" "$SW-$NAME"
		T=$((T + 2))
	done
done
add $T "Leaf.PromptShot off"
T=$((T + 2))
LOG=F7Test-$LABEL.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/f7
MARK=$OUT/.f7-marker-$LABEL
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 FOREST_LOCK_DIR=${LOCKDIR:-${FOREST_LOCK_DIR:-}} UNREAL_LOCK_SLOTS=${LOCKSLOTS:-${UNREAL_LOCK_SLOTS:-2}} \
		"$LOCK" "${HOLDER:-f7-prompt}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=F7Test -unattended -ResX=$RX -ResY=$RY -windowed" >"$ROOT/Saved/Logs/F7Test-$LABEL.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "PromptShot sizes|Tune" | sed 's/^.*LogLeafline: //' | cut -c1-400
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	mv "$f" "$OUT/f7-$LABEL-$name.png"; echo "$OUT/f7-$LABEL-$name.png"
	n=$((n + 1))
done
echo "$n shots (expected ${#NAMES[@]})"

#!/usr/bin/env bash
# Screenshots of R1, the route-aware cut arc (docs/tech.md, "The arc judges the trail"): one standalone game, a fresh colony,
# the next scout's test walk to a leaf (Leaf.RouteWalk), the cut held and grown in steps, a HighResShot at each size, then
# the tinted stretch (Leaf.RouteView) and the same arc with the switch off. Runs through the Unreal lock.
# Usage: Tools/r1_shots.sh <label> [discover]
#   discover   only lays the walk and logs how the arc judges sizes 0.1 to 1.0 there (pick SIZES from it), no shots
# Environment: ROOT (default this tree), SEED (base seed, default 1112), LEAF (Leaf.RouteWalk's leaf: climb, exposed,
#   sheltered or an index; default sheltered), PICK (its seed, default 7), PEAK (Leaf.Tune wind PeakForceDay1, default the
#   game's), SIZES (three sizes, default "0.3 0.6 0.95"), VIEW (Leaf.RouteView's metres off and up, default "3 0").
# Output: Saved/RefShots/r1-<label>-<n>-<what>.png (1920x1080) and the R1 lines of the log.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LABEL=${1:?usage: r1_shots.sh <label> [discover]}
MODE=${2:-shots}
LEAF=${LEAF:-sheltered}
PICK=${PICK:-7}
read -r S1 S2 S3 <<< "${SIZES:-0.3 0.6 0.95}"
VIEW=${VIEW:-3 0}
CMDS="Leaf.Tune day BaseSeed ${SEED:-1112},Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.StartDay 1,Leaf.Bird 0,Leaf.Tune cut bRouteRisk 1"
[ -n "${PEAK:-}" ] && CMDS="$CMDS,Leaf.Tune wind PeakForceDay1 $PEAK"
NAMES=()
if [ "$MODE" = discover ]; then
	CMDS="$CMDS,Leaf.Delay 4 Leaf.RouteWalk $LEAF 0.1 $PICK"
	T=12
else
	CMDS="$CMDS,Leaf.Delay 4 Leaf.RouteWalk $LEAF $S1 $PICK,Leaf.Delay 9 HighResShot 1920x1080"; NAMES+=("1-size$S1")
	CMDS="$CMDS,Leaf.Delay 10 Leaf.RouteWalk size $S2,Leaf.Delay 14 HighResShot 1920x1080"; NAMES+=("2-size$S2")
	CMDS="$CMDS,Leaf.Delay 15 Leaf.RouteWalk size $S3,Leaf.Delay 19 HighResShot 1920x1080"; NAMES+=("3-size$S3")
	CMDS="$CMDS,Leaf.Delay 20 Leaf.RouteView $VIEW,Leaf.Delay 23 HighResShot 1920x1080"; NAMES+=("4-tint")
	CMDS="$CMDS,Leaf.Delay 24 Leaf.RouteView off,Leaf.Delay 24.5 Leaf.Tune cut bRouteRisk 0,Leaf.Delay 27 HighResShot 1920x1080"; NAMES+=("5-size$S3-switchoff")
	CMDS="$CMDS,Leaf.Delay 28 Leaf.RouteWalk stop"
	T=32
fi
LOG=R1Shots-$LABEL.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots
MARK=$OUT/.r1-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" && touch "$MARK"
(MSYS_NO_PATHCONV=1 "$HERE/Scripts/unreal-lock.sh" "r1-shots-$LABEL" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
	"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=R1Shots -unattended" >"$ROOT/Saved/Logs/R1Shots-$LABEL.lock.log" 2>&1)
F=$ROOT/Saved/Logs/$LOG
grep -a "LogLeafline" "$F" | grep -a -E "Leaf.RouteWalk|Leaf.RouteView|Route risk|route tint|Wind for day|Leaf.Tune|Warning:" | sed 's/^.*LogLeafline: //' | cut -c1-400
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/r1-$LABEL-$name.png"; echo "$OUT/r1-$LABEL-$name.png"
	n=$((n + 1))
done
echo "$n shots (expected ${#NAMES[@]})"

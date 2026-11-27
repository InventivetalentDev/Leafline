#!/usr/bin/env bash
# Screenshots of the in-world wind cues (docs/briefs/in-world-cues.md): one forced gust per pass, each pass on one spot
# with Leaf.Cues 0 or 1, shot from the normal camera at fixed times after the gust starts (warning 3 s, then rising
# 1.2 s, then holding). Standalone game from this tree's editor binaries, save slot CuesTest. Runs through the Unreal
# lock; the editor of this tree must be closed.
# Usage: Tools/cues_shots.sh <exposed|sheltered|both|grip> [label]
#   exposed / sheltered   Leaf.FaceWind on the trunk's windward / lee side, cues off then on
#   both                  exposed off, exposed on, sheltered off, sheltered on (one run)
#   grip                  windward side, cues off then on; the ant grips as the gust rises (Leaf.Hold grip)
#   limb                  (in PASSES) on a limb, the wind running across its surface: LIMB (default "Leaf.Teleport 21 0.4")
#   leaf / leafgrip       (in PASSES) beside a cuttable leaf (Leaf.GoLeaf, the usual play view); leafgrip grips as the gust rises
#   canopy                (in PASSES) a fixed canopy view with the wind across the screen: CANOPY (default
#                         "Leaf.Goto 1489 530 26801 -22 -12", day 1 of seed 517192; Leaf.GoLeaf picks a random leaf)
#   Placement and aim happen only when the spot changes, so off and on passes of one spot see the same bark.
#   Negative AT values shoot before the gust (calm). OFFSET (seconds, default 0) starts every pass later, e.g. to run
#   commands first in TUNE (shift 3: "Leaf.Delay 1.1 Leaf.Carry 1,Leaf.Delay 1.3 Leaf.SendHome,Leaf.Delay 3.1 Leaf.Carry 1,
#   Leaf.Delay 3.3 Leaf.SendHome" with OFFSET=5).
# Environment: ROOT (default this script's tree), SEED, AIM (camera yaw relative to the wind: 0 downwind, 180 upwind,
#   default 90), PITCH (default -12), TUNE (commands run first, e.g. "Leaf.Tune wind CueFrontSpeed 500"),
#   AT (seconds after the gust for each shot, default "1.0 2.0 2.6 3.2 4.5"; grip "3.45 3.6 3.75 4.4 5.6"),
#   PASSES (spot:cues[:Field=Value/Field=Value] list, e.g. "sheltered:1 exposed:1:CueBrightness=0.3"; the fields are
#   set with Leaf.Tune wind just before that pass and stay set for the passes after it; AIM=<deg> aims that pass instead).
# Output: Saved/RefShots/cues-<label>-<spot>-<off|on>-<seconds>.png, and the wind cue lines of the log.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")   # this checkout, as C:/... or D:/... (read by Git Bash and Windows)
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
# add <a> <b>: a + b for decimal seconds (Git Bash has no bc).
add() { awk -v a="$1" -v b="$2" 'BEGIN { print a + b }'; }
MODE=${1:?usage: cues_shots.sh <exposed|sheltered|both|grip> [label]}
LABEL=${2:-t}
SEED=${SEED:-517192}
AIM=${AIM:-90}
PITCH=${PITCH:--12}
case "$MODE" in
	exposed|sheltered) DEF="$MODE:0 $MODE:1" ;;
	both) DEF="exposed:0 exposed:1 sheltered:0 sheltered:1" ;;
	grip) DEF="grip:0 grip:1" ;;
	*) echo "unknown mode $MODE"; exit 1 ;;
esac
PASSES=${PASSES:-$DEF}
# Shot times: AT for every pass if given, else per spot (grip passes shoot round the grip at +3.3 s).
AT_GUST=${AT:-1.0 2.0 2.6 3.2 4.5}
AT_GRIP=${AT:-3.45 3.6 3.75 4.4 5.6}
CMDS="Leaf.ResetSave,Leaf.StartDay 1 $SEED,Leaf.CuesLog 1"
[ -n "${TUNE:-}" ] && CMDS="$CMDS,$TUNE"
# One pass every 14 s from 6 s: a forced gust is over within about 10 s, and day 1's calm after it lasts at least 9 s.
NAMES=()
k=0
for pass in $PASSES; do
	IFS=: read -r spot c tune <<< "$pass"
	face=$spot; [ "$spot" = grip ] && face=exposed
	PLACE="Leaf.FaceWind $face"; [ "$spot" = limb ] && PLACE=${LIMB:-Leaf.Teleport 21 0.4}
	case "$spot" in leaf|leafgrip) PLACE="Leaf.GoLeaf" ;; canopy) PLACE=${CANOPY:-Leaf.Goto 1489 530 26801 -22 -12} ;; esac
	GRIP=0; case "$spot" in grip|leafgrip) GRIP=1 ;; esac
	onoff=off; [ "$c" = 1 ] && onoff=on
	B=$((${OFFSET:-0} + 6 + 14 * k))
	G=$(add "$B" 0.2)
	PAIM=$AIM
	for fv in ${tune//\// }; do [ "${fv%%=*}" = AIM ] && PAIM=${fv#*=}; done
	if [ "$PLACE" != "${LASTPLACE:-}" ]; then
		CMDS="$CMDS,Leaf.Delay $((B - 3)) $PLACE"
		LASTPLACE=$PLACE; LASTAIM=
	fi
	if [ "$PAIM" != "${LASTAIM:-}" ]; then
		CMDS="$CMDS,Leaf.Delay $((B - 2)) Leaf.WindAim $PAIM $PITCH"
		LASTAIM=$PAIM
	fi
	CMDS="$CMDS,Leaf.Delay $B Leaf.Cues $c,Leaf.Delay $G Leaf.Gust 1"
	[ "$c" = 1 ] && CMDS="$CMDS,Leaf.Delay $G Leaf.CuesStat 8"
	if [ -n "${tune:-}" ]; then
		for fv in ${tune//\// }; do [ "${fv%%=*}" = AIM ] || CMDS="$CMDS,Leaf.Delay $((B - 1)) Leaf.Tune wind ${fv%%=*} ${fv#*=}"; done
	fi
	[ $GRIP = 1 ] && CMDS="$CMDS,Leaf.Delay $(add "$G" 3.3) Leaf.Hold grip 4"
	ATS=$AT_GUST; [ $GRIP = 1 ] && ATS=$AT_GRIP
	for a in $ATS; do
		CMDS="$CMDS,Leaf.Delay $(add "$G" "$a") HighResShot 1"
		NAMES+=("$spot-$onoff${tune:+-p$k}-$a")
	done
	k=$((k + 1))
done
T=$((${OFFSET:-0} + 6 + 14 * k))
LOG=CuesTest-$MODE.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots
MARK=$OUT/.cues-marker
mkdir -p "$OUT" "$SHOTDIR" && touch "$MARK"
# The timeout sits inside the lock, so waiting for the lock never counts against it.
# MSYS_NO_PATHCONV: Git Bash passes /c and the game arguments to cmd.exe as written. The lock is machine-wide.
(MSYS_NO_PATHCONV=1 "$HERE/Scripts/unreal-lock.sh" "cues-$MODE" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
	"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=CuesTest -unattended" >"$ROOT/Saved/Logs/CuesTest-$MODE.lock.log" 2>&1)
tail -3 "$ROOT/Saved/Logs/CuesTest-$MODE.lock.log" | grep -a "unreal-lock" | grep -v "released by"
F=$ROOT/Saved/Logs/$LOG
grep -a "LogLeafline" "$F" | grep -a -E "FaceWind:|Leaf.Cues |Leaf.Tune|wind\.Cue|Wind cues: game|Error|Warning:" | sed 's/^.*LogLeafline: //' | cut -c1-200
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/cues-$LABEL-$name.png"; echo "$OUT/cues-$LABEL-$name.png"
	n=$((n + 1))
done
echo "$n shots (expected ${#NAMES[@]})"

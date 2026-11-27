#!/usr/bin/env bash
# Grass sway: the same cross-wind view (the day-1 wind of seed 15161 blows toward yaw 57) at calm, then in a gust (Leaf.Gust), seed 15161, RefShot slot, HUD hidden.
# Usage: ROOT=<tree> Tools/grass_sway_shots.sh <label>   -> Saved/RefShots/<label>-calm-1/2.png, <label>-gust-1/2/3.png
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")   # this checkout, as C:/... or D:/... (read by Git Bash and Windows)
ROOT=$(cygpath -m "${ROOT:-$HERE}")
LABEL=${1:?usage: grass_sway_shots.sh <label>}
WINROOT=$(cygpath -w "$ROOT")
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots
LOG=$ROOT/Saved/Logs/GrassSway.log
mkdir -p "$SHOTDIR" "$OUT"
STEPS=(
 "0|Leaf.NewDay 15161" "4|Leaf.Cinematic 1" "5|Leaf.Goto -547 1550 7 140 -4"
 "9|HighResShot 1" "9.6|HighResShot 1"
 "11|Leaf.Gust 1" "17|HighResShot 1" "17.5|HighResShot 1" "18|HighResShot 1"
 "22|Leaf.QuitAfter 1"
)
VIEWS=(calm-1 calm-2 gust-1 gust-2 gust-3)
CMDS=""
for s in "${STEPS[@]}"; do
	t=${s%%|*}; c=${s#*|}
	if [ -z "$CMDS" ]; then CMDS="$c"; else CMDS="$CMDS,Leaf.Delay $t $c"; fi
done
MARK=$(mktemp -p "${TMPDIR:-/tmp}" grasssway.XXXX)
sleep 1
# The space after RefShot is needed: RunGame.bat splits an unquoted -LeafSlot=X at "=" (and the game then uses the owner's slot).
# MSYS_NO_PATHCONV: Git Bash passes /c and the game arguments to cmd.exe as written. The lock is machine-wide.
(MSYS_NO_PATHCONV=1 timeout 300 "$HERE/Scripts/unreal-lock.sh" grass-sway -- cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" GrassSway.log "$CMDS" "-LeafSlot=RefShot " >/dev/null 2>&1)
i=0
for f in $(find "$SHOTDIR" -name '*.png' -newer "$MARK" | sort); do
	[ $i -ge ${#VIEWS[@]} ] && break
	cp "$f" "$OUT/$LABEL-${VIEWS[$i]}.png"; i=$((i+1))
done
rm -f "$MARK"
echo "$i screenshots in $OUT (label $LABEL)"
grep -a "grass material\|Wind\b.*Gust\|Leaf.Gust" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | head -6

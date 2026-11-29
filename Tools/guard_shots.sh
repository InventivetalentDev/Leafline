#!/usr/bin/env bash
# The guard on a carried piece (Guards upgrade; playtest 29 Nov: "guard ant on the leaf floats in mid-air"). A fresh
# colony buys Guards 3 before day 1 (every piece guarded), calm air, Leaf.Cinematic 1, then HighResShot 1920x1080 of the controlled ant's guarded
# piece. Usage: ROOT=<tree> Tools/guard_shots.sh <label> <poses|ride> [size]
#   poses  sizes 0.05, 0.5 and 1 (31, 65 and 100 cm), each standing on the ground by the nest, walking (Leaf.AutoMove 1) and gripping
#          (Leaf.Hold grip: pressed flat), then a size-1 prize piece (W1's rim) standing and gripping through a full gust
#   ride   a scout cuts [size] (default 1, a prize) on the windward side (Leaf.RouteWalk exposed) and rides home laden
#          (Leaf.PrizeTest ride): shots during the ride
# Files: Saved/RefShots/guard/<label>-<mode>-<view>.png; the log's Guard lines are printed. LOCKSLOT=<n> takes that one
# machine lock slot (main hands out named slots); without it the usual two.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
LABEL=${1:?usage: guard_shots.sh <label> <poses|ride> [size]}
MODE=${2:-poses}
SIZE=${3:-1}
WINROOT=$(cygpath -w "$ROOT")
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/guard
LOGNAME=GuardShots-$MODE.log
LOG=$ROOT/Saved/Logs/$LOGNAME
SLOT=GuardShots
mkdir -p "$SHOTDIR" "$OUT"
rm -f "$ROOT/Saved/SaveGames/$SLOT.sav"
if [ -n "${LOCKSLOT:-}" ]; then export FOREST_LOCK_DIR=D:/UnrealProjects/wt/locks/unreal-$LOCKSLOT UNREAL_LOCK_SLOTS=1; fi
# A fresh slot starts between days, so the purchases go through before the day starts.
START="Leaf.Give 400,Leaf.Buy 5,Leaf.Buy 5,Leaf.Buy 5,Leaf.Upgrades,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune cam BoomLength ${BOOM:-220},Leaf.Cinematic 1,Leaf.StartDay 1"
STEPS=()
VIEWS=()
T=4
at() { STEPS+=("$T|$1"); }
shot() { STEPS+=("$T|HighResShot 1920x1080"); VIEWS+=("$1"); }
case "$MODE" in
	poses)
		at "${SPOT:-Leaf.NestFoot 90 150 3}"
		for s in 0.05 0.5 1; do
			T=$((T+1)); at "Leaf.Carry $s"
			T=$((T+2)); shot "s$s-stand"
			T=$((T+1)); at "Leaf.AutoMove 1"
			T=$((T+2)); shot "s$s-walk"
			at "Leaf.AutoMove 0"
			T=$((T+1)); at "Leaf.Hold grip 3"
			T=$((T+2)); shot "s$s-grip"
			T=$((T+2))
		done
		at "Leaf.PrizeTest give 1"
		T=$((T+2)); shot "prize-stand"
		T=$((T+1)); at "Leaf.Gust 1"
		T=$((T+2)); at "Leaf.Hold grip 12"
		T=$((T+3)); shot "prize-grip-gust"
		T=$((T+2)); shot "prize-grip-gust2"
		T=$((T+8)); at "Leaf.QuitAfter 1"
		;;
	ride)
		STEPS+=("2|Leaf.RouteWalk exposed $SIZE" "9|Leaf.PrizeTest mark" "10|Leaf.RouteWalk stop" "11|Leaf.PrizeTest ride 200")
		VIEWS=(ride-1 ride-2 ride-3 ride-4)
		STEPS+=("12.5|HighResShot 1920x1080" "14|HighResShot 1920x1080" "15.5|HighResShot 1920x1080" "17|HighResShot 1920x1080" "40|Leaf.QuitAfter 1")
		;;
	*) echo "unknown mode $MODE"; exit 2 ;;
esac
CMDS="$START"
for s in "${STEPS[@]}"; do CMDS="$CMDS,Leaf.Delay ${s%%|*} ${s#*|}"; done
MARK=$(mktemp -p "${TMPDIR:-/tmp}" guardshots.XXXX)
sleep 1
(MSYS_NO_PATHCONV=1 timeout 300 "$HERE/Scripts/unreal-lock.sh" "guard-shots-$LABEL" -- cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOGNAME" "$CMDS" "-LeafSlot=$SLOT -unattended" >/dev/null 2>&1)
i=0
for f in $(find "$SHOTDIR" -name '*.png' -newer "$MARK" | sort); do
	[ $i -ge ${#VIEWS[@]} ] && break
	cp "$f" "$OUT/$LABEL-$MODE-${VIEWS[$i]}.png"; i=$((i+1))
done
rm -f "$MARK" "$ROOT/Saved/SaveGames/$SLOT.sav"
echo "$i of ${#VIEWS[@]} screenshots in $OUT ($LABEL-$MODE-*)"
grep -a "LogLeafline" "$LOG" | grep -a -E "Guard|Leaf.Buy|Upgrade|Leaf.Carry|PrizeTest|grips|lets go|blown off|riding|ride over|Error" | sed 's/^\[[^]]*\]\[[^]]*\]//' | head -60

#!/usr/bin/env bash
# N2c acceptance shots (puffballs you can see; docs/tech.md, "Puffballs you can see").
# Usage: Tools/n2c_seen_test.sh <on|off> [label]
#   On each of the three trees (Leaf.Move between them): two lines laid (today's trails), today's puffballs grown again
#   with them (Leaf.Puffballs force), then from a line route 15 m and 30 m from puffball 0, camera toward it, pointer off,
#   at noon (sunlit) and in the evening (low sun): a still, then the breath started (Leaf.PuffBreath 0) and three frames
#   across it (0.5, 1.5, 2.5 s in).
#   on:  bPuffballInSight, bPuffballSunSide, bPuffballBreath, bPuffballBreathSound on; off: all four off (the old rule).
# Standalone game from this tree's binaries (ROOT), slot N2cTest-<mode>, through the lock (LOCKDIR, LOCKSLOTS; main lent
# slot 3). Output: Saved/Logs/N2cTest-<mode>.log, Saved/RefShots/n2c/n2c-<label>-t<tree>-<sun>-<d>m-<frame>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: n2c_seen_test.sh <on|off> [label]}
LABEL=${2:-$MODE}
SLOT=N2cTest-$MODE
CMDS=""
NAMES=()
t=0
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
V=$([ "$MODE" = off ] && echo False || echo True)
SW="Leaf.Tune bird bPuffballInSight $V,Leaf.Tune bird bPuffballSunSide $V,Leaf.Tune bird bPuffballBreath $V,Leaf.Tune bird bPuffballBreathSound $V,Leaf.Tune bird bPuffballOutOnBranch $V"
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune bird bPuffball True,Leaf.Puffballs 1,Leaf.Tune bird bPuffballPointer False,Leaf.Tune bird CircleDistance 20000,Leaf.Tune bird SwoopInterval 100000"
CALM="Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune wind StreakCount 0,Leaf.Cues 0"
CMDS="$FRESH,$SW,$CALM,Leaf.StartDay 2"
t=2
for tree in 1 2 3; do
	if [ $tree -gt 1 ]; then
		add $t "Leaf.PuffballLook off"; t=$((t + 1))
		add $t "Leaf.Move"; t=$((t + 4))
		add $t "Leaf.Confirm"; t=$((t + 4))
	fi
	add $t "Leaf.TestLines 2 0.4 climb 7"; t=$((t + 3))
	add $t "Leaf.Puffballs force"; t=$((t + 1))
	add $t "Leaf.Puffballs"; t=$((t + 1))
	for sun in noon evening; do
		add $t "Leaf.Tune look SunTimeOverride $([ $sun = noon ] && echo 0.5 || echo 1.0)"; t=$((t + 2))
		for d in 15 30; do
			add $t "Leaf.PodView best $d eye"
			shot $((t + 2)) "t$tree-$sun-${d}m-a"
			add $((t + 2)).2 "Leaf.PuffBreath -1"
			shot $((t + 2)).7 "t$tree-$sun-${d}m-b"
			shot $((t + 3)).7 "t$tree-$sun-${d}m-c"
			shot $((t + 4)).7 "t$tree-$sun-${d}m-d"
			t=$((t + 6))
		done
	done
done
T=$((t + 3))
LOG=N2cTest-$MODE.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/n2c
MARK=$OUT/.n2c-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 FOREST_LOCK_DIR=${LOCKDIR:-D:/UnrealProjects/wt/locks/unreal-3} UNREAL_LOCK_SLOTS=${LOCKSLOTS:-1} "$LOCK" "${HOLDER:-n2c-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended -ResX=1920 -ResY=1080" >"$ROOT/Saved/Logs/N2cTest-$MODE.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Puffballs: (day|sight)|PodView|PuffBreath|Day [0-9]+ starts|Colony moves|Move card" | grep -av "Leaf.Delay" | sed 's/^.*LogLeafline: //' | cut -c1-900
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/n2c-$LABEL-$name.png"
	n=$((n + 1))
done
echo "$n shots (expected ${#NAMES[@]}) in $OUT"

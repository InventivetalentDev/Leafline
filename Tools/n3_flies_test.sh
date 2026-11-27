#!/usr/bin/env bash
# N3 acceptance tests (docs/briefs/gameoff-new-features.md, "N3: Flies and guards").
# Usage: Tools/n3_flies_test.sh <pester|firstday|shots|megajam> [label]
#   pester    tests 1 to 3 in one run (day 1, calm held 400 s, Leaf.FliesNow ignores the schedule):
#             a swarm on trail 1, laden recruits (and the scout walking home) drop their pieces; the controlled ant
#             rides through the swarm and scatters it, it re-forms 60 sim s later; a held gust hides it and laden
#             recruits pass; a new colony with Guards 3 (Leaf.Give, Leaf.Buy 5 x3): guarded pieces pass; two lines
#             on exposed bark (Leaf.TestLines exposed) with their exposure profiles and whether they get a swarm.
#   firstday  test 4: day 1 on tree 1 has no flies; Leaf.Move, day 1 on tree 2: one swarm at the first shift start
#             with trails, the hint and the "Flies on Trail N" row (shot), the wind map's hatched patch (shot);
#             Leaf.Move again, tree 3: two swarms.
#   shots     test 7: a test swarm (Leaf.FliesNow ant) about 2 m and 10 m from the camera on the trunk at four
#             angles round it (some sunlit, some in shade), wind held calm, cues off, ScatterRadius 0.
#   megajam   test 6: D:/UnrealProjects/AntTreeGame/Saved/SaveGames/Megajam-day3.sav.orig (written by the
#             megajam-submission package) loads, lists its upgrades (Guards at 0) and plays its next day.
# Standalone game from this tree's editor binaries (ROOT, default this tree), save slot N3Test (megajam: N3Megajam),
# through the Unreal lock. Output: Saved/Logs/N3Test-<mode>.log, Saved/RefShots/n3/n3-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: n3_flies_test.sh <pester|firstday|shots|megajam> [label]}
LABEL=${2:-t}
SLOT=N3Test
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune flies bFlies True"
case "$MODE" in
pester)
	CMDS="$FRESH,Leaf.Tune flies bGuards False,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.StartDay 1"
	# Test 1a: a swarm on trail 1 in still air; the scout walking home and the recruits come back through it.
	add 3 "Leaf.TestLines 1 0.6 sheltered 7"
	add 4 "Leaf.FliesNow 1"
	add 5 "Leaf.FliesInfo trail"
	# Test 2: the controlled ant (the next scout) put 4 m nest-side of the swarm on its trail rides up through it.
	add 100 "Leaf.FliesGoto 4 0 aim"
	add 101 "Leaf.Hold follow 6"
	add 165 "Leaf.FliesInfo"
	# Test 1b: a gust held 400 s (too weak to blow anyone off): the swarm is gone, laden recruits pass.
	add 167 "Leaf.Tune wind HoldMin 400"
	add 167 "Leaf.Tune wind HoldMax 400"
	add 167 "Leaf.Tune wind PeakForceDay1 0.01"
	add 168 "Leaf.Gust 1"
	add 300 "Leaf.FliesInfo"
	# Test 1c: a new colony with Guards 3 (every recruit trip guarded, and the scouts' pieces).
	add 302 "Leaf.ResetSave"
	add 304 "Leaf.Give 400"
	add 305 "Leaf.Buy 5"
	add 306 "Leaf.Buy 5"
	add 307 "Leaf.Buy 5"
	add 308 "Leaf.Upgrades"
	add 309 "Leaf.Tune flies bGuards True"
	add 309 "Leaf.Tune wind HoldMin 2.5"
	add 309 "Leaf.Tune wind HoldMax 4"
	add 309 "Leaf.Tune wind PeakForceDay1 0.22"
	add 310 "Leaf.StartDay 1"
	add 313 "Leaf.TestLines 1 0.6 sheltered 7"
	add 314 "Leaf.FliesNow 1"
	# Test 3: lines laid to leaves on the exposed side: their exposure along the route, and whether a swarm takes them.
	add 395 "Leaf.TestLines 2 0.6 exposed 7"
	add 397 "Leaf.FliesInfo trail"
	add 398 "Leaf.FliesNow 2"
	add 400 "Leaf.FliesNow 3"
	add 402 "Leaf.FliesInfo"
	T=410
	;;
firstday)
	CMDS="$FRESH,Leaf.Tune flies bGuards True,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Cues 0,Leaf.StartDay 1"
	add 3 "Leaf.FliesInfo"
	add 4 "Leaf.Move"
	add 9 "Leaf.StartDay 1"
	add 12 "Leaf.TestLines 2 0.6 sheltered 7"
	add 14 "Leaf.FliesInfo trail"
	shot 18 "tree2-hint"
	add 19 "Leaf.FliesGoto 6 0 aim"
	add 21 "Leaf.WindMap 1"
	shot 24 "tree2-windmap"
	add 25 "Leaf.WindMap 0"
	add 26 "Leaf.FliesGoto 2.5 0 aim"
	shot 30 "tree2-near"
	add 32 "Leaf.Move"
	add 37 "Leaf.StartDay 1"
	add 40 "Leaf.TestLines 3 0.6 sheltered 11"
	add 43 "Leaf.FliesInfo trail"
	shot 46 "tree3-two"
	T=55
	;;
shots)
	CMDS="$FRESH,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.StartDay 1"
	add 2 "Leaf.Tune flies ScatterRadius 0"
	add 2 "Leaf.BuildLine 0"
	B=4
	for deg in ${ANGLES:-0 90 180 270}; do
		add $B "Leaf.WindSpot $deg 1500"
		add $((B + 1)) "Leaf.FliesNow ant 40"
		add $((B + 1)) "Leaf.Aim up ${AIMPITCH:-10}"
		shot $((B + 4)) "a${deg}-2m"
		add $((B + 5)) "Leaf.FliesNow ant 850"
		shot $((B + 8)) "a${deg}-10m"
		B=$((B + 10))
	done
	T=$((B + 3))
	;;
megajam)
	SLOT=N3Megajam
	cp -p "/d/UnrealProjects/AntTreeGame/Saved/SaveGames/Megajam-day3.sav.orig" "$ROOT/Saved/SaveGames/N3Megajam.sav" || exit 1
	CMDS="Leaf.Delay 3 Leaf.Upgrades,Leaf.Delay 4 Leaf.TreeReport megajam,Leaf.Delay 5 Leaf.AutoPlay 1 3 skip buy quit"
	T=200
	;;
*) echo "unknown mode $MODE"; exit 1 ;;
esac
LOG=N3Test-$MODE.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/n3
MARK=$OUT/.n3-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-n3-flies-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
	"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended -ResX=1920 -ResY=1080" >"$ROOT/Saved/Logs/N3Test-$MODE.lock.log" 2>&1)
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Flies|flies|Leaf.FliesGoto|scatters|Recruit [0-9]+ (home|pestered|blown)|Worker [0-9]+ (home|lost)|Colony loaded|Bought|level [0-9]/|AutoPlay|Day [0-9]+ starts|Migrated|Move card|moves to" | sed 's/^.*LogLeafline: //' | cut -c1-240
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/n3-$LABEL-$name.png"; echo "$OUT/n3-$LABEL-$name.png"
	n=$((n + 1))
done
if [ ${#NAMES[@]} -gt 0 ]; then echo "$n shots (expected ${#NAMES[@]})"; fi

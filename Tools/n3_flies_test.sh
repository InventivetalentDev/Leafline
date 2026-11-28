#!/usr/bin/env bash
# N3 acceptance tests (docs/briefs/gameoff-new-features.md, "N3: Flies and guards").
# Usage: Tools/n3_flies_test.sh <pester|firstday|prompt|shots|megajam> [label]
#   pester    tests 1 to 3 in one run (day 1, calm held 400 s, Leaf.FliesNow ignores the schedule):
#             a swarm on trail 1, laden recruits (and the scouts walking home) drop their pieces; a held gust hides a
#             swarm on trail 3 and laden recruits pass; a new colony with Guards 3 (Leaf.Give, Leaf.Buy 5 x3): guarded
#             pieces pass; the controlled ant walks up into a test swarm and scatters it, it re-forms 60 sim s later;
#             test 3 by Leaf.FliesRedTest: the stretch rule on straight climbs up the red face, the flank and the lee.
#   firstday  test 4: day 1 on tree 1 has no flies; Leaf.Move, day 1 on tree 2: one swarm at the first shift start
#             with trails, the hint and the "Flies on Trail N" row (shot), the wind map's hatched patch (shot);
#             Leaf.Move again, tree 3: two swarms.
#   shots     test 7: a test swarm (Leaf.FliesNow ant) about 2 m and 10 m from the camera on the trunk at four
#             angles round it (some sunlit, some in shade), wind held calm, cues off, ScatterRadius 0.
#   prompt    the flies' shift prompt (follow-up round): ignored, the piece is dropped; shifted to, the swarm scatters and the
#             piece gets home; the time to spare is logged (Leaf.FliesPromptTest).
#   megajam   test 6: D:/UnrealProjects/AntTreeGame/Saved/SaveGames/Megajam-day3.sav.orig (written by the
#             megajam-submission package) loads, lists its upgrades (Guards at 0) and plays its next day.
# Standalone game from this tree's editor binaries (ROOT, default this tree), save slot N3Test (megajam: N3Megajam),
# through the Unreal lock. Output: Saved/Logs/N3Test-<mode>.log, Saved/RefShots/n3/n3-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: n3_flies_test.sh <pester|firstday|prompt|shots|megajam> [label]}
LABEL=${2:-t}
SLOT=N3Test-$MODE
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune flies bFlies True"
case "$MODE" in
pester)
	CMDS="$FRESH,Leaf.Tune flies bGuards False,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Pool 6,Leaf.StartDay 1"
	# Test 1a: a swarm on trail 1 in still air; the scouts walking home and the recruits come back through it.
	add 3 "Leaf.TestLines 2 0.4 climb 7"
	add 4 "Leaf.FliesNow 1"
	add 5 "Leaf.FliesInfo trail"
	add 90 "Leaf.FliesInfo"
	# Test 1b: a third trail (the controlled scout lays it), a swarm on it while its recruits are out, and a gust held
	# 400 s (too weak to blow anyone off): the swarm is gone and the laden recruits pass.
	add 95 "Leaf.TestLines 1 0.4 climb 3"
	add 97 "Leaf.FliesNow 3"
	add 98 "Leaf.Tune wind HoldMin 400"
	add 98 "Leaf.Tune wind HoldMax 400"
	add 98 "Leaf.Tune wind PeakForceDay1 0.01"
	add 99 "Leaf.Gust 1"
	add 200 "Leaf.FliesInfo"
	# Test 1c: a new colony buys Guards 3 at a recap (every recruit trip and the scouts' pieces guarded).
	add 205 "Leaf.ResetSave"
	add 206 "Leaf.Tune wind HoldMin 2.5"
	add 206 "Leaf.Tune wind HoldMax 4"
	add 206 "Leaf.Tune wind PeakForceDay1 0.22"
	add 207 "Leaf.Give 400"
	add 208 "Leaf.AutoPlay 1 3 skip"
	add 235 "Leaf.Buy 5"
	add 236 "Leaf.Buy 5"
	add 237 "Leaf.Buy 5"
	add 238 "Leaf.Upgrades"
	add 239 "Leaf.Tune flies bGuards True"
	add 240 "Leaf.StartDay 1"
	add 243 "Leaf.TestLines 2 0.4 climb 7"
	add 244 "Leaf.FliesNow 1"
	# Test 3: the stretch rule on a straight climb up the red (windward) face, the flank and the lee; the trails' profiles.
	add 320 "Leaf.FliesRedTest 0"
	add 321 "Leaf.FliesRedTest 90"
	add 322 "Leaf.FliesRedTest 180"
	add 323 "Leaf.FliesInfo trail"
	# Test 2: the controlled ant on the lee of the trunk walks up into a test swarm 4 m above it: scattered; back 60 sim s later.
	add 325 "Leaf.WindSpot 180 1500"
	add 326 "Leaf.WindAim 180 -10"
	add 327 "Leaf.FliesNow ant 400"
	add 329 "Leaf.AutoMove 1"
	add 334 "Leaf.AutoMove 0"
	add 336 "Leaf.FliesInfo"
	add 395 "Leaf.FliesInfo"
	T=400
	;;
firstday)
	CMDS="$FRESH,Leaf.Tune flies bGuards True,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Cues 0,Leaf.StartDay 1"
	add 3 "Leaf.FliesInfo"
	add 4 "Leaf.Move"
	add 9 "Leaf.StartDay 1"
	add 12 "Leaf.TestLines 2 0.6 climb 7"
	add 14 "Leaf.FliesInfo trail"
	shot 18 "tree2-hint"
	add 19 "Leaf.FliesGoto 6 0 aim"
	add 21 "Leaf.WindMap 1"
	shot 24 "tree2-windmap"
	add 25 "Leaf.WindMap 0"
	add 26 "Leaf.FliesGoto 2.5 0 aim"
	shot 30 "tree2-near"
	# R1: the flies row is on screen while the player cuts (the trail a cut is judged against may carry a swarm).
	add 31 "Leaf.GoLeaf"
	add 32 "Leaf.Hold cut 3"
	shot 33.5 "tree2-cutting"
	add 37 "Leaf.Move"
	add 42 "Leaf.StartDay 1"
	add 45 "Leaf.TestLines 3 0.6 climb 11"
	add 48 "Leaf.FliesInfo trail"
	shot 51 "tree3-two"
	T=60
	;;
prompt)
	# The flies' shift prompt on the first fly day (tree 2): a scout walks home through a swarm on its own trail.
	# First ignored (its piece is dropped, as before), then on a new day shifted to with the cycle key a second after the
	# prompt shows (the scout walks on, scatters the swarm, its piece gets home). Leaf.FliesPromptTest logs the time to spare.
	CMDS="$FRESH,Leaf.Tune flies bGuards False,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.StartDay 1"
	add 3 "Leaf.Move"
	add 8 "Leaf.StartDay 1"
	add 11 "Leaf.FliesPromptTest ignore"
	add 12 "Leaf.TestLines 1 0.6 climb 7"
	# A swarm put on the scout's way at once (Leaf.FliesNow skips the rule that keeps swarms out of a walking scout's
	# warning horizon), as when a later scout heads home along a trail that already has one.
	add 12.5 "Leaf.FliesNow 1"
	add 14 "Leaf.FliesInfo trail"
	add 100 "Leaf.FliesInfo"
	add 102 "Leaf.StartDay 1"
	add 105 "Leaf.FliesPromptTest shift"
	add 106 "Leaf.TestLines 1 0.6 climb 7"
	add 108 "Leaf.FliesInfo trail"
	add 195 "Leaf.FliesInfo"
	NAMES+=("prompt-ignore" "prompt-shift")
	T=200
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
		add $((B + 4)) "Leaf.FliesInfo"
		add $((B + 5)) "Leaf.FliesNow ant 850"
		shot $((B + 8)) "a${deg}-10m"
		add $((B + 8)) "Leaf.FliesInfo"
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
# EXTRA: more commands run at the start (e.g. EXTRA="r.DepthOfFieldQuality 0,Leaf.Tune flies MinBodyPixels 6").
[ -n "${EXTRA:-}" ] && CMDS="$CMDS,$EXTRA"
LOG=N3Test-$MODE.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/n3
MARK=$OUT/.n3-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
# The lock wrapper answers 76 when it reads a slot as stale; wait and try again (a few times).
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-n3-flies-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended -ResX=1920 -ResY=1080" >"$ROOT/Saved/Logs/N3Test-$MODE.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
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

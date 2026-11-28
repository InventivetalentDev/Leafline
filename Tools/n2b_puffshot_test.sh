#!/usr/bin/env bash
# N2b acceptance tests (the puff shot; docs/tech.md, Puffball, "The puff shot").
# Usage: Tools/n2b_puffshot_test.sh <mode> [label]
#   circle  pick up (shot of the pod overhead), aim with the real button (Leaf.PodAim: the arc, the ring, time slowed,
#           the camera eased out; released along the camera turned onto the bird), then a computed shot with a second
#           pod (Leaf.PodFire bird wait); the bird away 90 s, the swoops unchanged, circling again after.
#   dive    a dive at a scout walking home, the pod holder 6 m from it (Leaf.PodTarget); the real button with the camera
#           tracking the bird (Leaf.PodAim bird), 1 s into the dive: the dive ends, the scout keeps its piece.
#   close   the same, fired once the diving bird is within 10 m.
#   late    the dive cannot break off (bTestNoBreakOff); a computed shot meets the bird 0.4 s before its pass: "last
#           second", away twice as long.
#   miss    a shot 8 m wide of the circling bird: the pod is spent, nothing else.
#   flies   a swarm 4 m from the ant (Leaf.FliesNow ant 400), a shot at the bark 1.5 m ahead: the swarm scatters.
#   drop    pick, drop (G), pick again.
#   home    pick, send home (Q): the pod stays on the bark.
#   gust    pick, a full gust (Leaf.Gust 1) on exposed bark: the empty ant with a pod as without.
#   shift   pick, shift to the scout walking home (Leaf.Cycle) and back: the pod stays with the first ant; it fires after.
#   motes   the world cue with the pointer off: the ant on a line route 15 and 30 m from each puffball, the camera along
#           the route (trail) and at the puffball (look), HUD on. MOTES: Leaf.Tune commands for the motes first.
# Standalone game from this tree's binaries (ROOT, default this tree), save slot N2bTest-<mode>, through the lock
# (LOCKDIR/LOCKSLOTS: the lock's folder and slots; main lent slot 3).
# Output: Saved/Logs/N2bTest-<mode>.log, Saved/RefShots/n2b/n2b-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: n2b_puffshot_test.sh <circle|dive|close|late|miss|flies|drop|home|gust|shift|motes> [label]}
LABEL=${2:-t}
SLOT=N2bTest-$MODE
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune bird bPuffball True,Leaf.Tune bird bPuffShot ${SHOT:-True},Leaf.Puffballs 1"
CALM="Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400"
PICK() { add "$1" "Leaf.PuffballGo ${2:-0} 40"; add "$(awk "BEGIN{print $1+1}")" "Leaf.PodPick"; add "$(awk "BEGIN{print $1+1.5}")" "Leaf.PodInfo"; }
DAY=2
case "$MODE" in
circle)
	PICK 3 0
	add 3.2 "Leaf.Puffballs"
	add 3.4 "Leaf.BirdInfo"
	shot 6 "carry"
	add 7 "Leaf.PodFire bird wait"
	add 70 "Leaf.PodInfo"
	add 70.2 "Leaf.BirdInfo"
	add 166 "Leaf.BirdInfo"
	PICK 168 1
	add 171 "Leaf.PodAim 2.4 bird"
	shot 172 "aim"
	shot 173 "aim-b"
	add 178 "Leaf.PodInfo"
	add 178.2 "Leaf.BirdInfo"
	shot 178.5 "after-aim"
	T=185
	;;
dive|late|close)
	# Worker 0 lays a line on the exposed side and walks home laden (an unattended scout); worker 1 comes out, picks
	# puffball 0, and is put 6 m from the scout; the bird is called (again every 0.5 s until it dives).
	#   dive:  the real button with the aim help: the camera tracks the bird (lead) through a 0.6 s hold, 1 s into the dive.
	#   close: the same once the diving bird is within 10 m (the arc is flat and fast there).
	#   late:  the dive cannot break off (bTestNoBreakOff, tests only); a computed shot meets the bird 0.4 s before its
	#          pass, inside CommitSeconds.
	[ "$MODE" != dive ] && PRE2="Leaf.Tune bird bTestNoBreakOff True,"
	add 2 "Leaf.TestLines 1 0.4 exposed 7"
	PICK 4.5 0
	if [ "$MODE" = dive ]; then add 6.5 "Leaf.PodTarget 6"; else add 6.5 "Leaf.PodTarget 6 behind"; fi
	case "$MODE" in
	dive) add 6.7 "Leaf.PodAim 0.6 bird indive" ;;
	close) add 6.7 "Leaf.PodAim 0.4 bird indive within10 clear" ;;
	late) add 6.7 "Leaf.PodFire birdlate indive" ;;
	esac
	shot 9 "$MODE-prompt"
	shot 14 "$MODE-after"
	add 30 "Leaf.PodInfo"
	add 30.2 "Leaf.BirdInfo"
	add 31 "Leaf.LineInfo"
	T=36
	;;
miss)
	PICK 3 0
	add 6 "Leaf.PodFire miss wait"
	add 30 "Leaf.PodInfo"
	add 30.2 "Leaf.BirdInfo"
	T=35
	;;
flies)
	DAY=3
	FLY="Leaf.Tune flies bFlies True,"
	PICK 4 0
	add 7 "Leaf.FliesNow ant 400"
	add 9 "Leaf.FliesInfo"
	add 10 "Leaf.PodFire near"
	shot 11 "burst"
	add 13 "Leaf.FliesInfo"
	add 13.5 "Leaf.PodInfo"
	T=18
	;;
drop)
	PICK 3 0
	add 6 "Leaf.PodDrop"
	add 7 "Leaf.PodInfo"
	add 7.2 "Leaf.Puffballs"
	add 8 "Leaf.PodPick"
	add 9 "Leaf.PodInfo"
	T=12
	;;
home)
	PICK 3 0
	add 6 "Leaf.SendHome"
	add 8 "Leaf.PodInfo"
	add 8.2 "Leaf.Puffballs"
	T=12
	;;
gust)
	PICK 3 0
	add 6 "Leaf.WindSpot 0 2500"
	add 6.5 "Leaf.PodInfo"
	add 7 "Leaf.Gust 1"
	add 22 "Leaf.PodInfo"
	add 22.2 "Leaf.Puffballs"
	T=26
	;;
shift)
	# Worker 0 lays a line and walks home; worker 1 picks puffball 0, shifts to worker 0 (watched on its way home) and
	# back: the pod stays with worker 1 throughout, then it fires (near) as usual.
	add 2 "Leaf.TestLines 1 0.4 climb 7"
	PICK 4.5 0
	add 7 "Leaf.Cycle"
	add 9 "Leaf.PodInfo"
	add 9.2 "Leaf.PodPick"
	add 10 "Leaf.Cycle"
	add 12 "Leaf.PodInfo"
	add 13 "Leaf.PodFire near"
	add 15 "Leaf.PodInfo"
	T=18
	;;
motes)
	# The world cue with the pointer off (overseer, 28 Nov): two lines laid, the ant on a line route 15 and 30 m from
	# each puffball, the camera along the route toward the cut (not told where to look), then at the puffball.
	PRE2="Leaf.Tune bird bPuffballPointer False,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,${MOTES:-}"
	add 2 "Leaf.TestLines 2 0.4 climb 7"
	t=5
	for n in 0 1; do
		for d in 15 30; do
			for v in trail look; do
				add $t "Leaf.PodView $n $d $v"; shot $((t + 2)) "p$n-${d}m-$v${MLABEL:-}"; t=$((t + 3))
			done
		done
	done
	T=$((t + 3))
	;;
*) echo "unknown mode $MODE"; exit 1 ;;
esac
CMDS="$FRESH,${FLY:-}${PRE2:-}$CALM,Leaf.StartDay $DAY,$CMDS"
[ -n "${EXTRA:-}" ] && CMDS="$CMDS,$EXTRA"
LOG=N2bTest-$MODE.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/n2b
MARK=$OUT/.n2b-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 FOREST_LOCK_DIR=${LOCKDIR:-D:/UnrealProjects/wt/locks/unreal-3} UNREAL_LOCK_SLOTS=${LOCKSLOTS:-1} "$LOCK" "${HOLDER:-n2b-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended -ResX=1920 -ResY=1080" >"$ROOT/Saved/Logs/N2bTest-$MODE.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Puff|puff|Bird:|Leaf.Pod|Flies:|blown off|Gust|Worker [0-9]|Day [0-9]+ starts|Send home" | grep -a -v "Bird: sound" | sed 's/^.*LogLeafline: //' | cut -c1-600
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/n2b-$LABEL-$name.png"; echo "$OUT/n2b-$LABEL-$name.png"
	n=$((n + 1))
done
if [ ${#NAMES[@]} -gt 0 ]; then echo "$n shots (expected ${#NAMES[@]})"; fi

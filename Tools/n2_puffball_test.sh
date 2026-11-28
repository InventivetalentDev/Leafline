#!/usr/bin/env bash
# N2 acceptance tests (docs/briefs/gameoff-new-features.md, "N2: The puffball").
# Usage: Tools/n2_puffball_test.sh <bird|flies|shots|ring|megajam> [label]
#   bird     a new colony with Puffballs 1 (Leaf.Puffballs 1) and a pool of 6: day 1 grows none (no bird); day 3 grows
#            two or three. Three day-3 runs, each ending the bird's day from another state: Circling (the cut button
#            beside puffball 0: Leaf.PuffballGo, Leaf.Hold cut), Diving (a laden ant on the windward trunk, Leaf.BirdNow,
#            Leaf.PuffballBurst 1 s into the dive), Away (the same dive, the ant grips through the pass, then walks into
#            puffball 0: Leaf.PuffballGo, Leaf.AutoMove). Each time: Leaf.BirdNow afterwards is refused, and the bird
#            does not come back (the Away run waits 40 s, past AwaySeconds). Then the recruits' pass: a puffball on
#            line 1's route (Leaf.PuffballOnLine) that its recruits walk round and never burst. Last, the switch turned
#            off mid-day clears today's puffballs.
#   flies    N3 on: a test swarm 4 m from a puffball (Leaf.FliesNow ant); bursting it scatters the swarm.
#   shots    HighResShot 1920x1080, calm wind, cues off: a puffball from about 2 m (with the prompt), the same from the
#            nest, the burst (0.25 s, 1 s, 2.5 s), the HUD's "gone for the day", recruits passing one on a route, and
#            the nest screen with the Puffballs row.
#   megajam  D:/UnrealProjects/AntTreeGame/Saved/SaveGames/Megajam-day3.sav.orig (written by the megajam-submission
#            package) loads, lists its upgrades (Puffballs at 0) and plays its next day.
# Standalone game from this tree's editor binaries (ROOT, default this tree), save slot N2Test-<mode> (megajam:
# N2Megajam), through the Unreal lock. Output: Saved/Logs/N2Test-<mode>.log, Saved/RefShots/n2/n2-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: n2_puffball_test.sh <bird|flies|shots|ring|megajam> [label]}
LABEL=${2:-t}
SLOT=N2Test-$MODE
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune bird bPuffball True,Leaf.Puffballs 1,Leaf.Pool 6"
CALM="Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400"
case "$MODE" in
bird)
	CMDS="$FRESH,$CALM,Leaf.StartDay 1"
	add 3 "Leaf.Puffballs"
	# Circling: day 3 (pool 6: not the gentle first bird day, two swoops), the cut button beside puffball 0.
	add 5 "Leaf.StartDay 3"
	add 8 "Leaf.Puffballs"
	add 9 "Leaf.BirdInfo"
	add 10 "Leaf.PuffballGo 0 40"
	add 11 "Leaf.Puffballs"
	add 12 "Leaf.Hold cut 0.3"
	add 13 "Leaf.BirdInfo"
	add 14 "Leaf.BirdNow"
	add 15 "Leaf.Puffballs"
	# Diving: a laden ant on the windward trunk, the dive called, the burst 1 s into it (the pass would come at 2.5 s).
	add 20 "Leaf.StartDay 3"
	add 23 "Leaf.WindSpot 30"
	add 24 "Leaf.Carry 0.5"
	add 25 "Leaf.BirdNow"
	add 26 "Leaf.PuffballBurst 1"
	add 30 "Leaf.BirdInfo"
	add 31 "Leaf.BirdNow"
	# Away: the same dive, the ant grips through the pass (it holds and keeps its piece), then walks into puffball 0.
	add 35 "Leaf.StartDay 3"
	add 38 "Leaf.WindSpot 30"
	add 39 "Leaf.Carry 0.5"
	add 40 "Leaf.Hold grip 4"
	add 40.3 "Leaf.BirdNow"
	add 46 "Leaf.BirdInfo"
	# Leaf.PuffballGo turns the follow camera along the bough, so forward input walks into the puffball.
	add 47 "Leaf.PuffballGo 0 40"
	add 48 "Leaf.AutoMove 1"
	add 49.5 "Leaf.AutoMove 0"
	add 50 "Leaf.Puffballs"
	add 51 "Leaf.BirdInfo"
	add 90 "Leaf.BirdInfo"
	# Recruits pass a puffball on their route: they walk round it (display only) and never burst it.
	add 92 "Leaf.StartDay 3"
	add 95 "Leaf.TestLines 2 0.4 climb 7"
	add 96 "Leaf.PuffballOnLine 1 6"
	add 97 "Leaf.PuffballOnLine 2 6"
	add 150 "Leaf.Puffballs"
	add 151 "Leaf.LineInfo"
	# Review round (28 Nov): a ride straight through a puffball on the trail bursts it (the path since the last check is
	# tested); the ant on the bark straight under a puffball's bough gets no prompt and the cut button bursts nothing; a
	# band with no room falls back to the nearest uncut boughs outside it.
	add 155 "Leaf.StartDay 3"
	add 158 "Leaf.TestLines 1 0.4 climb 7"
	add 159 "Leaf.PuffballOnLine 1 10"
	add 160 "Leaf.Hold follow 8"
	add 169 "Leaf.Puffballs"
	add 171 "Leaf.StartDay 3"
	add 174 "Leaf.PuffballGo 0 under"
	add 176 "Leaf.Puffballs"
	add 177 "Leaf.Hold cut 0.3"
	add 178.5 "Leaf.Puffballs"
	add 180 "Leaf.Tune bird PuffballBandHeight 0"
	add 181 "Leaf.Puffballs grow"
	add 182 "Leaf.Tune bird PuffballBandHeight 3000"
	# The switch off mid-day: today's puffballs go at once.
	add 184 "Leaf.Tune bird bPuffball False"
	add 185 "Leaf.Puffballs"
	T=189
	;;
flies)
	CMDS="$FRESH,$CALM,Leaf.Tune flies bFlies True,Leaf.StartDay 3"
	add 4 "Leaf.Puffballs"
	add 5 "Leaf.PuffballGo 0 60"
	add 7 "Leaf.FliesNow ant 400"
	add 9 "Leaf.FliesInfo"
	add 10 "Leaf.PuffballBurst 0"
	add 11 "Leaf.FliesInfo"
	add 12 "Leaf.BirdInfo"
	T=16
	;;
shots)
	CMDS="$FRESH,${PRE:+$PRE,}$CALM,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.StartDay 3"
	add 2 "Leaf.BuildLine 0"
	add 3 "Leaf.Puffballs"
	# The day-start hint (below the bird's first-bird-day hint, which this fresh session also shows).
	shot 4 "hint"
	# From the nest: the camera held 1.5 m over the nest, looking at each puffball.
	add 5 "Leaf.PuffballLook 0 nest"
	shot 7 "nest"
	add 8 "Leaf.PuffballLook 1 nest"
	shot 10 "nest-b"
	# From 2 m, the ant 40 cm before it (the burst prompt shows).
	add 11 "Leaf.PuffballGo 0 40"
	add 12 "Leaf.PuffballLook 0 near 200"
	shot 14 "2m"
	add 15 "Leaf.PuffballGo 1 40"
	add 16 "Leaf.PuffballLook 1 near 200"
	shot 18 "2m-b"
	# The wind map (what holding Tab shows) with the follow camera, the ant 1.2 m before puffball 1: its cream ring.
	add 19 "Leaf.PuffballLook off"
	add 19.5 "Leaf.PuffballGo 1 120"
	add 21 "Leaf.WindMap 1"
	shot 25 "windmap"
	add 25.5 "Leaf.PuffballGo 0 120"
	shot 29 "windmap-b"
	add 30 "Leaf.WindMap 0"
	# The burst (the camera held), and the HUD's "gone for the day".
	add 31 "Leaf.PuffballGo 1 40"
	add 32 "Leaf.PuffballLook 1 near 200"
	add 34 "Leaf.PuffballBurst 1"
	shot 34.25 "burst-0.25s"
	shot 35 "burst-1s"
	shot 36.5 "burst-2.5s"
	shot 38.5 "burst-4.5s"
	add 39 "Leaf.PuffballLook off"
	shot 41 "gone-for-the-day"
	# Recruits pass a puffball on their route (the camera held 2.5 m off it).
	add 43 "Leaf.StartDay 3"
	add 46 "Leaf.TestLines 1 0.4 climb 7"
	add 47 "Leaf.PuffballOnLine 1 12"
	add 49 "Leaf.PuffballLook last near 250"
	for k in 0 1 2 3 4 5; do shot $((51 + k * 2)) "route-$k"; done
	add 63 "Leaf.PuffballLook off"
	# The recap after a burst, then the nest screen with the Puffballs row (unbought, affordable), then a row hidden while
	# selected is not bought (review round).
	add 64 "Leaf.StartDay 3"
	add 67 "Leaf.PuffballBurst 0"
	add 69 "Leaf.Harvest"
	shot 80 "recap"
	add 82 "Leaf.Puffballs 0"
	add 83 "Leaf.Give 200"
	add 84 "Leaf.Hold cut 0.2"
	shot 88 "nest-screen"
	add 89 "Leaf.NestSelect 6"
	add 90 "Leaf.Tune bird bPuffball False"
	add 91 "Leaf.Hold cut 0.2"
	add 92 "Leaf.Upgrades"
	T=95
	;;
ring)
	# The wind map's cream rings (what holding Tab shows), the camera held 2.6 m off each puffball, the ant 1.2 m before it.
	CMDS="$FRESH,$CALM,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.StartDay 3"
	add 2 "Leaf.BuildLine 0"
	add 3 "Leaf.PuffballGo 1 120"
	add 4 "Leaf.WindMap 1"
	add 5 "Leaf.PuffballLook 1 near 260"
	shot 9 "ring"
	add 10 "Leaf.PuffballGo 0 120"
	add 11 "Leaf.PuffballLook 0 near 260"
	shot 15 "ring-b"
	add 16 "Leaf.PuffballBurst 0"
	shot 19 "ring-b-burst"
	T=22
	;;
megajam)
	SLOT=N2Megajam
	cp -p "/d/UnrealProjects/AntTreeGame/Saved/SaveGames/Megajam-day3.sav.orig" "$ROOT/Saved/SaveGames/N2Megajam.sav" || exit 1
	CMDS="Leaf.Delay 3 Leaf.Upgrades,Leaf.Delay 4 Leaf.TreeReport megajam,Leaf.Delay 5 Leaf.AutoPlay 1 3 skip buy quit"
	T=200
	;;
*) echo "unknown mode $MODE"; exit 1 ;;
esac
# EXTRA: more commands run at the start, after the day has started; PRE (shots): before it, e.g.
# PRE="Leaf.Tune bird PuffballDiameterMin 35,Leaf.Tune bird PuffballDiameterMax 45" for a size comparison.
[ -n "${EXTRA:-}" ] && CMDS="$CMDS,$EXTRA"
LOG=N2Test-$MODE.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/n2
MARK=$OUT/.n2-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
# The lock wrapper answers 76 when it reads a slot as stale; wait and try again (a few times).
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-n2-puffball-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended -ResX=1920 -ResY=1080" >"$ROOT/Saved/Logs/N2Test-$MODE.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Puffball|puffball|Bird:|BirdNow|Flies: (the puffball|swarm|.*scatter)|Leaf.Puffball|Recruit [0-9]+ (home|blown)|Colony loaded|Bought|level [0-9]/|AutoPlay|Day [0-9]+ starts|Migrated|Debug:|Nest:|Vignette:|hint|Leaf.NestSelect" | sed 's/^.*LogLeafline: //' | cut -c1-260
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/n2-$LABEL-$name.png"; echo "$OUT/n2-$LABEL-$name.png"
	n=$((n + 1))
done
if [ ${#NAMES[@]} -gt 0 ]; then echo "$n shots (expected ${#NAMES[@]})"; fi

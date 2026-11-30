#!/usr/bin/env bash
# F4 shots: the wind panel's short lines (FDayTuning::bPanelShortLines, bPanelFlyLine; docs/ui-text.md, "Wind panel").
# A fresh colony, day 5 (a bird day and a fly day: one swarm), two test lines, the bird kept circling until Leaf.BirdNow
# (SwoopInterval 9999), calm forced between gusts. In turn: calm on sheltered, exposed and partly exposed bark; in a knot
# with the swarm moved onto trail 1; a gust (warning, gust, easing); a dive at an exposed laden ant (two tries), then the
# bird away.
# worst: day 5 made the first fly day with two swarms (FirstDaySwarms 2), everything at once (gust warning, in a knot,
# the bird, two swarms, the wind map held), shot four ways: short lines (icons), short lines (text HUD), today's lean panel
# (bPanelShortLines False) and the panel before U1 (bLeanWindPanel False); then a dive, then the widest bird line
# ("Bird: gone for the day", the puff shot off and a puffball burst).
# maphint: the wind map's reminder (bPanelMapHint) against its legend, calm and in the worst case, both HUDs, and off.
# Usage: Tools/f4_panel_shots.sh <states|worst|maphint> <720|1080|1440> [label]
# Standalone game from this tree's editor binaries (offscreen, muted), save slot F4Test, through the lock. Output: Saved/Logs/F4Test-<mode>-<label>.log,
# Saved/RefShots/f4/f4-<label>-<name>.png.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: f4_panel_shots.sh <states|worst|maphint> <720|1080|1440> [label]}
RES=${2:-1080}
LABEL=${3:-$RES}
case "$RES" in 720) RX=1280; RY=720 ;; 1440) RX=2560; RY=1440 ;; *) RX=1920; RY=1080 ;; esac
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot ${RX}x${RY}"; NAMES+=("$2"); }
BASE="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune bird SwoopInterval 9999"
case "$MODE" in
states)
	CMDS="$BASE,Leaf.StartDay 5"
	add 2 "Leaf.BuildLine 0"
	add 3 "Leaf.TestLines 2 0.4 any"
	add 7 "Leaf.WindSpot 180"
	add 8.5 "Leaf.BirdInfo"
	add 8.6 "Leaf.FliesInfo"
	shot 9 "calm-sheltered"
	add 10 "Leaf.WindSpot 0"
	shot 12 "exposed"
	add 13 "Leaf.WindSpot 90"
	shot 15 "partly"
	add 16 "Leaf.FliesNow 1"
	add 17 "Leaf.GoKnot"
	shot 19.5 "knot-flies"
	add 20 "Leaf.Gust 1"
	shot 21.5 "gust-warning"
	shot 26 "gust"
	shot 31 "easing"
	add 36 "Leaf.GoKnot windward 120"
	add 36.5 "Leaf.Carry 0.5"
	add 37.5 "Leaf.BirdNow"
	shot 38.7 "diving"
	add 39 "Leaf.BirdInfo"
	# A second try on the windward trunk (Leaf.BirdNow needs a clear way in, which the first spot does not always give;
	# if the first dive happened, this one comes from away and the bird is away again after it).
	add 41 "Leaf.WindSpot 0 2500"
	add 41.5 "Leaf.Carry 0.5"
	add 42.5 "Leaf.BirdNow"
	shot 43.7 "diving-b"
	add 44 "Leaf.BirdInfo"
	add 50 "Leaf.BirdInfo"
	shot 50.5 "away"
	T=53 ;;
worst)
	# Two swarms (day 5 made the first fly day, FirstDaySwarms 2), moved onto three test lines; everything at once.
	CMDS="$BASE,Leaf.Tune flies FirstFlyDay 5,Leaf.Tune flies FirstDaySwarms 2,Leaf.Tune bird bPuffball True,Leaf.Puffballs 1,Leaf.StartDay 5"
	add 2 "Leaf.BuildLine 0"
	add 3 "Leaf.TestLines 3 0.4 any"
	add 14 "Leaf.FliesInfo"
	add 14.1 "Leaf.BirdInfo"
	add 15 "Leaf.GoKnot"
	add 16 "Leaf.WindMap 1"
	add 17 "Leaf.Gust 1"
	shot 18.3 "all"
	add 18.7 "Leaf.HudIcons 0"
	shot 19.1 "all-text"
	add 19.5 "Leaf.HudIcons 1"
	add 19.6 "Leaf.Tune day bPanelShortLines False"
	shot 20 "all-lean"
	add 20.4 "Leaf.Tune day bLeanWindPanel False"
	shot 20.8 "all-preU1"
	add 21.2 "Leaf.Tune day bLeanWindPanel True"
	add 21.3 "Leaf.Tune day bPanelShortLines True"
	shot 23.5 "all-gust"
	add 24 "Leaf.HudIcons 0"
	shot 24.4 "all-gust-text"
	add 24.8 "Leaf.HudIcons 1"
	add 25 "Leaf.Tune day bPanelShortLines False"
	shot 25.4 "all-gust-lean"
	add 25.8 "Leaf.Tune day bLeanWindPanel False"
	shot 26.2 "all-gust-preU1"
	add 26.6 "Leaf.Tune day bLeanWindPanel True"
	add 26.7 "Leaf.Tune day bPanelShortLines True"
	add 30 "Leaf.WindMap 0"
	add 31 "Leaf.GoKnot windward 120"
	add 31.5 "Leaf.Carry 0.5"
	add 32.5 "Leaf.BirdNow"
	shot 33.7 "all-dive"
	add 34 "Leaf.WindSpot 0 2500"
	add 34.3 "Leaf.Carry 0.5"
	add 34.6 "Leaf.BirdNow"
	shot 35.8 "all-dive-b"
	# The widest bird line, only with the puff shot off: a burst sends the bird away for the day (N2).
	add 37 "Leaf.Tune bird bPuffShot False"
	add 37.2 "Leaf.PuffballBurst 0"
	add 38.5 "Leaf.BirdInfo"
	shot 39 "gone"
	add 39.4 "Leaf.HudIcons 0"
	shot 39.8 "gone-text"
	add 40.2 "Leaf.HudIcons 1"
	add 40.3 "Leaf.FliesInfo"
	T=43 ;;
maphint)
	# The wind map's reminder (bPanelMapHint, 30 Nov): calm on the lee side with the map not held (the reminder) and held
	# (the legend); then the worst case, everything at once as in worst (gust warning, in a knot, the bird, two swarms),
	# reminder against legend in both HUDs, and today's panel without the reminder (bPanelMapHint False).
	CMDS="$BASE,Leaf.Tune flies FirstFlyDay 5,Leaf.Tune flies FirstDaySwarms 2,Leaf.StartDay 5"
	add 2 "Leaf.BuildLine 0"
	add 3 "Leaf.TestLines 3 0.4 any"
	add 7 "Leaf.WindSpot 180"
	shot 9 "calm-hint"
	add 9.5 "Leaf.WindMap 1"
	shot 10.5 "calm-map"
	add 11 "Leaf.WindMap 0"
	add 14 "Leaf.FliesInfo"
	add 14.1 "Leaf.BirdInfo"
	add 15 "Leaf.GoKnot"
	add 17 "Leaf.Gust 1"
	shot 18.3 "all-hint"
	add 18.6 "Leaf.WindMap 1"
	shot 19.2 "all-map"
	add 19.5 "Leaf.WindMap 0"
	add 19.6 "Leaf.HudIcons 0"
	shot 20 "all-hint-text"
	add 20.3 "Leaf.WindMap 1"
	shot 20.9 "all-map-text"
	add 21.2 "Leaf.WindMap 0"
	add 21.3 "Leaf.HudIcons 1"
	add 21.4 "Leaf.Tune day bPanelMapHint False"
	shot 21.8 "all-off"
	add 22.1 "Leaf.Tune day bPanelMapHint True"
	add 22.5 "Leaf.FliesInfo"
	T=25 ;;
*) echo "usage: f4_panel_shots.sh <states|worst|maphint> <720|1080|1440> [label]"; exit 1 ;;
esac
[ -n "${EXTRA:-}" ] && CMDS="$CMDS,$EXTRA"
LOG=F4Test-$MODE-$LABEL.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/f4
MARK=$OUT/.f4-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-f4-panel}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=F4Test -unattended -nosound -ResX=$RX -ResY=$RY -windowed" >"$ROOT/Saved/Logs/F4Test-$MODE-$LABEL.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Wind panel|Bird:|Flies:|swarm|Knot|knot|Gust|gust|Day [0-9]+ starts|Line [0-9]+ laid|WindSpot|Tune|HighResShot|Exposure" | sed 's/^.*LogLeafline: //' | cut -c1-300 | head -120
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	mv "$f" "$OUT/f4-$LABEL-$name.png"; echo "$OUT/f4-$LABEL-$name.png"
	n=$((n + 1))
done
echo "$n shots (expected ${#NAMES[@]})"

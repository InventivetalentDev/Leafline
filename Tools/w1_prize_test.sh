#!/usr/bin/env bash
# W1 "the big one is yours to carry" (FCleanCutTuning::bHandCarry) acceptance tests, standalone from this tree's editor
# binaries through the Unreal lock (FOREST_LOCK_DIR / UNREAL_LOCK_SLOTS as set by the caller), each in its own save slot.
# Usage: Tools/w1_prize_test.sh <case> [label]
#   carry    a scout cuts 0.9 past the mark on the low band's windward side (Leaf.RouteWalk exposed) and is walked home by a
#            scripted player gripping at each gust warning (gusts every few seconds: calm 2 to 4 s); the day then runs on, so
#            the line's recruits work
#   nogrip   the same walk without gripping (control: the gusts on the exposed stretches take it)
#   qsend    the same piece sent home with Q in the same gusty air: blown off; the line as today's rule gives
#   grip     no natural gusts: a 0.9 prize on the windward trunk (exposure about 1) through a full gust while gripping, then
#            through another without gripping (control)
#   rideup   the ride case with one full gust that is rising as the ride starts (it holds over the upper part of the descent)
#   knot     a prize (size 1) in the windward knot through a full gust without gripping, then 100 cm beside it (control)
#   bird     day 3, no gusts: a prize on the windward side, the bird dives at it while it grips, then again while it does not
#   ride     a size-1 prize ridden home on its own trail (hold F, no grip), a full gust at the start and after every 4 s of calm
#   under    a piece under the mark (0.4) walked home: no prize, value, line start and text as before
#   off      the carry case with the switch off (Leaf.Tune cut bHandCarry 0)
#   megajam  the MegaJam day-3 save loads and plays a day
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
CASE=${1:?usage: w1_prize_test.sh <carry|nogrip|qsend|grip|knot|bird|ride|rideup|under|off|megajam> [label]}
LABEL=${2:-$CASE}
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.StartDay 1"
# Gusts every few seconds (calm 2 to 4 s), so some land on the exposed stretches of the way home; and none at all.
GUSTY="Leaf.Tune wind CalmMin 2,Leaf.Tune wind CalmMax 4"
CALM="Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400"
SLOT=W1Test-$CASE
case "$CASE" in
	carry) CMDS="$FRESH,Leaf.Delay 2 Leaf.RouteWalk exposed 0.9,Leaf.Delay 9 Leaf.PrizeTest mark,Leaf.Delay 10 Leaf.RouteWalk stop,Leaf.Delay 10.5 $GUSTY,Leaf.Delay 11 Leaf.PrizeTest carry 360"; T=420 ;;
	nogrip) CMDS="$FRESH,Leaf.Delay 2 Leaf.RouteWalk exposed 0.9,Leaf.Delay 10 Leaf.RouteWalk stop,Leaf.Delay 10.5 $GUSTY,Leaf.Delay 11 Leaf.PrizeTest carry nogrip 360"; T=420 ;;
	off)   CMDS="Leaf.Tune cut bHandCarry 0,$FRESH,Leaf.Delay 2 Leaf.RouteWalk exposed 0.9,Leaf.Delay 10 Leaf.RouteWalk stop,Leaf.Delay 11 Leaf.PrizeTest carry gust12 360"; T=420 ;;
	under) CMDS="$FRESH,Leaf.Delay 2 Leaf.RouteWalk exposed 0.4,Leaf.Delay 9 Leaf.PrizeTest mark,Leaf.Delay 10 Leaf.RouteWalk stop,Leaf.Delay 11 Leaf.PrizeTest carry gust12 360"; T=420 ;;
	qsend)
		CMDS="$FRESH,Leaf.Delay 2 Leaf.RouteWalk exposed 0.9,Leaf.Delay 10 Leaf.RouteWalk stop,Leaf.Delay 10.5 $GUSTY,Leaf.Delay 11 Leaf.SendHome"
		T=300 ;;
	grip)  CMDS="$CALM,$FRESH,Leaf.Delay 3 Leaf.FaceWind exposed,Leaf.Delay 4 Leaf.PrizeTest give 0.9,Leaf.Delay 5 Leaf.Hold grip 15,Leaf.Delay 5.5 Leaf.Gust 1,Leaf.Delay 22 Leaf.FaceWind exposed,Leaf.Delay 23 Leaf.Gust 1"; T=40 ;;
	rideup) CMDS="$FRESH,Leaf.Delay 2 Leaf.RouteWalk exposed 1.0,Leaf.Delay 10 Leaf.RouteWalk stop,Leaf.Delay 10.5 Leaf.Gust 1,Leaf.Delay 13.5 Leaf.PrizeTest ride 200"; T=240 ;;
	knot)  CMDS="$FRESH,Leaf.Delay 3 Leaf.GoKnot windward,Leaf.Delay 4 Leaf.PrizeTest give 1,Leaf.Delay 5 Leaf.Gust 1,Leaf.Delay 22 Leaf.GoKnot where,Leaf.Delay 23 Leaf.GoKnot last 100,Leaf.Delay 24 Leaf.PrizeTest give 1,Leaf.Delay 25 Leaf.Gust 1"; T=45 ;;
	bird)  CMDS="$CALM,Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.StartDay 3,Leaf.Delay 3 Leaf.FaceWind exposed,Leaf.Delay 4 Leaf.PrizeTest give 1,Leaf.Delay 5 Leaf.Hold grip 30,Leaf.Delay 6 Leaf.BirdNow,Leaf.Delay 40 Leaf.BirdInfo,Leaf.Delay 41 Leaf.PrizeTest give 1,Leaf.Delay 42 Leaf.BirdNow,Leaf.Delay 75 Leaf.BirdInfo"; T=85 ;;
	ride)  CMDS="$FRESH,Leaf.Delay 2 Leaf.RouteWalk exposed 1.0,Leaf.Delay 10 Leaf.RouteWalk stop,Leaf.Delay 11 Leaf.PrizeTest ride gustnow gust4 200"; T=240 ;;
	megajam)
		SLOT=W1Megajam
		mkdir -p "$ROOT/Saved/SaveGames"
		cp -p "/d/UnrealProjects/AntTreeGame/Saved/SaveGames/Megajam-day3.sav.orig" "$ROOT/Saved/SaveGames/W1Megajam.sav" || exit 1
		CMDS="Leaf.Delay 3 Leaf.Upgrades,Leaf.Delay 4 Leaf.TreeReport megajam,Leaf.Delay 5 Leaf.AutoPlay 1 3 skip buy quit"; T=200 ;;
	*) echo "unknown case $CASE"; exit 1 ;;
esac
[ -n "${PRE:-}" ] && CMDS="$PRE,$CMDS"
LOG=W1Test-$LABEL.log
(MSYS_NO_PATHCONV=1 "$HERE/Scripts/unreal-lock.sh" "${HOLDER:-w1-$CASE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
	"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended" >/dev/null 2>&1)
F=$ROOT/Saved/Logs/$LOG
echo "log: $F"
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "PrizeTest|prize|Prize|Line [0-9]+ laid|capped|blown off|knocked off|rode out the gust|grips|lets go|home with|riding trail|ride over|Route risk line|RouteWalk|Leaf.GoKnot|Bird: (dive|.*target|.*grip)|HUD on: (cut-label|prompt|prize)|Colony loaded|Migrated|AutoPlay|all workers home|recruit\) from leaf|Error|Warning" \
	| sed 's/^.*LogLeafline: //' | cut -c1-260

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
#   prompts  bPrizeCarryPrompts' screenshots (calm air, gusts on demand): the prize's prompt with its own trail in reach
#            (icon and text HUD), "Grip!" in two gusts on the windward trunk (not gripping: each takes the piece), the
#            prompt with no trail in reach (Leaf.Tune day RideReach 0 for one shot: a walking carrier's own walk is always in
#            reach), none on the lee side or on amber bark (Leaf.WindSpot AMBERDEG, 100),
#            a piece under the mark (its prompt, then no "Grip!" in a gust on red bark), and a prize riding home.
#            PRE="Leaf.Tune cut bPrizeCarryPrompts 0" for the switch off.
#   promptknot a prize 100 cm beside the windward knot in a gust: the knot hint (danger) and "Grip!" (danger, first) are
#            both due; "Grip!" shows (then the knot hint, which waits for the next worker's banner as any hint does)
#   promptbanner "Grip!" through a worker's banner: worker 2's shift starts at 5 s (a piece delivered at the nest), it gets
#            a prize on the windward trunk and a gust warning 0.7 s into the banner; shots of the banner, then of "Grip!"
#            with the banner not drawn
#            Shots: Saved/RefShots/w1p-<label>-<n>-<what>.png
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
CASE=${1:?usage: w1_prize_test.sh <carry|nogrip|qsend|grip|knot|bird|ride|rideup|under|off|megajam|prompts|promptknot|promptbanner> [label]}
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
	prompts)
		SHOTS=(trail-icons trail-text grip-gust1 grip-gust2 noride lee-nogrip amber-nogrip under-prompt under-nogrip riding)
		CMDS="$CALM,$FRESH,Leaf.Delay 2 Leaf.RouteWalk exposed 0.9,Leaf.Delay 9 Leaf.PrizeTest mark,Leaf.Delay 10 Leaf.RouteWalk stop"
		CMDS="$CMDS,Leaf.Delay 11.5 HighResShot 1,Leaf.Delay 12 Leaf.HudIcons 0,Leaf.Delay 12.6 HighResShot 1,Leaf.Delay 13.2 Leaf.HudIcons 1"
		CMDS="$CMDS,Leaf.Delay 14 Leaf.FaceWind exposed,Leaf.Delay 15 Leaf.PrizeTest give 0.9,Leaf.Delay 17 Leaf.Gust 1,Leaf.Delay 18.5 HighResShot 1"
		CMDS="$CMDS,Leaf.Delay 30 Leaf.FaceWind exposed,Leaf.Delay 31 Leaf.PrizeTest give 0.9,Leaf.Delay 32 Leaf.Gust 1,Leaf.Delay 33.5 HighResShot 1"
		CMDS="$CMDS,Leaf.Delay 45 Leaf.FaceWind sheltered,Leaf.Delay 46 Leaf.PrizeTest give 0.9,Leaf.Delay 46.3 Leaf.Tune day RideReach 0,Leaf.Delay 47 HighResShot 1,Leaf.Delay 47.3 Leaf.Tune day RideReach 60"
		CMDS="$CMDS,Leaf.Delay 48 Leaf.Gust 1,Leaf.Delay 49.5 HighResShot 1"
		CMDS="$CMDS,Leaf.Delay 60 Leaf.WindSpot ${AMBERDEG:-100},Leaf.Delay 61 Leaf.PrizeTest give 0.9,Leaf.Delay 62 Leaf.Gust 1,Leaf.Delay 63.5 HighResShot 1"
		CMDS="$CMDS,Leaf.Delay 75 Leaf.FaceWind exposed,Leaf.Delay 76 Leaf.PrizeTest give 0.4,Leaf.Delay 76.8 HighResShot 1,Leaf.Delay 77 Leaf.Gust 1,Leaf.Delay 78.5 HighResShot 1"
		CMDS="$CMDS,Leaf.Delay 85 Leaf.FaceWind exposed,Leaf.Delay 86 Leaf.PrizeTest give 0.9,Leaf.Delay 87 Leaf.Hold follow 3,Leaf.Delay 88.2 HighResShot 1"
		T=96 ;;
	promptbanner)
		# A piece given at the nest is delivered at once and the next shift starts that frame, so its 2.5 s banner
		# ("Worker 2 of 3 sets out") starts at 5 s: the new worker goes to the windward trunk with a prize and a gust
		# warning starts 0.7 s into the banner.
		SHOTS=(banner-before banner-grip)
		CMDS="$CALM,$FRESH,Leaf.Delay 5 Leaf.PrizeTest give 0.4,Leaf.Delay 5.3 Leaf.FaceWind exposed,Leaf.Delay 5.5 Leaf.PrizeTest give 0.9"
		CMDS="$CMDS,Leaf.Delay 5.6 HighResShot 1,Leaf.Delay 5.7 Leaf.Gust 1,Leaf.Delay 6.6 HighResShot 1"
		T=20 ;;
	promptknot)
		SHOTS=(knot-grip)
		CMDS="$CALM,$FRESH,Leaf.Delay 3 Leaf.GoKnot windward,Leaf.Delay 4 Leaf.GoKnot last 100,Leaf.Delay 5 Leaf.PrizeTest give 0.9,Leaf.Delay 6 Leaf.Gust 1,Leaf.Delay 7.5 HighResShot 1"
		T=20 ;;
	megajam)
		SLOT=W1Megajam
		mkdir -p "$ROOT/Saved/SaveGames"
		cp -p "/d/UnrealProjects/AntTreeGame/Saved/SaveGames/Megajam-day3.sav.orig" "$ROOT/Saved/SaveGames/W1Megajam.sav" || exit 1
		CMDS="Leaf.Delay 3 Leaf.Upgrades,Leaf.Delay 4 Leaf.TreeReport megajam,Leaf.Delay 5 Leaf.AutoPlay 1 3 skip buy quit"; T=200 ;;
	*) echo "unknown case $CASE"; exit 1 ;;
esac
[ -n "${PRE:-}" ] && CMDS="$PRE,$CMDS"
LOG=W1Test-$LABEL.log
mkdir -p "$ROOT/Saved/RefShots"
(MSYS_NO_PATHCONV=1 "$HERE/Scripts/unreal-lock.sh" "${HOLDER:-w1-$CASE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
	"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended" >/dev/null 2>&1)
F=$ROOT/Saved/Logs/$LOG
echo "log: $F"
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "PrizeTest|prize|Prize|Line [0-9]+ laid|capped|blown off|knocked off|rode out the gust|grips|lets go|home with|riding trail|ride over|Route risk line|RouteWalk|Leaf.GoKnot|Bird: (dive|.*target|.*grip)|HUD (on|off): (cut-label|prompt|prize|grip-prize|tint|banner)|Shift [0-9] of|Grip prompt|Queue: |Knot hint|FaceWind|WindSpot|Colony loaded|Migrated|AutoPlay|all workers home|recruit\) from leaf|Error|Warning" \
	| sed 's/^.*LogLeafline: //' | cut -c1-260
if [ -n "${SHOTS+x}" ]; then
	n=0
	# This run's own shots, as its log names them (another run from this checkout writes to the same folder).
	for f in $(grep -a "High resolution screenshot saved as" "$F" | sed 's/^.*saved as //' | tr -d '\r'); do
		name=${SHOTS[$n]:-extra$n}
		n=$((n + 1))
		cp "$f" "$ROOT/Saved/RefShots/w1p-$LABEL-$n-$name.png"; echo "$ROOT/Saved/RefShots/w1p-$LABEL-$n-$name.png"
	done
	echo "$n shots (expected ${#SHOTS[@]})"
fi

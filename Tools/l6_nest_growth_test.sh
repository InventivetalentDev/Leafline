#!/usr/bin/env bash
# L6 "The colony grows" (FNestGrowthTuning, Leaf.NestGrowth): shots of the nest mound at milestones 0..3 and of the nest
# screen's fungus chamber at three fill levels. Git Bash; one game run through the lock wrapper.
#   Tools/l6_nest_growth_test.sh mound [label]            the mound at milestones 0, 1, 2, 3 (approach and above views)
#   Tools/l6_nest_growth_test.sh screen [label]           the nest screen at three fill levels (RES=1280x720 for 720p)
#   Tools/l6_nest_growth_test.sh off [label]              the same mound and screen views with the switch off
#   Tools/l6_nest_growth_test.sh heaps [label]            the extra spoil mounds at milestones 1, 2: trunk 5 m up, above, arrival
# Env: ROOT (checkout), HOLDER (lock holder name), RES (WxH, default 1920x1080), FOREST_LOCK_DIR / UNREAL_LOCK_SLOTS.
# Shots land in Saved/RefShots/l6/ and their paths are printed.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
LOCK=${LOCK:-$HERE/Scripts/unreal-lock.sh}
MODE=${1:?usage: l6_nest_growth_test.sh <mound|screen|off|heaps> [label]}
LABEL=${2:-t}
RES=${RES:-1920x1080}
RX=${RES%x*}
RY=${RES#*x}
SLOT=L6Test-$MODE
CMDS=""
NAMES=()
add() { CMDS="$CMDS${CMDS:+,}Leaf.Delay $1 $2"; }
shot() { add "$1" "HighResShot $RES"; NAMES+=("$2"); }
FRESH="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1"
CALM="Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune wind StreakCount 0,Leaf.Cues 0"
ON="Leaf.NestGrowth 1"
[ "$MODE" = off ] && ON="Leaf.NestGrowth 0"
# Two views of the mound: an ant's approach from the trunk side, and high over the trunk side.
views() { # t name
	add "$1" "Leaf.NestGrowth look approach"
	shot "$(awk "BEGIN{print $1+1.5}")" "$2-approach"
	add "$(awk "BEGIN{print $1+2}")" "Leaf.NestGrowth look above"
	shot "$(awk "BEGIN{print $1+3.5}")" "$2-above"
}
# The nest screen: harvest, then confirm the recap.
to_nest() { # t [hud]: hud toggles ShowHUD back on (the mound views hide it)
	add "$1" "Leaf.NestGrowth look off"
	[ "${2:-}" = hud ] && add "$1" "ShowHUD"
	add "$(awk "BEGIN{print $1+0.5}")" "Leaf.Harvest"
	add "$(awk "BEGIN{print $1+12}")" "Leaf.Hold cut 0.2"
}
case "$MODE" in
heaps)
	# The extra spoil mounds at milestones 1 and 2: from the trunk 5 m up looking down, from the follow camera of an ant
	# arriving from the trunk, and the above view.
	CMDS="$FRESH,$CALM,Leaf.StartDay 1,$ON"
	add 2 "Leaf.BuildLine 0"
	add 2 "ShowHUD"
	for m in 1 2; do
		t=$(( (m - 1) * 14 + 3 ))
		if [ $m = 1 ]; then add $t "Leaf.Give 30"; add $t "Leaf.Tune nest BroodOverride 1"; else add $t "Leaf.Give 170"; add $t "Leaf.Tune nest BroodOverride 3"; fi
		add "$(awk "BEGIN{print $t+0.3}")" "Leaf.NestGrowth refresh"
		add "$(awk "BEGIN{print $t+0.5}")" "Leaf.NestGrowth look trunk"
		shot "$(awk "BEGIN{print $t+2}")" "m$m-trunk5m"
		add "$(awk "BEGIN{print $t+2.5}")" "Leaf.NestGrowth look above"
		shot "$(awk "BEGIN{print $t+4}")" "m$m-above"
		add "$(awk "BEGIN{print $t+4.5}")" "Leaf.NestGrowth look arrive"
		shot "$(awk "BEGIN{print $t+8}")" "m$m-arrive"
		add "$(awk "BEGIN{print $t+9}")" "Leaf.NestGrowth check"
	done
	T=34
	;;
mound|off)
	CMDS="$FRESH,$CALM,Leaf.StartDay 1,$ON"
	add 2 "Leaf.BuildLine 0"
	add 2 "ShowHUD"
	add 2.5 "Leaf.Milestones"
	add 3 "Leaf.NestGrowth refresh"
	views 3 m0
	# Milestone 1 (20) and Brood 1 (Leaf.Buy works only between days, so the idle ants follow BroodOverride here).
	add 8 "Leaf.Give 30"
	add 8.2 "Leaf.Tune nest BroodOverride 1"
	add 8.5 "Leaf.NestGrowth refresh"
	views 9 m1
	# Milestone 2 (190) and Brood 3.
	add 14 "Leaf.Give 170"
	add 14.2 "Leaf.Tune nest BroodOverride 3"
	add 14.6 "Leaf.NestGrowth refresh"
	views 15 m2
	# Milestone 3 (335) and Brood 6 (the top level).
	add 20 "Leaf.Give 1100"
	add 20.2 "Leaf.Tune nest BroodOverride 6"
	add 20.8 "Leaf.NestGrowth refresh"
	views 21 m3
	add 26 "Leaf.NestGrowth check"
	add 26.5 "Leaf.Upgrades"
	T=29
	if [ "$MODE" = off ]; then
		to_nest 27 hud
		# Milestone 3 reached during the day: the end card comes first.
		add 42 "Leaf.Hold cut 0.2"
		shot 46 "screen"
		T=49
	fi
	;;
screen)
	# Fill: 10 of 20 toward milestone 1 (50 %); 105, half way from 20 to 190; 320, 90 % of the way from 190 to 335; 340, all
	# three reached (full, three small chambers).
	CMDS="$FRESH,$CALM,Leaf.StartDay 1,$ON"
	add 2 "Leaf.BuildLine 0"
	add 3 "Leaf.Give 10"
	to_nest 4
	shot 18 "fill-50-m0"
	add 19 "Leaf.Give 95"
	shot 21 "fill-50-m1"
	add 22 "Leaf.Give 215"
	shot 24 "fill-90-m2"
	add 25 "Leaf.Give 20"
	shot 27 "full-m3"
	add 28 "Leaf.NestGrowth 0"
	shot 30 "off"
	T=32
	;;
*)
	echo "unknown mode $MODE"; exit 2
	;;
esac
LOG=L6Test-$MODE.log
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
OUT=$ROOT/Saved/RefShots/l6
MARK=$OUT/.l6-marker
mkdir -p "$OUT" "$SHOTDIR" "$ROOT/Saved/Logs" "$ROOT/Saved/SaveGames" && touch "$MARK"
for try in 1 2 3 4 5; do
	(MSYS_NO_PATHCONV=1 "$LOCK" "${HOLDER:-l6-$MODE}" -- timeout $((T + 150)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" \
		"$CMDS,Leaf.QuitAfter $T" "-LeafSlot=$SLOT -unattended -ResX=$RX -ResY=$RY" >"$ROOT/Saved/Logs/L6Test-$MODE.lock.log" 2>&1)
	rc=$?
	[ $rc -ne 76 ] && break
	echo "lock read as stale; retrying in 30 s"; sleep 30
done
F=$ROOT/Saved/Logs/$LOG
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
grep -a "LogLeafline" "$F" | grep -a -E "Nest growth|Nest screen|Leaf.NestGrowth|Leaf.Milestones|Bought|level [0-9]/|Day [0-9]+ starts|Recap" | sed 's/^.*LogLeafline: //' | cut -c1-320
n=0
for f in $(find "$SHOTDIR" -maxdepth 1 \( -name 'HighresScreenshot*.png' -o -name 'ScreenShot*.png' \) -newer "$MARK" | sort); do
	name=${NAMES[$n]:-extra$n}
	cp "$f" "$OUT/l6-$LABEL-$RY-$name.png"; echo "$OUT/l6-$LABEL-$RY-$name.png"
	n=$((n + 1))
done
echo "$n shots (expected ${#NAMES[@]})"

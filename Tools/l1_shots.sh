#!/usr/bin/env bash
# L1 (treetop and shadows) shots: the old giant (seed 675856, a fresh colony's first tree), wind calm, no bird, no HUD,
# at morning, noon and evening sun (Leaf.Tune look SunTimeOverride 0 / 0.5 / 1), from fixed cameras:
#   nestup (the nest, looking up the trunk), floor (40 m up the trunk, looking steeply down at the floor and grove),
#   40up (40 m up, looking up into the crown), topdown (the trunk tip, looking down over the crown), topacross (the tip,
#   looking level across the crown top), reveal (Leaf.Shot reveal at 6 s: the whole tree from outside).
# Usage: Tools/l1_shots.sh <label> ["<tune commands, ';' separated>"] [views] [suns]
#   e.g. Tools/l1_shots.sh before ""   or   Tools/l1_shots.sh grove "Leaf.Tune look bGroveShadows True"
# Output: Saved/RefShots/l1-<label>-<view>-<m|n|e>.png. Runs through the Unreal lock (FOREST_LOCK_DIR as set).
set -u
LABEL=${1:?usage: l1_shots.sh <label> [tune] [views] [suns]}
TUNE=${2:-}
VIEWS=${3:-"nestup floor 40up topdown topacross reveal"}
SUNS=${4:-"0 0.5 1"}
HERE=$(cd "$(dirname "$0")/.." && pwd)
PLAN=$(mktemp -p "${TMPDIR:-/tmp}" l1plan.XXXX)
{
	echo "0|Leaf.Tune wind CalmMin 400"
	echo "0|Leaf.Tune wind CalmMax 400"
	echo "0|Leaf.Tune wind StreakCount 0"
	echo "0|Leaf.Cues 0"
	echo "0|Leaf.Bird 0"
	echo "0|Leaf.BuildLine 0"
	IFS=';' read -ra TS <<< "$TUNE"
	for c in "${TS[@]}"; do c=$(echo "$c" | sed 's/^ *//;s/ *$//'); [ -n "$c" ] && echo "0|$c"; done
	t=3
	echo "$t|Leaf.Cinematic 1"
	for s in $SUNS; do
		case $s in 0) tag=m;; 0.5) tag=n;; 1) tag=e;; *) tag=$s;; esac
		echo "$t|Leaf.Tune look SunTimeOverride $s"; t=$((t + 8))
		for v in $VIEWS; do
			case $v in
				nestup)    echo "$t|Leaf.Goto -420 1900 10 -77 50";;
				40out)     echo "$t|Leaf.Goto -800 -800 4000 225 -12";;
				40up)      echo "$t|Leaf.Goto -800 -800 4000 45 45";;
				topdown)   echo "$t|Leaf.Goto 0 0 40000 30 -35";;
				topacross) echo "$t|Leaf.Goto 0 0 40000 210 2";;
				floor)     echo "$t|Leaf.Goto -800 -800 4000 200 -70";;
				reveal)    echo "$t|Leaf.Goto -420 1900 10 -77 10"; t=$((t + 3)); echo "$t|Leaf.Shot reveal 8";;
			esac
			t=$((t + 6)); echo "$t|SHOT $v-$tag"; t=$((t + 1))
			[ "$v" = reveal ] && t=$((t + 4))
		done
	done
	echo "$t|Leaf.LightInfo"
	echo "$((t + 1))|Leaf.QuitAfter 1"
} > "$PLAN"
cp "$PLAN" "$HERE/Saved/RefShots/l1-$LABEL.plan.txt" 2>/dev/null
SHOTCMD="HighResShot 1920x1080" "$HERE/Tools/floorfar_shots.sh" "l1-$LABEL" "$PLAN"
rm -f "$PLAN"

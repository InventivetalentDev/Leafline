#!/usr/bin/env bash
# Combined checks with every look item on (29 Nov, before the content freeze): frame time with all on against all off,
# one set of shots with all on, and scripted knot walks with all on. One standalone run per mode, base seed 1112, a fresh
# colony on day 2, through the Unreal lock (slot 3 by default: LOCKDIR / LOCKSLOTS). The editor binaries of this checkout.
# Usage: Tools/combined_checks.sh <perf|shots|knots> [label]
#   perf   on the three trees (Leaf.Move between them): the nest (Leaf.NestFoot 0), mid-trunk (Leaf.Teleport 0 0.45, looking up)
#          and the crown (Leaf.Teleport 0 0.97, looking down); at each spot off, on, off, on, a CsvProfile capture of SECS (6) s
#          each, the switches set before every capture and the ant placed again after (the crown top regrows the tree).
#          Prints median frame ms and mean GPU ms per capture and the median of the two reps per spot and case.
#   shots  all on: ground, mid-trunk, crown, nest and close views for clashes (nest growth with the worn paths, the crown top
#          under grove shadows), noon and evening, 1920x1080, on the three trees.
#   knots  all on: Leaf.KnotWalk over knots 2 (trunk), 5 (side of a limb) and 4 (under a limb) of tree 1, every path, speed and
#          load (54 walks). CASE=off: the same with every item off. DENTS=1: knot dents on as well (Leaf.KnotDents 1, without
#          force: the log says whether M_TreeBark5 let them in).
# The switches: ON / OFF below (the off list is the owner's off list, as typed in the console).
# Output: Saved/RefShots/combined-<mode>-<label>/ (shots, csv copies, summary.txt), log Saved/Logs/Combined-<mode>-<label>.log.
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
ROOT=$(cygpath -m "${ROOT:-$HERE}")
WINROOT=$(cygpath -w "$ROOT")
MODE=${1:?usage: combined_checks.sh <perf|shots|knots> [label]}
LABEL=${2:-run}
SECS=${SECS:-6}
ON="Leaf.Tune look bGroveShadows True,Leaf.Tune look bLeafMaterial2 True,Leaf.CrownTop 1,Leaf.NestGrowth 1,Leaf.FloorL4 1,Leaf.Tune move bJunctionSteer True,Leaf.AntShadow 1"
OFF="Leaf.Tune look bGroveShadows False,Leaf.Tune look bLeafMaterial2 False,Leaf.CrownTop 0,Leaf.NestGrowth 0,Leaf.FloorL4 0,Leaf.Tune move bJunctionSteer False,Leaf.AntShadow 0"
OUT=$ROOT/Saved/RefShots/combined-$MODE-$LABEL
SHOTDIR=$ROOT/Saved/Screenshots/WindowsEditor
CSVDIR=$ROOT/Saved/Profiling/CSV
LOG=Combined-$MODE-$LABEL.log
mkdir -p "$OUT" "$SHOTDIR" "$CSVDIR"
: > "$OUT/names.txt"
CMDS="Leaf.Tune day BaseSeed 1112,Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.StartDay 2"
CMDS="$CMDS,Leaf.Tune wind CalmMin 400,Leaf.Tune wind CalmMax 400,Leaf.Tune wind StreakCount 0,Leaf.Cues 0,Leaf.Bird 0,Leaf.BuildLine 0"
NAMES=()
add() { local IFS=','; for c in $2; do CMDS="$CMDS,Leaf.Delay $1 $c"; done; }
shot() { add "$1" "HighResShot ${SHOTRES:-1920x1080}"; NAMES+=("$2"); }
place() {   # place <t> <spot>
	case $2 in
		nest)   add "$1" "Leaf.NestFoot 0";;
		ground) add "$1" "Leaf.NestFoot 180 1400 8";;
		mid)    add "$1" "Leaf.Teleport 0 0.45"; add "$1.3" "Leaf.Aim up 20";;
		crown)  add "$1" "Leaf.Teleport 0 0.97"; add "$1.3" "Leaf.Aim down 30";;
		top)    add "$1" "Leaf.Goto 0 0 40000 30 -35";;
		nestlook) add "$1" "Leaf.NestGrowth look approach";;
		nestabove) add "$1" "Leaf.NestGrowth look above";;
		nestoff) add "$1" "Leaf.NestGrowth look off";;
	esac
}
nexttree() {   # nexttree <t>: returns the new t in T
	add "$1" "Leaf.Move"; add $(($1 + 4)) "Leaf.Confirm"; T=$(($1 + 9))
}
case "$MODE" in
	perf)
		CMDS="$CMDS,t.MaxFPS 0,r.VSync 0,Leaf.Tune look SunTimeOverride 0,Leaf.Cinematic 1"
		t=4
		for tree in 1 2 3; do   # PERFTREE=n: only that tree in this run (the command line is limited to 8191 characters)
			[ $tree -gt 1 ] && { nexttree $t; t=$T; }
			[ -n "${PERFTREE:-}" ] && [ $tree != "$PERFTREE" ] && continue
			for spot in nest mid crown; do
				for rep in 1 2; do
					for cs in off on; do
						if [ $cs = on ]; then add $t "$ON"; else add $t "$OFF"; fi
						t=$((t + 4)); place $t $spot; t=$((t + 3))
						add $t "CsvProfile START"; t=$((t + SECS)); add $t "CsvProfile STOP"; t=$((t + 1))
						echo "t$tree $spot $cs $rep" >> "$OUT/names.txt"
					done
				done
			done
		done
		;;
	shots)
		CMDS="$CMDS,$ON,Leaf.Cinematic 1"
		t=4
		for tree in 1 2 3; do
			[ $tree -gt 1 ] && { add $t "Leaf.NestGrowth look off"; nexttree $((t + 1)); t=$T; }
			add $t "Leaf.TestLines 2 0.4 climb 7"; t=$((t + 3))
			for sun in noon evening; do
				add $t "Leaf.Tune look SunTimeOverride $([ $sun = noon ] && echo 0.5 || echo 1.0)"; t=$((t + 2))
				for spot in ground mid crown top nest nestlook nestabove; do
					place $t $spot; shot $((t + 3)) "t$tree-$sun-$spot"; t=$((t + 5))
					[ "${spot#nest}" != "$spot" ] && [ $spot != nest ] && { place $t nestoff; t=$((t + 1)); }
				done
			done
		done
		;;
	clash)
		# Pairs for clashes, noon, HUD build line on (the view's Leaf.Goto): the nest grown to the last stage (Leaf.Give 3000)
		# with all on, without the worn paths and shrubs, without the nest growth; the crown spot and the top with the crown
		# top on and off; the top in the evening with grove shadows on and off. On each of the three trees.
		CMDS="$CMDS,$ON,Leaf.BuildLine 1,Leaf.Tune look SunTimeOverride 0.5,Leaf.Give 3000"
		t=4
		for tree in 1 2 3; do
			[ $tree -gt 1 ] && { nexttree $t; t=$T; }
			add $t "Leaf.NestGrowth refresh"; t=$((t + 2))
			for v in all nopaths nogrowth; do
				case $v in nopaths) add $t "Leaf.FloorL4 0";; nogrowth) add $t "Leaf.FloorL4 1"; add $t "Leaf.NestGrowth 0";; esac
				t=$((t + 3))
				for spot in nest nestlook nestabove; do
					place $t $spot; shot $((t + 3)) "t$tree-$v-$spot"; t=$((t + 5))
					[ $spot != nest ] && { place $t nestoff; t=$((t + 1)); }
				done
			done
			add $t "Leaf.NestGrowth 1"; t=$((t + 2))
			for ct in 1 0; do
				add $t "Leaf.CrownTop $ct"; t=$((t + 4))
				for spot in crown top; do place $t $spot; shot $((t + 3)) "t$tree-crowntop$ct-$spot"; t=$((t + 5)); done
			done
			add $t "Leaf.CrownTop 1"; add $t "Leaf.Tune look SunTimeOverride 1.0"; t=$((t + 4))
			for g in True False; do
				add $t "Leaf.Tune look bGroveShadows $g"; place $((t + 1)) top; shot $((t + 4)) "t$tree-evening-grove$g-top"; t=$((t + 6))
			done
			add $t "Leaf.Tune look bGroveShadows True"; add $t "Leaf.Tune look SunTimeOverride 0.5"; t=$((t + 1))
		done
		;;
	knots)
		if [ "${CASE:-on}" = off ]; then CMDS="$CMDS,$OFF"; else CMDS="$CMDS,$ON"; fi
		[ "${DENTS:-0}" = 1 ] && CMDS="$CMDS,Leaf.KnotDents 1"
		t=6
		for k in 2 5 4; do add $t "Leaf.KnotWalk $k all all both"; t=$((t + ${KNOTGAP:-330})); done
		;;
	*) echo "unknown mode $MODE"; exit 1 ;;
esac
T=$((t + 3))
echo "$CMDS" | tr ',' '\n' > "$OUT/plan.txt"
# cmd.exe refuses a command line over 8191 characters ("The command line is too long."); exec <file> does nothing here.
[ ${#CMDS} -gt 7700 ] && { echo "the command line is ${#CMDS} characters, too long for cmd: fewer steps per run (PERFTREE)"; exit 1; }
MARK=$OUT/.marker
touch "$MARK"
sleep 1
[ "$MODE" = perf ] && (timeout $((T + 200)) nvidia-smi --query-gpu=timestamp,utilization.gpu,memory.used --format=csv,noheader -l 5 > "$OUT/gpu.txt" 2>/dev/null &)
(MSYS_NO_PATHCONV=1 FOREST_LOCK_DIR=${LOCKDIR:-D:/UnrealProjects/wt/locks/unreal-3} UNREAL_LOCK_SLOTS=${LOCKSLOTS:-1} "$HERE/Scripts/unreal-lock.sh" "${HOLDER:-combined-$MODE}" -- \
	timeout $((T + 200)) cmd.exe /c "$WINROOT\\Scripts\\RunGame.bat" "$LOG" "$CMDS,Leaf.QuitAfter $T" "-LeafSlot=Combined-$MODE -unattended ${EXTRA:-}" > "$OUT/lock.log" 2>&1)
F=$ROOT/Saved/Logs/$LOG
cp "$F" "$OUT/" 2>/dev/null
grep -a -E "Fatal|Assertion failed|Unhandled Exception" "$F" | head -5
case "$MODE" in
	shots|clash)
		i=0
		for f in $(find "$SHOTDIR" -maxdepth 1 -name '*.png' -newer "$MARK" | sort); do
			[ $i -ge ${#NAMES[@]} ] && break
			cp "$f" "$OUT/${NAMES[$i]}.png"; i=$((i + 1))
		done
		echo "$i of ${#NAMES[@]} shots in $OUT"
		;;
	knots)
		grep -a "LogLeafline" "$F" | grep -a -E "KnotWalk|KnotDents|Knot dents" | sed 's/^.*LogLeafline: //' | tee "$OUT/summary.txt"
		;;
	perf)
		mapfile -t CSVS < <(find "$CSVDIR" -name '*.csv' -newer "$MARK" | sort)
		mapfile -t NM < "$OUT/names.txt"
		echo "${#CSVS[@]} captures of ${#NM[@]} (label $LABEL)" | tee "$OUT/summary.txt"
		: > "$OUT/rows.tsv"
		for i in "${!NM[@]}"; do
			f=${CSVS[$i]:-}
			[ -z "$f" ] && break
			cp "$f" "$OUT/$(echo "${NM[$i]}" | tr ' ' '-').csv"
			awk -F, -v name="${NM[$i]}" 'NR==1{for(k=1;k<=NF;k++){if($k=="FrameTime")ft=k; if($k=="GPUTime")gt=k}; next}
				{ if ($ft+0 <= 0) exit; t += $ft/1000; if (t < 1) next; n++; a[n]=$ft+0; if (gt) g += $gt }
				END { asort(a); m = n%2 ? a[(n+1)/2] : (a[n/2]+a[n/2+1])/2; printf "%s\t%.2f\t%.2f\t%d\n", name, m, gt ? g/n : -1, n }' "$f" >> "$OUT/rows.tsv"
		done
		awk -F'\t' '{printf "%-18s frame %6.2f ms (%4.0f fps)  GPU %6.2f ms  %d frames\n", $1, $2, 1000/$2, $3, $4}' "$OUT/rows.tsv" | tee -a "$OUT/summary.txt"
		echo "-- median of the two reps; on minus off:" | tee -a "$OUT/summary.txt"
		awk -F'\t' '{split($1,k," "); key=k[1]" "k[2]; v[key" "k[3]] = v[key" "k[3]] " " $2; g[key" "k[3]] = g[key" "k[3]] " " $3; keys[key]=1}
			function med(s,  a, n) { n = split(s, a, " "); asort(a); return n%2 ? a[(n+1)/2] : (a[n/2]+a[n/2+1])/2 }
			END { for (key in keys) { off = med(v[key" off"]); on = med(v[key" on"]); goff = med(g[key" off"]); gon = med(g[key" on"]);
				printf "%-10s off %6.2f ms  on %6.2f ms  diff %+5.2f ms   GPU off %6.2f on %6.2f diff %+5.2f\n", key, off, on, on-off, goff, gon, gon-goff } }' "$OUT/rows.tsv" | sort | tee -a "$OUT/summary.txt"
		awk -F', ' '{gsub(/ %/,"",$2); s+=$2; n++} END {if (n) printf "-- GPU use over the run: mean %.0f%% (%d samples)\n", s/n, n}' "$OUT/gpu.txt" | tee -a "$OUT/summary.txt"
		;;
esac
rm -f "$MARK"

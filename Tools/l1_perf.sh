#!/usr/bin/env bash
# L1 grove shadow cost: CSV profiler captures with Leaf.Tune look bGroveShadows off and on, alternated (off, on, off, on)
# at each spot so machine load drifts hit both alike, at the nest, 40 m up the trunk and the top, in morning and evening sun.
# Usage: Tools/l1_perf.sh <label> [extra game args, e.g. -noraytracing] ["<tune commands, ';' separated>"]
#   TUNE_ON: the commands that make the "on" case (default: Leaf.Tune look bGroveShadows True); TUNE_OFF likewise.
#   SECS: seconds per capture (default 6). SPOTS / SUNS: subsets (default "nest 40 top" / "0 1").
# Prints one line per capture (spot, sun, case, rep: median frame ms, GPU ms) and the medians per spot, sun and case.
# Output: Saved/RefShots/l1perf-<label>/ (csv copies, summary.txt). Runs through the Unreal lock, 1280x720 window.
set -u
LABEL=${1:?usage: l1_perf.sh <label> [extra args] [tune]}
EXTRA=${2:-}
TUNE=${3:-}
SECS=${SECS:-6}
SPOTS=${SPOTS:-"nest 40 top"}
SUNS=${SUNS:-"0 1"}
TUNE_ON=${TUNE_ON:-"Leaf.Tune look bGroveShadows True"}
TUNE_OFF=${TUNE_OFF:-"Leaf.Tune look bGroveShadows False"}
HERE=$(cd "$(dirname "$0")/.." && pwd)
OUT=$HERE/Saved/RefShots/l1perf-$LABEL
CSVDIR=$HERE/Saved/Profiling/CSV
mkdir -p "$OUT" "$CSVDIR"
PLAN=$(mktemp -p "${TMPDIR:-/tmp}" l1perf.XXXX)
emit() { IFS=';' read -ra CS <<< "$2"; for c in "${CS[@]}"; do c=$(echo "$c" | sed 's/^ *//;s/ *$//'); [ -n "$c" ] && echo "$1|$c"; done; }
NAMES=()
{
	echo "0|t.MaxFPS 0"
	echo "0|r.VSync 0"
	echo "0|Leaf.Tune wind CalmMin 400"
	echo "0|Leaf.Tune wind CalmMax 400"
	echo "0|Leaf.Tune wind StreakCount 0"
	echo "0|Leaf.Cues 0"
	echo "0|Leaf.Bird 0"
	echo "0|Leaf.BuildLine 0"
	emit 0 "$TUNE"
	t=3
	echo "$t|Leaf.Cinematic 1"
	for s in $SUNS; do
		echo "$t|Leaf.Tune look SunTimeOverride $s"; t=$((t + 6))
		for p in $SPOTS; do
			case $p in
				nest) echo "$t|Leaf.Goto -420 1900 10 -77 10";;
				40)   echo "$t|Leaf.Goto -800 -800 4000 45 20";;
				top)  echo "$t|Leaf.Goto 0 0 40000 30 -35";;
			esac
			t=$((t + 4))
			for rep in 1 2; do
				for cs in off on; do
					if [ $cs = on ]; then emit $t "$TUNE_ON"; else emit $t "$TUNE_OFF"; fi
					t=$((t + 2)); echo "$t|CsvProfile START"; t=$((t + SECS)); echo "$t|CsvProfile STOP"; t=$((t + 1))
					echo "$p $s $cs $rep" >> "$OUT/names.txt.tmp"
				done
			done
		done
	done
	echo "$t|Leaf.QuitAfter 1"
} > "$PLAN"
mv "$OUT/names.txt.tmp" "$OUT/names.txt"
cp "$PLAN" "$OUT/plan.txt"
LAST=$(tail -1 "$PLAN" | cut -d'|' -f1)
MARK=$(mktemp -p "${TMPDIR:-/tmp}" l1perfm.XXXX)
sleep 1
# The machine's load while it runs: other Unreal processes and the GPU's use every 5 s.
(tasklist //FI "IMAGENAME eq UnrealEditor.exe" //FO CSV //NH > "$OUT/load-before.txt" 2>&1; tasklist //FI "IMAGENAME eq AntTreeGame.exe" //FO CSV //NH >> "$OUT/load-before.txt" 2>&1) || true
(timeout $((LAST + 120)) nvidia-smi --query-gpu=timestamp,utilization.gpu,memory.used --format=csv,noheader -l 5 > "$OUT/gpu.txt" 2>/dev/null &)
SHOTCMD="HighResShot 1" "$HERE/Tools/floorfar_shots.sh" "l1perf-$LABEL" "$PLAN" "$EXTRA" > /dev/null 2>&1
mapfile -t CSVS < <(find "$CSVDIR" -name '*.csv' -newer "$MARK" | sort)
mapfile -t NM < "$OUT/names.txt"
echo "${#CSVS[@]} captures of ${#NM[@]} (label $LABEL, extra '$EXTRA')" | tee "$OUT/summary.txt"
: > "$OUT/rows.tsv"
for i in "${!NM[@]}"; do
	f=${CSVS[$i]:-}
	[ -z "$f" ] && break
	cp "$f" "$OUT/$(echo "${NM[$i]}" | tr ' ' '-').csv"
	# median frame ms and mean GPU ms after the first second
	awk -F, -v name="${NM[$i]}" 'NR==1{for(k=1;k<=NF;k++){if($k=="FrameTime")ft=k; if($k=="GPUTime")gt=k}; next}
		{ if ($ft+0 <= 0) exit; t += $ft/1000; if (t < 1) next; n++; a[n]=$ft+0; if (gt) g += $gt }
		END { asort(a); m = n%2 ? a[(n+1)/2] : (a[n/2]+a[n/2+1])/2; printf "%s\t%.2f\t%.2f\t%d\n", name, m, gt ? g/n : -1, n }' "$f" >> "$OUT/rows.tsv"
done
rm -f "$MARK" "$PLAN"
awk -F'\t' '{printf "%-16s frame %6.2f ms (%4.0f fps)  GPU %6.2f ms  %d frames\n", $1, $2, 1000/$2, $3, $4}' "$OUT/rows.tsv" | tee -a "$OUT/summary.txt"
echo "-- median of the two reps; on minus off:" | tee -a "$OUT/summary.txt"
awk -F'\t' '{split($1,k," "); key=k[1]" "k[2]; v[key" "k[3]] = v[key" "k[3]] " " $2; g[key" "k[3]] = g[key" "k[3]] " " $3; keys[key]=1}
	function med(s,  a, n) { n = split(s, a, " "); asort(a); return n%2 ? a[(n+1)/2] : (a[n/2]+a[n/2+1])/2 }
	END { for (key in keys) { off = med(v[key" off"]); on = med(v[key" on"]); goff = med(g[key" off"]); gon = med(g[key" on"]);
		printf "%-8s off %6.2f ms  on %6.2f ms  diff %+5.2f ms   GPU off %6.2f on %6.2f diff %+5.2f\n", key, off, on, on-off, goff, gon, gon-goff } }' "$OUT/rows.tsv" | sort | tee -a "$OUT/summary.txt"
grep -c . "$OUT/load-before.txt" > /dev/null && { echo "-- Unreal processes at start:"; cut -d, -f1,2,5 "$OUT/load-before.txt"; } | tee -a "$OUT/summary.txt"
awk -F', ' '{gsub(/ %/,"",$2); s+=$2; n++} END {if (n) printf "-- GPU use over the run: mean %.0f%% (%d samples)\n", s/n, n}' "$OUT/gpu.txt" | tee -a "$OUT/summary.txt"

#!/usr/bin/env bash
# Multi-seed auto20: one unattended twenty-day run is noise (a gust that lands on a different day moves the haul by
# hundreds), so a build is measured on several base seeds and judged by the mean and the range. Each run is
# Tools/tree_test.sh <scenario> with SEED=<n> (a fresh colony on that base seed; 1112 is the shipped default and
# reproduces the plain run). Runs go through the Unreal lock, JOBS at a time; the editor of ROOT must be closed.
#
# Usage:
#   Tools/auto20_seeds.sh <label> [auto20] [auto20hold] [auto20safe]   run the scenarios (default auto20) on every seed, then summarise
#   Tools/auto20_seeds.sh summary <label>                   summarise the logs already in Saved/RefShots/seeds/<label>/
#   Tools/auto20_seeds.sh compare <labelA> <labelB>         paired comparison by seed (B minus A), from two summaries
# auto20safe is auto20 with AutoPlay's safecut (the largest piece the cut arc calls safe each day): the quieter measure.
# Environment:
#   ROOT     the checkout whose binaries and content run (default this one; a worktree or D:/UnrealProjects/AntTreeGame)
#   SEEDS    base seeds (default "1112 1 2 3 4 5")
#   JOBS     runs at a time (default 2, the lock's slots)
#   HOLD, HOLDGRIP, PRE   passed to tree_test.sh (auto20hold's hold, a gripping scout, commands run first)
#   HOLDER   the name on the lock (default seeds-<label>)
#   CFLOOR   no new run starts while C: has less than this many GB free (default 8)
# Output (in this checkout): Saved/RefShots/seeds/<label>/summary.md (per seed: haul days 1-8, 1-15, 1-20, end card,
# milestone days, rescues, Fatal lines, recruit pieces lost to the wind; per day: haul and wind losses), runs.tsv and
# days.tsv (the same numbers for compare), the logs (<scenario>-s<seed>.log) and tree_test.sh's output (.out).
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
OUTBASE=$HERE/Saved/RefShots/seeds

usage() { sed -n '2,21p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }

# parse <scenario> <seed> <log>: one "R" line (run totals) and one "D" line per day, tab-separated.
parse() {
	local scen=$1 seed=$2 log=$3 fatal
	fatal=$(grep -a -c -E "Fatal|Assertion failed|Unhandled Exception" "$log")
	tr -d '\r' < "$log" | grep -a "LogLeafline: " | sed 's/^.*LogLeafline: //' | awk -v scen="$scen" -v seed="$seed" -v fatal="$fatal" -F'\t' '
	# Events before Leaf.AutoPlay (the slot left by an earlier run, the reset) are ignored; day 1 starts before it.
	/^Day [0-9]+ starts:/ { cur = $0; sub(/^Day /, "", cur); sub(/ .*/, "", cur); cur += 0; next }
	/^Leaf\.AutoPlay: / { on = 1; next }
	!on { next }
	/ blown off \(force / { cause = "wind"; next }
	/ knocked off by the bird / { cause = "bird"; next }
	/^Recruit [0-9]+ blown off while .*\(piece lost\)/ { if (cause == "bird") birdr[cur]++; else windr[cur]++; next }
	/^Worker [0-9]+ blown off / { if (cause == "bird") birdw[cur]++; else windw[cur]++; next }
	/^Recruit [0-9]+ rescued / { resc[cur]++; next }
	/^Day [0-9]+: all workers home \(hauled / {
		d = $0; sub(/^Day /, "", d); sub(/:.*/, "", d); d += 0
		h = $0; sub(/.*\(hauled /, "", h); sub(/,.*/, "", h); haul[d] = h + 0; seen[d] = 1
		n = $0; sub(/.*recruits /, "", n); home[d] = n + 0
		l = $0; sub(/.* pieces home and /, "", l); lost[d] = l + 0
		next
	}
	/^Colony milestone [0-9]+ reached/ { m = $0; sub(/^Colony milestone /, "", m); m += 0; if (!(m in ms)) ms[m] = cur; next }
	/^Colony moves to tree [0-9]+/ { t = $0; sub(/^Colony moves to tree /, "", t); t += 0; mv[t] = cur + 1; next }
	/^Bird: day [0-9]+ summary:/ { s = $0; sub(/.*summary: /, "", s); swoops += s + 0; k = $0; sub(/.*swoops, /, "", k); knocks += k + 0; next }
	/^AutoPlay: day [0-9]+ safe cut / { v = $0; sub(/^AutoPlay: day [0-9]+ safe cut /, "", v); safe[cur] = v + 0; nsafe++; ssafe += v + 0; next }
	/^AutoPlay: end card after [0-9]+ days/ { e = $0; sub(/^AutoPlay: end card after /, "", e); endcard = e + 0; next }
	/^AutoPlay: day [0-9]+ ended normally/ { ended++; next }
	/^AutoPlay: day [0-9]+ has not ended/ { stuck++; next }
	/^AutoPlay: done, / { done = 1; next }
	END {
		for (d = 1; d <= 20; d++) {
			if (d <= 8) h8 += haul[d]; if (d <= 15) h15 += haul[d]; h20 += haul[d]
			wr += windr[d]; br += birdr[d]; ww += windw[d]; rs += resc[d]
			if (windr[d] >= 5 && windr[d] > home[d]) { wipe++; wdays = wdays (wdays == "" ? "" : " ") d }
			printf "D\t%s\t%s\t%d\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%s\n", scen, seed, d, (d in seen) ? sprintf("%.1f", haul[d]) : "-", windr[d], birdr[d], windw[d], resc[d], home[d], lost[d], (d in safe) ? sprintf("%.2f", safe[d]) : "-"
		}
		printf "R\t%s\t%s\t%.1f\t%.1f\t%.1f\t%s\t%s\t%s\t%s\t%s\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\t%d\t%s\n", scen, seed, h8, h15, h20,
			endcard ? endcard : "-", (1 in ms) ? ms[1] : "-", (2 in ms) ? ms[2] : "-", (3 in ms) ? ms[3] : "-", (2 in mv) ? mv[2] : "-", (3 in mv) ? mv[3] : "-",
			rs, fatal, wr, ww, br, swoops, knocks, ended + 0, wipe + 0, wdays == "" ? "-" : wdays, done + 0, nsafe ? sprintf("%.2f", ssafe / nsafe) : "-"
	}'
}

# summarise <label>: runs.tsv, days.tsv and summary.md from the logs in the label's folder.
summarise() {
	local label=$1 out=$OUTBASE/$1 f scen seed
	[ -d "$out" ] || { echo "no folder $out"; exit 1; }
	: > "$out/runs.tsv"; : > "$out/days.tsv"
	for f in $(ls "$out"/auto20-s*.log 2>/dev/null | sort -V) $(ls "$out"/auto20hold-s*.log 2>/dev/null | sort -V) $(ls "$out"/auto20safe-s*.log 2>/dev/null | sort -V); do
		scen=$(basename "$f" .log); seed=${scen##*-s}; scen=${scen%-s*}
		parse "$scen" "$seed" "$f" | awk -v runs="$out/runs.tsv" -v days="$out/days.tsv" '
			{ t = substr($0, 1, 1); line = substr($0, 3); if (t == "R") print line >> runs; else if (t == "D") print line >> days }'
	done
	[ -s "$out/runs.tsv" ] || { echo "no logs in $out"; exit 1; }
	{
		echo "# Multi-seed $label"
		echo
		[ -f "$out/build.txt" ] && { cat "$out/build.txt"; echo; }
		awk -F'\t' '
		FNR == NR { if (!($1 in S)) { S[$1] = 1; order[++ns] = $1 } r[$1, ++n[$1]] = $0; next }
		{ dh[$1, $2, $3] = $4; dw[$1, $2, $3] = $5; db[$1, $2, $3] = $6; ds[$1, $2, $3] = $11 }
		function stat(v, k,   i, a, s, lo, hi) {
			s = 0; lo = ""; hi = ""
			for (i = 1; i <= k; i++) { a = v[i] + 0; s += a; if (lo == "" || a < lo) lo = a; if (hi == "" || a > hi) hi = a }
			return sprintf("%.1f|%.1f..%.1f", s / k, lo, hi)
		}
		END {
			for (o = 1; o <= ns; o++) {
				sc = order[o]; k = n[sc]
				printf "## %s (%d seeds)\n\n", sc, k
				print "| seed | days 1-8 | days 1-15 | days 1-20 | end card after | milestones 1/2/3 on day | moves to tree 2/3 on day | rescues | Fatal lines | recruit pieces lost to wind | scouts blown off | wipe-out days | bird swoops / knocked off | days ended |"
				print "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|"
				delete A8; delete A15; delete A20; delete AE; delete AW
				for (i = 1; i <= k; i++) {
					split(r[sc, i], f, "\t")
					seeds[i] = f[2]; A8[i] = f[3]; A15[i] = f[4]; A20[i] = f[5]; AE[i] = f[6]; AW[i] = f[14]
					printf "| %s | %s | %s | %s | %s | %s/%s/%s | %s/%s | %s | %s | %s | %s | %s (%s) | %s / %s | %s%s |\n", f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10], f[11],
						f[12], f[13], f[14], f[15], f[20], f[21], f[17], f[18], f[19], f[22] ? "" : ", not done"
				}
				split(stat(A8, k), s8, "|"); split(stat(A15, k), s15, "|"); split(stat(A20, k), s20, "|"); split(stat(AW, k), sw, "|")
				ec = 1; for (i = 1; i <= k; i++) if (AE[i] == "-") ec = 0
				if (ec) split(stat(AE, k), se, "|"); else { se[1] = "-"; se[2] = "-" }
				printf "| **mean** | **%s** | **%s** | **%s** | %s | | | | | %s | | | | |\n", s8[1], s15[1], s20[1], se[1], sw[1]
				printf "| range | %s | %s | %s | %s | | | | | %s | | | | |\n\n", s8[2], s15[2], s20[2], se[2], sw[2]
				printf "Per day: haul, recruit pieces lost to the wind in brackets%s%s.\n\n", sc ~ /hold/ ? ", knocked off by the bird after b" : "", sc ~ /safe/ ? ", then the safe cut size of the day" : ""
				printf "| day |"; for (i = 1; i <= k; i++) printf " seed %s |", seeds[i]; printf " mean haul |\n|---|"; for (i = 1; i <= k; i++) printf "---|"; print "---|"
				for (d = 1; d <= 20; d++) {
					printf "| %d |", d; sum = 0
					for (i = 1; i <= k; i++) {
						h = dh[sc, seeds[i], d]; sum += h
						sz = ds[sc, seeds[i], d]
						printf " %s (%d%s)%s |", h, dw[sc, seeds[i], d], (db[sc, seeds[i], d] > 0) ? ", b" db[sc, seeds[i], d] : "", (sz != "" && sz != "-") ? " cut " sz : ""
					}
					printf " %.1f |\n", sum / k
				}
				print ""
			}
		}' "$out/runs.tsv" "$out/days.tsv"
		echo "Wipe-out day: recruits lost at least 5 pieces to the wind and more than they brought home. Milestone and move days are colony days (a move happens the morning after the milestone). Haul is each day's \"all workers home\" figure; the sums use the rounded daily values."
	} > "$out/summary.md"
	echo "$out/summary.md"
}

# compare <labelA> <labelB>: per scenario and seed, B minus A for days 1-8, 1-15 and 1-20, and the end card.
compare() {
	local a=$OUTBASE/$1/runs.tsv b=$OUTBASE/$2/runs.tsv
	[ -s "$a" ] && [ -s "$b" ] || { echo "run summary for both labels first"; exit 1; }
	awk -F'\t' -v A="$1" -v B="$2" '
	FNR == NR { a[$1, $2] = $0; next }
	(($1, $2) in a) { if (!($1 in S)) { S[$1] = 1; order[++ns] = $1 } p[$1, ++n[$1]] = a[$1, $2] "\t" $0 }
	END {
		for (o = 1; o <= ns; o++) {
			sc = order[o]; k = n[sc]
			printf "## %s: %s minus %s (%d seeds)\n\n", sc, B, A, k
			print "| seed | days 1-8 A / B / diff | days 1-15 A / B / diff | days 1-20 A / B / diff | end card A / B | rescues A / B | Fatal A / B |"
			print "|---|---|---|---|---|---|---|"
			for (c = 3; c <= 5; c++) { sa[c] = 0; sb[c] = 0; sq[c] = 0; up[c] = 0; lo[c] = ""; hi[c] = ""; dlo[c] = ""; dhi[c] = "" }
			for (i = 1; i <= k; i++) {
				m = split(p[sc, i], f, "\t") / 2
				printf "| %s |", f[2]
				for (c = 3; c <= 5; c++) {
					x = f[c] + 0; y = f[c + m] + 0; sa[c] += x; sb[c] += y; sq[c] += (y - x) * (y - x); if (y > x) up[c]++
					if (lo[c] == "" || x < lo[c]) lo[c] = x; if (hi[c] == "" || x > hi[c]) hi[c] = x
					if (dlo[c] == "" || y - x < dlo[c]) dlo[c] = y - x; if (dhi[c] == "" || y - x > dhi[c]) dhi[c] = y - x
					printf " %.1f / %.1f / %+.1f |", x, y, y - x
				}
				printf " %s / %s | %s / %s | %s / %s |\n", f[6], f[6 + m], f[12], f[12 + m], f[13], f[13 + m]
			}
			printf "| **mean** |"; for (c = 3; c <= 5; c++) printf " %.1f / %.1f / **%+.1f** (%+.1f%%) |", sa[c] / k, sb[c] / k, (sb[c] - sa[c]) / k, sa[c] ? 100 * (sb[c] - sa[c]) / sa[c] : 0; print " | | |"
			printf "| A range | "; for (c = 3; c <= 5; c++) printf "%.1f..%.1f | ", lo[c], hi[c]; print " | | |"
			printf "| diff range | "; for (c = 3; c <= 5; c++) printf "%+.1f..%+.1f | ", dlo[c], dhi[c]; print " | | |"
			printf "| diff sd, se, mean/se, seeds up | "
			for (c = 3; c <= 5; c++) {
				md = (sb[c] - sa[c]) / k; sd = k > 1 ? sqrt((sq[c] - k * md * md) / (k - 1)) : 0; se = sd / sqrt(k)
				printf "%.1f, %.1f, %s, %d of %d | ", sd, se, (se > 0) ? sprintf("%+.1f", md / se) : "-", up[c], k
			}
			print " | | |"
			print ""
		}
	}' "$a" "$b"
}

case "${1:-}" in
	""|-h|--help) usage ;;
	summary) [ -n "${2:-}" ] || usage; summarise "$2"; exit 0 ;;
	compare) [ -n "${3:-}" ] || usage; compare "$2" "$3"; exit 0 ;;
esac

LABEL=$1; shift
[[ $LABEL =~ ^[A-Za-z0-9._-]+$ ]] || { echo "label: letters, digits, . _ - only"; exit 1; }
SCENS=${*:-auto20}
for s in $SCENS; do case $s in auto20|auto20hold|auto20safe) ;; *) echo "scenario $s: only auto20, auto20hold and auto20safe"; exit 1 ;; esac; done
ROOT=$(cygpath -m "${ROOT:-$HERE}")
SEEDS=${SEEDS:-1112 1 2 3 4 5}
JOBS=${JOBS:-2}
OUT=$OUTBASE/$LABEL
mkdir -p "$OUT"
{
	echo "Build: \`$ROOT\` at $(git -C "$ROOT" log -1 --format='%h (%cd) %s' --date=format:'%d %b %H:%M' 2>/dev/null), run $(date '+%d %b %H:%M')."
	echo "Seeds: $SEEDS. Scenarios: $SCENS${HOLD:+, HOLD=$HOLD}${HOLDGRIP:+, $HOLDGRIP}${PRE:+, PRE=$PRE}."
} > "$OUT/build.txt"
echo "multi-seed $LABEL: $SCENS on seeds $SEEDS, ROOT=$ROOT, $JOBS at a time -> $OUT"

# one <scenario> <seed>: a run, then its log into the label's folder.
one() {
	local scen=$1 seed=$2 log t0
	log=$ROOT/Saved/Logs/TreeTest-$scen-s$seed.log
	rm -f "$log"
	t0=$(date +%s)
	SEED=$seed ROOT=$ROOT HOLDER=${HOLDER:-seeds-$LABEL}-$scen-s$seed "$HERE/Tools/tree_test.sh" "$scen" > "$OUT/$scen-s$seed.out" 2>&1
	if [ -f "$log" ]; then cp -p "$log" "$OUT/$scen-s$seed.log"; else echo "$scen seed $seed: no log ($log)"; fi
	echo "$scen seed $seed done in $(( $(date +%s) - t0 )) s: $(grep -a -E 'AutoPlay: (done|end card)' "$OUT/$scen-s$seed.out" | tr '\n' ' ' | cut -c1-160)"
}

running=0
for scen in $SCENS; do
	for seed in $SEEDS; do
		[[ $seed =~ ^[0-9]+$ ]] || { echo "seed $seed is not a number"; exit 1; }
		# The overseer's floor: stop starting runs when C: has under CFLOOR GB free (default 8; main may set less when every
		# build and run folder of ROOT is on D:).
		free=$(df -k /c | awk 'NR == 2 { print int($4 / 1048576) }')
		if [ "$free" -lt "${CFLOOR:-8}" ]; then echo "C: has ${free} GB free (under ${CFLOOR:-8}): not starting more runs"; break 2; fi
		if [ "$running" -ge "$JOBS" ]; then wait -n; running=$((running - 1)); fi
		one "$scen" "$seed" &
		running=$((running + 1))
		sleep 5   # the two runs' starts stay apart in the lock's log
	done
done
wait
summarise "$LABEL"

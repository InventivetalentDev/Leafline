#!/usr/bin/env bash
# Multi-seed auto20: one unattended twenty-day run is noise (a gust that lands on a different day moves the haul by
# hundreds), so a build is measured on several base seeds and judged by the mean and the range. Each run is
# Tools/tree_test.sh <scenario> with SEED=<n> (a fresh colony on that base seed; 1112 is the shipped default and
# reproduces the plain run). Runs go through the Unreal lock, JOBS at a time; the editor of ROOT must be closed.
#
# Usage:
#   Tools/auto20_seeds.sh <label> [scenario...]   run the scenarios (default auto20) on every seed, then summarise
#   Tools/auto20_seeds.sh summary <label>         summarise the logs already in Saved/RefShots/seeds/<label>/
#   Tools/auto20_seeds.sh compare <labelA> <labelB>   paired comparison by seed (B minus A), from two summaries
# Scenarios: any auto20* scenario of tree_test.sh: auto20safe (the economy measure: every day the largest piece the cut
# arc calls safe), auto20 (random sizes: the stress run, its haul split by how the arc labels each day's size),
# auto20hold (the bird), and whatever is added there later.
# Environment:
#   ROOT     the checkout whose binaries and content run (default this one; a worktree or D:/UnrealProjects/AntTreeGame)
#   SEEDS    base seeds (default "1112 1 2 3 4 5")
#   JOBS     runs at a time (default 2, the lock's slots)
#   HOLD, HOLDGRIP, PRE   passed to tree_test.sh (auto20hold's hold, a gripping scout, commands run first)
#   HOLDER   the name on the lock (default seeds-<label>)
#   CFLOOR   no new run starts while C: has less than this many GB free (default 8)
# Output (in this checkout): Saved/RefShots/seeds/<label>/summary.md (per seed: haul days 1-8, 1-15, 1-20, end card,
# milestone days, rescues, Fatal lines, wind losses, haul by the arc's label; per day: haul, wind losses, the arc's
# ratio), runs.tsv and days.tsv (the same numbers for compare), the logs (<scenario>-s<seed>.log) and tree_test.sh's
# output (.out).
set -u
HERE=$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")
OUTBASE=$HERE/Saved/RefShots/seeds

usage() { sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }

# The scenarios present in a label's folder, in a fixed order: auto20safe, auto20, auto20hold, then the rest by name.
scenarios_in() {
	ls "$1" 2>/dev/null | sed -n 's/^\(auto20[a-z0-9]*\)-s[0-9][0-9]*\.log$/\1/p' | sort -u |
		awk '{ k = $0 == "auto20safe" ? 1 : ($0 == "auto20" ? 2 : ($0 == "auto20hold" ? 3 : 4)); print k "\t" $0 }' | sort -k1,1n -k2 | cut -f2
}

# parse <scenario> <seed> <log>: one "R" line (run totals) and one "D" line per day, tab-separated.
# The cut arc's label of a day: from AutoPlay's own line ("AutoPlay: day N cut size S, arc R (label)") when the build
# logs it; for older logs from the HUD's formula, R = peak force x (1 + (D / 40)^2) / Grip with D = 30 + 70 x size cm,
# the peak force 0.22 x (1, 1.2, 1.4 on trees 1 to 3) x (1 + 0.06 x (day on the tree - 1)) and Grip 1, 1.25, 1.5, 1.8,
# 2.15, 2.55, 3 by level (the tuning of 26c67cc to 35201ea); where that peak differs from the logged one (rounded to
# 0.01) the logged one is used and the summary says so.
parse() {
	local scen=$1 seed=$2 log=$3 fatal
	fatal=$(grep -a -c -E "Fatal|Assertion failed|Unhandled Exception" "$log")
	tr -d '\r' < "$log" | grep -a "LogLeafline: " | sed 's/^.*LogLeafline: //' | awk -v scen="$scen" -v seed="$seed" -v fatal="$fatal" -F'\t' '
	BEGIN { gm[1] = 1; gm[2] = 1.2; gm[3] = 1.4; split("1 1.25 1.5 1.8 2.15 2.55 3", gmul, " ") }
	# Events before Leaf.AutoPlay (the slot left by an earlier run, the reset) are ignored; day 1 starts before it.
	/^Day [0-9]+ starts:/ {
		cur = $0; sub(/^Day /, "", cur); sub(/ .*/, "", cur); cur += 0
		t = $0; sub(/^Day [0-9]+ starts: tree /, "", t); tr[cur] = t + 0
		k = $0; if (sub(/.*, day /, "", k)) dt[cur] = k + 0
		next
	}
	/^Wind for day [0-9]+: .*peak force / { w = $0; sub(/^Wind for day /, "", w); pd = w + 0; sub(/.*peak force /, "", w); pkl[pd] = w + 0; next }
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
	/^AutoPlay: bought Grip level [0-9]+/ { g = $0; sub(/^AutoPlay: bought Grip level /, "", g); gl = g + 0; next }
	/^Leaf\.TestLines: [0-9]+ of [0-9]+ lines laid \(size / { if (!(cur in sz)) { z = $0; sub(/.*\(size /, "", z); sz[cur] = z + 0; glv[cur] = gl } next }
	/^AutoPlay: day [0-9]+ cut size [0-9.]+, arc / { a = $0; sub(/^AutoPlay: day /, "", a); ad = a + 0; sub(/.*, arc /, "", a); arcg[ad] = a + 0; next }
	/^AutoPlay: day [0-9]+ safe cut / { v = $0; sub(/^AutoPlay: day [0-9]+ safe cut /, "", v); safe[cur] = v + 0; nsafe++; ssafe += v + 0; rk = $0; if (sub(/.*\(risk /, "", rk)) riskl[cur] = rk + 0; next }
	/^AutoPlay: end card after [0-9]+ days/ { e = $0; sub(/^AutoPlay: end card after /, "", e); endcard = e + 0; next }
	/^AutoPlay: day [0-9]+ ended normally/ { ended++; next }
	/^AutoPlay: day [0-9]+ has not ended/ { stuck++; next }
	/^AutoPlay: done, / { done = 1; next }
	END {
		ngame = 0; nform = 0; mism = 0
		for (d = 1; d <= 20; d++) {
			if (d <= 8) h8 += haul[d]; if (d <= 15) h15 += haul[d]; h20 += haul[d]
			wr += windr[d]; br += birdr[d]; ww += windw[d]; rs += resc[d]
			if (windr[d] >= 5 && windr[d] > home[d]) { wipe++; wdays = wdays (wdays == "" ? "" : " ") d }
			# The cut arc: its ratio and label for the day.
			R = -1; labf = ""
			if (d in arcg) { R = arcg[d]; ngame++ }
			# A safe cut is under the amber edge by construction (the game compared the exact ratio; the logged risk has two
			# decimals), unless even the smallest cut was not.
			else if ((d in safe) && (d in riskl)) { R = riskl[d]; if (safe[d] > 0.081) labf = "S"; ngame++ }
			else if (d in sz && (tr[d] in gm) && (d in dt)) {
				pk = 0.22 * gm[tr[d]] * (1 + 0.06 * (dt[d] - 1))
				if ((d in pkl) && (pk - pkl[d] > 0.0051 || pkl[d] - pk > 0.0051)) { pk = pkl[d]; mism++ }
				D = 30 + 70 * sz[d]
				R = pk * (1 + (D / 40) ^ 2) / gmul[glv[d] + 1]
				nform++
			}
			lab = labf != "" ? labf : (R < 0 ? "-" : (R >= 1 ? "B" : (R >= 0.6 ? "R" : "S")))
			if (lab != "-") { nl[lab]++; hl[lab] += haul[d]; wl[lab] += windr[d] }
			printf "D\t%s\t%s\t%d\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%s\t%s\t%s\n", scen, seed, d, (d in seen) ? sprintf("%.1f", haul[d]) : "-", windr[d], birdr[d], windw[d], resc[d], home[d], lost[d], (d in safe) ? sprintf("%.2f", safe[d]) : "-", R < 0 ? "-" : sprintf("%.3f", R), lab
		}
		src = ngame && !nform ? "game" : (nform && !ngame ? "formula" : (ngame ? "game and formula" : "-"))
		if (mism) src = src ", logged peak on " mism " days"
		printf "R\t%s\t%s\t%.1f\t%.1f\t%.1f\t%s\t%s\t%s\t%s\t%s\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\t%d\t%s\t%d\t%d\t%d\t%.1f\t%.1f\t%.1f\t%d\t%s\n", scen, seed, h8, h15, h20,
			endcard ? endcard : "-", (1 in ms) ? ms[1] : "-", (2 in ms) ? ms[2] : "-", (3 in ms) ? ms[3] : "-", (2 in mv) ? mv[2] : "-", (3 in mv) ? mv[3] : "-",
			rs, fatal, wr, ww, br, swoops, knocks, ended + 0, wipe + 0, wdays == "" ? "-" : wdays, done + 0, nsafe ? sprintf("%.2f", ssafe / nsafe) : "-",
			nl["S"], nl["R"], nl["B"], hl["S"], hl["R"], hl["B"], wl["B"], src
	}'
}
# runs.tsv columns: 1 scenario, 2 seed, 3-5 haul days 1-8 / 1-15 / 1-20, 6 end card, 7-9 milestone days, 10-11 move days,
# 12 rescues, 13 Fatal lines, 14 recruit pieces lost to wind, 15 scouts blown off, 16 recruit pieces knocked off by the
# bird, 17-18 bird swoops / knock-offs, 19 days ended, 20-21 wipe-out days (count, list), 22 done, 23 mean safe cut,
# 24-26 days the arc labels safe / risky / too big, 27-29 haul on those days, 30 recruit pieces lost to wind on too-big
# days, 31 where the labels came from. days.tsv: scenario, seed, day, haul, recruit wind losses, bird, scouts blown off,
# rescues, pieces home, pieces lost, safe cut, arc ratio, label (S safe, R risky, B too big).

# summarise <label>: runs.tsv, days.tsv and summary.md from the logs in the label's folder.
summarise() {
	local label=$1 out=$OUTBASE/$1 f scen seed
	[ -d "$out" ] || { echo "no folder $out"; exit 1; }
	: > "$out/runs.tsv"; : > "$out/days.tsv"
	for scen in $(scenarios_in "$out"); do
		for f in $(ls "$out"/$scen-s*.log 2>/dev/null | sort -V); do
			seed=$(basename "$f" .log); seed=${seed##*-s}
			parse "$scen" "$seed" "$f" | awk -v runs="$out/runs.tsv" -v days="$out/days.tsv" '
				{ t = substr($0, 1, 1); line = substr($0, 3); if (t == "R") print line >> runs; else if (t == "D") print line >> days }'
		done
	done
	[ -s "$out/runs.tsv" ] || { echo "no logs in $out"; exit 1; }
	{
		echo "# Multi-seed $label"
		echo
		[ -f "$out/build.txt" ] && { cat "$out/build.txt"; echo; }
		awk -F'\t' '
		FNR == NR { if (!($1 in S)) { S[$1] = 1; order[++ns] = $1 } r[$1, ++n[$1]] = $0; next }
		{ dh[$1, $2, $3] = $4; dw[$1, $2, $3] = $5; db[$1, $2, $3] = $6; ds[$1, $2, $3] = $11; dr[$1, $2, $3] = $12 }
		function stat(v, k,   i, a, s, lo, hi) {
			s = 0; lo = ""; hi = ""
			for (i = 1; i <= k; i++) { a = v[i] + 0; s += a; if (lo == "" || a < lo) lo = a; if (hi == "" || a > hi) hi = a }
			return sprintf("%.1f|%.1f..%.1f", s / k, lo, hi)
		}
		END {
			for (o = 1; o <= ns; o++) {
				sc = order[o]; k = n[sc]
				printf "## %s (%d seeds)\n\n", sc, k
				print "| seed | days 1-8 | days 1-15 | days 1-20 | end card after | milestones 1/2/3 on day | moves to tree 2/3 on day | rescues | Fatal lines | recruit pieces lost to wind | scouts blown off | wipe-out days | bird swoops / knocked off | days ended | days the arc calls safe / risky / too big | haul on those days |"
				print "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|"
				delete A8; delete A15; delete A20; delete AE; delete AW; delete HS; delete HR; delete HB
				srcs = ""
				for (i = 1; i <= k; i++) {
					split(r[sc, i], f, "\t")
					seeds[i] = f[2]; A8[i] = f[3]; A15[i] = f[4]; A20[i] = f[5]; AE[i] = f[6]; AW[i] = f[14]; HS[i] = f[27]; HR[i] = f[28]; HB[i] = f[29]
					if (index(srcs, f[31]) == 0) srcs = srcs (srcs == "" ? "" : "; ") f[31]
					printf "| %s | %s | %s | %s | %s | %s/%s/%s | %s/%s | %s | %s | %s | %s | %s (%s) | %s / %s | %s%s | %d / %d / %d | %.1f / %.1f / %.1f |\n", f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10], f[11],
						f[12], f[13], f[14], f[15], f[20], f[21], f[17], f[18], f[19], f[22] ? "" : ", not done", f[24], f[25], f[26], f[27], f[28], f[29]
				}
				split(stat(A8, k), s8, "|"); split(stat(A15, k), s15, "|"); split(stat(A20, k), s20, "|"); split(stat(AW, k), sw, "|")
				split(stat(HS, k), shs, "|"); split(stat(HR, k), shr, "|"); split(stat(HB, k), shb, "|")
				ec = 1; for (i = 1; i <= k; i++) if (AE[i] == "-") ec = 0
				if (ec) split(stat(AE, k), se, "|"); else { se[1] = "-"; se[2] = "-" }
				printf "| **mean** | **%s** | **%s** | **%s** | %s | | | | | %s | | | | | | %s / %s / %s |\n", s8[1], s15[1], s20[1], se[1], sw[1], shs[1], shr[1], shb[1]
				printf "| range | %s | %s | %s | %s | | | | | %s | | | | | | |\n\n", s8[2], s15[2], s20[2], se[2], sw[2]
				printf "The arc'"'"'s labels come from: %s.\n\n", srcs
				printf "Per day: haul, recruit pieces lost to the wind in brackets%s, then the cut arc'"'"'s ratio for the day'"'"'s size (R; safe under 0.6, too big from 1)%s.\n\n", sc ~ /hold/ ? ", knocked off by the bird after b" : "", sc ~ /safe/ ? " and the safe cut size" : ""
				printf "| day |"; for (i = 1; i <= k; i++) printf " seed %s |", seeds[i]; printf " mean haul |\n|---|"; for (i = 1; i <= k; i++) printf "---|"; print "---|"
				for (d = 1; d <= 20; d++) {
					printf "| %d |", d; sum = 0
					for (i = 1; i <= k; i++) {
						h = dh[sc, seeds[i], d]; sum += h
						sz = ds[sc, seeds[i], d]; rr = dr[sc, seeds[i], d]
						printf " %s (%d%s)%s%s |", h, dw[sc, seeds[i], d], (db[sc, seeds[i], d] > 0) ? ", b" db[sc, seeds[i], d] : "", (rr != "" && rr != "-") ? sprintf(" R %.2f", rr) : "", (sz != "" && sz != "-") ? " cut " sz : ""
					}
					printf " %.1f |\n", sum / k
				}
				print ""
			}
		}' "$out/runs.tsv" "$out/days.tsv"
		echo "Wipe-out day: recruits lost at least 5 pieces to the wind and more than they brought home. Milestone and move days are colony days (a move happens the morning after the milestone). Haul is each day's \"all workers home\" figure; the sums use the rounded daily values. The arc's label is for the day's size (all three scouts cut it; recruits copy it): R is the force over hold in a full gust on fully exposed bark, safe under 0.6, risky to 1, too big from 1; no piece below 1 can be blown off (docs/reviews/wipeouts.md). Where the labels come from the formula (logs from before AutoPlay logged the arc), the size is the logged one, rounded to 0.01, so a day within about 1% of a band edge can land on the other side (in the six baseline auto20 runs one of 120 days: seed 5 day 19, R 1.000 here, 1.01 from the exact size)."
	} > "$out/summary.md"
	echo "$out/summary.md"
}

# compare <labelA> <labelB>: per scenario and seed, B minus A for days 1-8, 1-15, 1-20 and the haul on days the arc does
# not call too big; the end card, rescues and Fatal lines.
compare() {
	local a=$OUTBASE/$1/runs.tsv b=$OUTBASE/$2/runs.tsv
	[ -s "$a" ] && [ -s "$b" ] || { echo "run summary for both labels first"; exit 1; }
	awk -F'\t' -v A="$1" -v B="$2" '
	FNR == NR { a[$1, $2] = $0; next }
	(($1, $2) in a) { if (!($1 in S)) { S[$1] = 1; order[++ns] = $1 } pa[$1, ++n[$1]] = a[$1, $2]; pb[$1, n[$1]] = $0 }
	# The measures: haul days 1-8, 1-15, 1-20 (columns 3 to 5) and on safe and risky days (27 + 28).
	function val(line, j,   f) { split(line, f, "\t"); return j <= 3 ? f[j + 2] + 0 : f[27] + f[28] }
	END {
		nm = 4; name[1] = "days 1-8"; name[2] = "days 1-15"; name[3] = "days 1-20"; name[4] = "days 1-20 not too big"
		for (o = 1; o <= ns; o++) {
			sc = order[o]; k = n[sc]
			printf "## %s: %s minus %s (%d seeds)\n\n", sc, B, A, k
			printf "| seed |"; for (j = 1; j <= nm; j++) printf " %s A / B / diff |", name[j]; print " end card A / B | rescues A / B | Fatal A / B |"
			printf "|---|"; for (j = 1; j <= nm; j++) printf "---|"; print "---|---|---|"
			for (j = 1; j <= nm; j++) { sa[j] = 0; sb[j] = 0; sq[j] = 0; up[j] = 0; lo[j] = ""; hi[j] = ""; dlo[j] = ""; dhi[j] = "" }
			for (i = 1; i <= k; i++) {
				split(pa[sc, i], fa, "\t"); split(pb[sc, i], fb, "\t")
				printf "| %s |", fa[2]
				for (j = 1; j <= nm; j++) {
					x = val(pa[sc, i], j); y = val(pb[sc, i], j); sa[j] += x; sb[j] += y; sq[j] += (y - x) * (y - x); if (y > x) up[j]++
					if (lo[j] == "" || x < lo[j]) lo[j] = x; if (hi[j] == "" || x > hi[j]) hi[j] = x
					if (dlo[j] == "" || y - x < dlo[j]) dlo[j] = y - x; if (dhi[j] == "" || y - x > dhi[j]) dhi[j] = y - x
					printf " %.1f / %.1f / %+.1f |", x, y, y - x
				}
				printf " %s / %s | %s / %s | %s / %s |\n", fa[6], fb[6], fa[12], fb[12], fa[13], fb[13]
			}
			printf "| **mean** |"; for (j = 1; j <= nm; j++) printf " %.1f / %.1f / **%+.1f** (%+.1f%%) |", sa[j] / k, sb[j] / k, (sb[j] - sa[j]) / k, sa[j] ? 100 * (sb[j] - sa[j]) / sa[j] : 0; print " | | |"
			printf "| A range |"; for (j = 1; j <= nm; j++) printf " %.1f..%.1f |", lo[j], hi[j]; print " | | |"
			printf "| diff range |"; for (j = 1; j <= nm; j++) printf " %+.1f..%+.1f |", dlo[j], dhi[j]; print " | | |"
			printf "| diff sd, se, mean/se, seeds up |"
			for (j = 1; j <= nm; j++) {
				md = (sb[j] - sa[j]) / k; sd = k > 1 ? sqrt((sq[j] - k * md * md) / (k - 1)) : 0; se = sd / sqrt(k)
				printf " %.1f, %.1f, %s, %d of %d |", sd, se, (se > 0) ? sprintf("%+.1f", md / se) : "-", up[j], k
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
# Any AutoPlay scenario tree_test.sh defines (auto20, auto20safe, auto20hold, ...); the summary reads AutoPlay's lines.
for s in $SCENS; do
	[[ $s =~ ^auto20[a-z0-9]*$ ]] && grep -q "^[[:space:]]*$s)" "$HERE/Tools/tree_test.sh" || { echo "scenario $s: not an auto20 scenario of Tools/tree_test.sh"; exit 1; }
done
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

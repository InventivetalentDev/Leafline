#!/usr/bin/env bash
# R1 fallback (a) (28 Nov): the label is green or red by the strict rule; the place and the tint come from the estimate.
# Per AutoPlay log (tree_test.sh auto20r1 / auto20route / auto20notbig), checks the estimate's place against where pieces
# were really lost to the wind: each line's label, named place, tinted stretches and worst point's height (from its cut's
# "Route risk: worker W cut leaf" line), and its first piece lost to the wind (place and height, from "Recruit N blown off
# ... (piece lost) at P (H m high), place X").
#
# Usage: Tools/r1_places.sh <log>...
# Prints the totals: lines that lost a piece and how many of them had a tinted stretch (or named the leaves, which are not
# on the trail), how often the named place matches the first loss's place, red labels naming the trunk's base (worst point
# under 1 m high) and whether a piece was really lost under 1 m on that line, green lines' losses, and the monitors.
set -u
[ $# -ge 1 ] || { sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }
for log in "$@"; do
	tr -d '\r' < "$log" | grep -a "LogLeafline" | sed 's/^.*LogLeafline: //; s/^Warning: //'
done | awk '
/^Day [0-9]+ starts:/ { d = $0; sub(/^Day /, "", d); cur = d + 0; run += (cur == 1 && last != 1) ? 1 : 0; last = cur; next }
/ blown off \(force / { cause = "wind"; next }
/ knocked off by the bird / { cause = "bird"; next }
/^Route risk: worker [0-9]+ cut leaf / {
	w = $0; sub(/^Route risk: worker /, "", w); w += 0
	k = run SUBSEP cur SUBSEP w
	l = $0; sub(/.*: label /, "", l); lab[k] = l + 0
	p = $0; if (sub(/.*: label [0-9]+ \([^,)]*, /, "", p)) { sub(/\).*/, "", p); place[k] = p } else place[k] = ""
	h = $0; if (sub(/.*trail home [^;]* max [0-9.]+ at [^(]*\(/, "", h)) { sub(/ m high.*/, "", h); wh[k] = h + 0 } else wh[k] = -1
	tint[k] = ($0 ~ /over the line [1-9][0-9]* stretches/) ? 1 : 0
	c = $0; if (sub(/.*; places worst /, "", c)) { gsub(/(longest|first|excess) /, "", c); sub(/;.*/, "", c); split(c, cc, ", "); for (r = 1; r <= 4; r++) cand[k, r] = cc[r] } else for (r = 1; r <= 4; r++) cand[k, r] = ""
	pl = $0; if (sub(/.*; the place: /, "", pl)) { len = pl; sub(/ m of the walk.*/, "", len); low = pl; sub(/.*there, /, "", low); sub(/ m of it.*/, "", low); plen[k] = len + 0; plow[k] = low + 0 } else { plen[k] = -1; plow[k] = 0 }
	next
}
/^Line [0-9]+ laid by worker [0-9]+/ {
	n = $0; sub(/^Line /, "", n); n += 0
	w = $0; sub(/.* laid by worker /, "", w); w += 0
	ln = run SUBSEP cur SUBSEP n
	worker[ln] = w; lines[ln] = 1
	next
}
/^Recruit [0-9]+ blown off while .* \(piece lost\)/ {
	if (cause == "bird") next
	n = $0; sub(/.* on line /, "", n); n += 0
	ln = run SUBSEP cur SUBSEP n
	lost[ln]++
	if (!(ln in fplace)) {
		p = $0; if (sub(/.*, place /, "", p)) { sub(/;.*/, "", p); fplace[ln] = p } else fplace[ln] = "?"
		h = $0; if (sub(/.* \(/, "", h) && h ~ / m high/) { sub(/ m high.*/, "", h); fh[ln] = h + 0 } else fh[ln] = -1
	}
	p2 = $0; if (sub(/.*, place /, "", p2)) { sub(/;.*/, "", p2); anyp[ln, p2] = 1 }
	h2 = $0; if (sub(/.* \(/, "", h2) && h2 ~ / m high/) { sub(/ m high.*/, "", h2); if (h2 + 0 < 1.0) lowloss[ln] = 1 }
	next
}
/^Route risk monitor: / { nmon++; next }
/^Route risk corridor: / { ncorr++; next }
END {
	for (ln in lines) {
		split(ln, a, SUBSEP); k = a[1] SUBSEP a[2] SUBSEP worker[ln]
		L = (k in lab) ? lab[k] : 0
		nl++
		if (L == 1) { green++; greenlost += lost[ln] }
		if (L == 3) red++
		if (L == 3 && place[k] != "" && place[k] != "no place") { named++; if (tint[k]) tinted++ }
		if (L == 3 && (place[k] == "" || place[k] == "no place")) unnamed++
		if (lost[ln] > 0) {
			nloss++
			if (tint[k]) losstint++
			else if (place[k] == "leaves") lossleaves++
			else { lossnone++; printf "  lost without a tint: run %d day %d line %d (label %d, place %s, first loss on the %s, %.1f m high)\n", a[1], a[2], a[3], L, place[k], fplace[ln], fh[ln] }
			for (r = 1; r <= 4; r++) if (cand[k, r] != "") { cn[r]++; if (cand[k, r] == fplace[ln]) cs[r]++; if ((ln, cand[k, r]) in anyp) ca[r]++ }
			if (place[k] != "" && place[k] != "no place") { nmatch++; if (place[k] == fplace[ln]) nsame++; else printf "  place differs: run %d day %d line %d: named %s (worst point %.1f m high), first loss on the %s (%.1f m high)\n", a[1], a[2], a[3], place[k], wh[k], fplace[ln], fh[ln] }
		}
		lowplace = (plen[k] > 0) ? (plow[k] * 2 > plen[k]) : (wh[k] >= 0 && wh[k] < 1.0)
		if (L == 3 && (place[k] == "trunk" || place[k] == "ground") && lowplace) {
			base++
			if (lowloss[ln]) baselost++
			else printf "  trunk base named without a loss there: run %d day %d line %d (named %s, worst point %.1f m high)\n", a[1], a[2], a[3], place[k], wh[k]
		}
	}
	printf "lines %d: green %d (pieces lost to the wind %d), red %d (with a place %d, of those tinted %d; without a place %d)\n", nl, green, greenlost, red, named, tinted, unnamed
	printf "lines that lost a piece to the wind: %d; with a tinted stretch %d, naming the leaves (not on the trail) %d, neither %d\n", nloss, losstint, lossleaves, lossnone
	printf "named place = first loss place: %d of %d (%.0f%%)\n", nsame, nmatch, nmatch ? 100.0 * nsame / nmatch : 0
	split("worst longest first excess", rn, " ")
	for (r = 1; r <= 4; r++) printf "  candidate %s: %d of %d (%.0f%%); names a place where the line lost any piece: %d\n", rn[r], cs[r], cn[r], cn[r] ? 100.0 * cs[r] / cn[r] : 0, ca[r]
	printf "red labels naming the trunk base (most of the named over-limit length, or else the worst point, under 1 m): %d, with a piece lost under 1 m on that line: %d\n", base, baselost
	printf "monitor warnings: gust %d, corridor %d\n", nmon, ncorr
}'

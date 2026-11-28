#!/usr/bin/env bash
# R1 (the cut arc judges the trail): per line of an AutoPlay run with the switch on (tree_test.sh auto20r1 / auto20route),
# the route label the scout's cut got and what the wind took on that line.
#
# Usage: Tools/r1_labels.sh <log>...    (e.g. Saved/RefShots/seeds/<label>/auto20r1-s*.log)
# Prints, per log, one row per line laid: day, line, worker, size, arc ratio R, trail max, leaves max, route ratio and
# label as the arc showed them, the label the line committed (fix round, 28 Nov: AddLine judges the route it commits;
# "WORSE" when that is worse than the arc showed), recruit pieces home and lost to the wind on that line, whether the
# scout's own piece was blown off, and the committed route ratio ("LOST ON A SAFE LABEL" when a line committed as 1 or 2
# loses a piece to the wind). Then totals by committed label, the days whose arc ratio R is 1 or more (the old "too big")
# by label (a day's label is the worst of its lines), and the monitors' warnings.
set -u
[ $# -ge 1 ] || { sed -n '2,10p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }
for log in "$@"; do
	echo "== $log"
	tr -d '\r' < "$log" | grep -a "LogLeafline" | sed 's/^.*LogLeafline: //; s/^Warning: //' | awk '
	/^Day [0-9]+ starts:/ { d = $0; sub(/^Day /, "", d); cur = d + 0; next }
	/^Leaf\.AutoPlay: / { on = 1; next }
	!on { next }
	/ blown off \(force / { cause = "wind"; next }
	/ knocked off by the bird / { cause = "bird"; next }
	/^Route risk: worker [0-9]+ cut leaf / {
		w = $0; sub(/^Route risk: worker /, "", w); w += 0
		k = cur SUBSEP w
		s = $0; sub(/.*: size /, "", s); size[k] = s + 0
		a = $0; sub(/.*, arc /, "", a); arc[k] = a + 0
		t = $0; if (sub(/.*trail home [^;]* max /, "", t)) tmax[k] = t + 0; else tmax[k] = -1
		l = $0; sub(/.*leaves [0-9]+, max /, "", l); lmax[k] = l + 0
		r = $0; sub(/.*route ratio /, "", r); rr[k] = r + 0
		b = $0; sub(/.*: label /, "", b); lab[k] = b + 0
		next
	}
	/^Line [0-9]+ laid by worker [0-9]+/ {
		n = $0; sub(/^Line /, "", n); n += 0
		w = $0; sub(/.* laid by worker /, "", w); w += 0
		worker[cur SUBSEP n] = w; nl[cur] = (n > nl[cur] ? n : nl[cur])
		next
	}
	/^Route risk line [0-9]+ committed: label / {
		n = $0; sub(/^Route risk line /, "", n); n += 0
		c = $0; sub(/.* committed: label /, "", c); clab[cur SUBSEP n] = c + 0
		r = $0; sub(/.*\), route ratio /, "", r); chk[cur SUBSEP n] = r + 0
		if ($0 ~ /WORSE THAN THE ARC SHOWED/) above[cur SUBSEP n] = 1
		if ($0 ~ /WORSE THAN THE ARC SHOWED|DIFFERS FROM THE ARC/) differs[cur SUBSEP n] = 1
		next
	}
	/^Route risk monitor: / { nmon++; next }
	/^Route risk corridor: / { ncorr++; next }
	/^Recruit [0-9]+ blown off while .*on line [0-9]+ \(piece lost\)/ {
		n = $0; sub(/.* on line /, "", n); n += 0
		if (cause != "bird") lost[cur SUBSEP n]++
		next
	}
	/^Recruit [0-9]+ home with .* from line [0-9]+/ { n = $0; sub(/.* from line /, "", n); n += 0; home[cur SUBSEP n]++; next }
	/^Worker [0-9]+ blown off / { w = $0; sub(/^Worker /, "", w); w += 0; if (cause != "bird") sblown[cur SUBSEP w] = 1; next }
	END {
		printf "%-4s %-4s %-3s %-5s %-6s %-6s %-6s %-7s %-5s %-5s %-9s %-5s %-6s %s\n", "day", "line", "wkr", "size", "R", "trail", "leaves", "route", "arc", "line", "home/lost", "scout", "commit", "note"
		for (d = 1; d <= 60; d++) {
			if (!(d in nl)) continue
			dl = 0
			for (n = 1; n <= nl[d]; n++) {
				if (!((d SUBSEP n) in worker)) continue
				w = worker[d SUBSEP n]; k = d SUBSEP w; ln = d SUBSEP n
				A = (k in lab) ? lab[k] : 0
				L = (ln in clab) ? clab[ln] : A
				h = home[ln] + 0; x = lost[ln] + 0
				note = (above[ln] ? "WORSE " : (differs[ln] ? "DIFFERS " : "")) ((L == 1 || L == 2) && x > 0 ? "LOST ON A SAFE LABEL" : "")
				printf "%-4d %-4d %-3d %-5.2f %-6.3f %-6.3f %-6.3f %-7.3f %-5d %-5d %4d/%-4d %-5s %-6.3f %s\n", d, n, w, size[k], arc[k], tmax[k], lmax[k], rr[k], A, L, h, x, sblown[k] ? "lost" : "-", chk[ln], note
				nlines[L]++; nh[L] += h; nx[L] += x; if (sblown[k]) ns[L]++
				if (L > dl) dl = L
				if (arc[k] >= 1) big = 1
				if ((L == 1 || L == 2) && x > 0) nsafelost += x
				if (above[ln]) nabove++
				if (differs[ln]) ndiffers++
			}
			if (dl > 0) { ndays[dl]++; dayx[dl] += 0 }
			# days whose size is "too big" on the old arc (R >= 1 on the first line: AutoPlay cuts one size a day)
			k1 = d SUBSEP worker[d SUBSEP 1]
			if ((k1 in arc) && arc[k1] >= 1) { bigdays++; bigby[dl]++ }
		}
		print ""
		for (L = 1; L <= 3; L++) printf "label %d: %d lines, recruit pieces home %d, lost to the wind %d; scout pieces blown off %d; days (worst line) %d\n", L, nlines[L], nh[L], nx[L], ns[L], ndays[L]
		printf "days with R >= 1 (old arc: too big): %d; by the day'"'"'s route label: 1 %d, 2 %d, 3 %d\n", bigdays, bigby[1], bigby[2], bigby[3]
		printf "commits: %d lines differ from the arc (%d worse, the after-all line); pieces lost on lines committed as 1 or 2: %d; monitor warnings: gust %d, corridor %d\n", ndiffers, nabove, nsafelost, nmon, ncorr
	}'
done

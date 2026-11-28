#!/usr/bin/env bash
# L5 (Game Off, 28 Nov): the dark cutaway near junctions, measured from a log with Leaf.CutLog 1 during Leaf.JunctionSweep
# (Tools/junction_test.sh). Each "Cutaway:" line (every 0.25 s) is given to the next "Junction result <walk>" line.
# Per walk and in total: samples, open (eased cut > 0.3), trench (the cut's radius at the camera end, CutawayRadius x eased
# cut as drawn, reaches past the camera's clearance from the bark: the hole digs into the bark under the camera), inside (the camera
# inside wood). Usage: Tools/l5_cutlog.sh <log> [cutaway radius, default 55] [top N walks, default 12]
set -u
LOG=${1:?usage: l5_cutlog.sh <log> [radius] [top]}
RAD=${2:-55}
TOP=${3:-12}
grep -a -E "LogLeafline: (Cutaway: line|Junction result)" "$LOG" | sed 's/^.*LogLeafline: //' | awk -v R="$RAD" -v TOP="$TOP" '
/^Cutaway: line/ {
	# Cutaway: line to the ant D cm deep in wood, bark cutaway C (eased E), camera K cm from bark, boom B cm
	d = $6; c = $13; e = $15; gsub(/[(),]/, "", e); k = $17; b = $22
	n++; if (e > 0.3) o++; if (k > 0 && R * c > k) tr++; if (k < 0) ins++
	bb = int(b / 50) * 50; bn[bb]++; if (k > 0 && R * c > k) btr[bb]++; if (k < 0) bin[bb]++
	next
}
/^Junction result/ {
	w = $3 "-" $4 "-" $5; sub(/:$/, "", w)
	walks[++W] = w; S[W] = n; O[W] = o; T[W] = tr; I[W] = ins
	tn += n; to += o; tt += tr; ti += ins; n = o = tr = ins = 0
}
END {
	printf "walks %d, samples %d (0.25 s each): open %d (%.1f%%), trench %d (%.1f%%), camera inside wood %d (%.1f%%)\n", W, tn, to, 100 * to / (tn ? tn : 1), tt, 100 * tt / (tn ? tn : 1), ti, 100 * ti / (tn ? tn : 1)
	for (x in bn) printf "  boom %d-%d cm: %d samples, trench %d (%.1f%%), inside %d (%.1f%%)\n", x, x + 50, bn[x], btr[x], 100 * btr[x] / bn[x], bin[x], 100 * bin[x] / bn[x] | "sort -n -k2"
	close("sort -n -k2")
	for (i = 1; i <= W; i++) printf "%s %d %d %d %d\n", walks[i], S[i], O[i], T[i], I[i] | "sort -k4,4nr -k5,5nr | head -" TOP " | awk \"{printf \\\"  %-26s samples %3d open %3d trench %3d inside %3d\\\\n\\\", \\$1, \\$2, \\$3, \\$4, \\$5}\""
}'

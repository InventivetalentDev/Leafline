#!/usr/bin/env bash
# D: the hint timeline from a log of Tools/d_first5_test.sh (or any run): every "HUD on/off" line (UI/HudTimeline.*), the
# day and shift starts and the gusts, the bird and the flies, with seconds since day 1 started (from the log's own
# timestamps). ALL=1 keeps the bottom prompt line, the cut label and the patch read-out too (left out by default: they
# change often and are not large prompts).
# Usage: [ALL=1] Tools/d_timeline.sh <log>
set -u
LOG=${1:?usage: d_timeline.sh <log>}
grep -a "LogLeafline" "$LOG" | grep -a -E "HUD (on|off):|Day [0-9]+ starts|sets out|Wind: (gust|Gust|warning)|Bird hint|Bird: day|Flies: day|Knot hint|Puffball hint|Queue:|Large shift prompt|Leaf.Hold|Leaf.GoLeaf|Leaf.SendHome|Leaf.Cycle|all workers home|AutoMove" |
awk -v all="${ALL:-0}" '
function secs(ts,   a, b) { # [2026.11.28-17.59.01:123]
	split(substr(ts, 13, 8), a, "."); b = substr(ts, 22, 3)
	return a[1] * 3600 + a[2] * 60 + a[3] + b / 1000
}
{
	t = secs($0)
	msg = $0; sub(/^.*LogLeafline: /, "", msg)
	if (all != 1 && msg ~ /^HUD (on|off): (prompt|cut-label|patch)/) next
	if (t0 == "" && msg ~ /Day 1 starts/) t0 = t
	if (t0 == "") { pre[++np] = sprintf("   pre  %s", substr(msg, 1, 200)); next }
	printf "%7.1f  %s\n", t - t0, substr(msg, 1, 220)
}
END { if (t0 == "") for (i = 1; i <= np; i++) print pre[i] }'

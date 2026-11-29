#!/usr/bin/env bash
# O7: how the cut button behaved in a game log (the owner's packaged log, or a test's): presses, the cuts they started,
# the presses that started nothing and why, and how each cut ended. Plain-English summary first, then the counts.
# Usage: Tools/cut_presses.sh [log ...]   (default: the packaged build's log,
#        D:/UnrealProjects/AntTreeGame/Build/Windows/AntTreeGame/Saved/Logs/AntTreeGame.log)
# Logs before the build with the press lines (28 Nov) have none: the script says so.
set -u
[ $# -ge 1 ] || set -- "D:/UnrealProjects/AntTreeGame/Build/Windows/AntTreeGame/Saved/Logs/AntTreeGame.log"
for F in "$@"; do
	echo "== $F"
	[ -f "$F" ] || { echo "   no such file"; continue; }
	tr -d '\r' < "$F" | grep -a "LogLeafline" | sed 's/^.*LogLeafline: //; s/^Warning: //' | awk '
		function pct(a, b) { return b > 0 ? sprintf("%d%%", 100 * a / b + 0.5) : "-" }
		/^Cut button: down \(pressed/ { presses++ }
		/: cutting leaf / { started++ }
		/^Cut press refused: / { r = $0; sub(/^Cut press refused: /, "", r); ctl[r]++; refused++ }
		/: cut press refused: / { r = $0; sub(/^.*: cut press refused: /, "", r); sub(/ EAntState::/, ": ", r); ant[r]++; refused++ }
		/: cut button held into reach of leaf .*the cut starts/ { heldin++ }
		/: cut button held into reach of leaf .*no cut/ { heldno++ }
		/refused press feedback/ { feedback++ }
		/a missed release\); released/ { missed++ }
		/^Cut ended by the OS release guard/ { osguard++ }
		/^Cut ended by a fresh press/ { repress++ }
		/: cut ends at size / {
			ends++; r = $0; sub(/^.*after [0-9.]+ s: /, "", r); sub(/ \(below the minimum size: nothing cut\)/, "", r); why[r]++
			if ($0 ~ /nothing cut/) tiny++
		}
		END {
			if (presses + refused + ends == 0) { print "   no cut button lines in this log (a build before 28 Nov, or no cutting)"; exit }
			atonce = started - heldin
			printf "   In short: %d presses of the cut button. %d started a cut at once (%s), %d more started when the ant\n", presses, atonce, pct(atonce, presses), heldin
			printf "   walked into reach with the button held, and %d started nothing (%s).\n", refused, pct(refused, presses)
			if (refused) {
				best = ""; bn = 0
				for (k in ant) if (ant[k] > bn) { bn = ant[k]; best = k }
				for (k in ctl) if (ctl[k] > bn) { bn = ctl[k]; best = k }
				printf "   Most refused presses: %s (%d of %d).\n", best, bn, refused
			}
			if (missed) printf "   %d releases the engine missed were caught (the stuck-click bug).\n", missed
			if (osguard) printf "   %d cuts were ended by the OS release guard (F8: the button up on the device, the cut still held).\n", osguard
			if (repress) printf "   %d cuts were ended by a fresh press of the cut button (F8: the release never seen).\n", repress
			print ""
			print "   Presses that started nothing, by reason:"
			for (k in ant) printf "     %-48s %4d\n", k, ant[k]
			for (k in ctl) printf "     %-48s %4d   (before the ant: input)\n", k, ctl[k]
			if (!refused) print "     (none)"
			printf "   Held into reach: the cut started %d, too late (no cut) %d; refused presses with the shake and tick %d\n", heldin, heldno, feedback
			print ""
			printf "   How the %d cuts ended:\n", ends
			for (k in why) printf "     %-48s %4d\n", k, why[k]
			printf "     (of them below the minimum size, nothing cut: %d)\n", tiny
		}'
done

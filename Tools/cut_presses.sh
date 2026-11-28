#!/usr/bin/env bash
# O7: counts the cut button's presses, refusals and cut endings in a game log (the owner's play log or a test's), by
# reason. Usage: Tools/cut_presses.sh <log> [more logs]
set -u
for F in "$@"; do
	echo "== $F"
	L=$(grep -a "LogLeafline" "$F" | sed 's/^.*LogLeafline: //')
	printf '%s\n' "$L" | awk '
		/^Cut button: down \(pressed/ { pressed++ }
		/^Cut button: down \(held, counting again/ { again++ }
		/: cutting leaf / { started++ }
		/^Cut press refused: / { sub(/^Cut press refused: /, ""); ctl[$0]++ }
		/: cut press refused: / { sub(/^.*: cut press refused: /, ""); sub(/ EAntState::.*/, " (state)"); ant[$0]++ }
		/: cut button held into reach of leaf/ { into++ }
		/a missed release\); released/ { missed++ }
		/: cut ends at size / { r = $0; sub(/^.*after [0-9.]+ s: /, "", r); sub(/ \(below the minimum size: nothing cut\)/, "", r); ends[r]++; if ($0 ~ /nothing cut/) tiny++ }
		END {
			printf "presses %d (and %d holds counting again), cuts started %d\n", pressed, again, started
			for (k in ctl) printf "  press refused before the ant (controller): %-60s %d\n", k, ctl[k]
			for (k in ant) printf "  press refused by the ant: %-60s %d\n", k, ant[k]
			printf "  held into reach without a new press: %d\n", into
			printf "  missed releases caught by the poll: %d\n", missed
			for (k in ends) printf "  cut ended: %-60s %d\n", k, ends[k]
			printf "  cuts below the minimum size (nothing cut): %d\n", tiny
		}'
done

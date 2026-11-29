#!/usr/bin/env bash
# F8: the cut's safety nets (FCleanCutTuning::bCutOsRelease), tested in process only: Leaf.CutInputTest feeds the cut
# button to the engine and fakes the device state (no OS input, offscreen game, no focus taken). O7's poll is off
# throughout so the guard alone has to catch a lost release. Session: guard on (lost, outside, outside with Tab or
# right mouse held, outside on the pad, repress, plain, plain on the pad), then guard off (outside, repress, plain).
# Usage: N=50 Tools/f8_cut_test.sh   Output: each suite's "Cut input test done" line.
set -u
cd "$(dirname "$0")/.."
N=${N:-50}; NB=${NB:-20}; H=${HOLD:-0.6}
per() { awk "BEGIN{print int($1*2.8+10)}"; }
T=8; C="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.Tune wind CalmMin 9000,Leaf.Tune wind CalmMax 9000,Leaf.StartDay 1"
C="$C,Leaf.Delay 6 Leaf.Tune cut bCutPollButtons False"
suite() { C="$C,Leaf.Delay $T Leaf.GoLeaf,Leaf.Delay $((T+1)) Leaf.CutInputTest $1 $H $2"; T=$((T + 1 + $(per $3))); }
suite outside "n=$N" $N; suite lost "n=$N" $((N*13/10)); suite outside "tab n=$N" $N; suite outside "rmb n=$N" $N
suite outside "pad n=$N" $N; suite repress "n=$N" $N; suite plain "n=$N" $N; suite plain "pad n=$N" $N
C="$C,Leaf.Delay $T Leaf.Tune cut bCutOsRelease False"; T=$((T+1))
suite outside "n=$NB" $((NB*3)); suite repress "n=$NB" $((NB*3)); suite plain "n=$N" $N
TCMDS="$C" SLOT=F8Cut HOLDER=${HOLDER:-f8-cut} Tools/tree_test.sh custom $((T+5)) > /dev/null 2>&1
cp Saved/Logs/TreeTest-custom.log Saved/Logs/F8Cut.log
grep -a -E "Fatal|Assertion failed" Saved/Logs/F8Cut.log | head -3
grep -a "LogLeafline" Saved/Logs/F8Cut.log | grep -a -E "Leaf.CutInputTest|Cut input test done|Leaf.Tune cut" | sed 's/^.*LogLeafline: //'

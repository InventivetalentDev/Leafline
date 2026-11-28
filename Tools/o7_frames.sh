#!/usr/bin/env bash
# O7 / P2-R1 frame test (docs/tech.md, cutting): long wandering walks (Leaf.TestWander ... hold, then Leaf.Hold cut), each held as a real cut
# with Leaf.FrameLog on, so the log gives the frames round each cut's start ("Cut frames: ...") and the arc's route
# search ("Route risk: the arc's route judged ..."). SLICED=0 runs it with the search in the first frame (the old way).
# Usage: Tools/o7_frames.sh [laps]   (laps 1: walks of about 130, 60 and 100 m; 3: tangles)
set -u
cd "$(dirname "$0")/.."
L=${1:-1}
S=${SLICED:-1}
T="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.StartDay 1,Leaf.Tune cut bRouteSearchSliced $S,Leaf.FrameLog 1"
t=3
for m in 130 60 100; do
	T="$T,Leaf.Delay $t Leaf.TestWander $m 0.5 7 $L hold,Leaf.Delay $((t + 2)) Leaf.Hold cut 3600,Leaf.Delay $((t + 6)) Leaf.RouteWalk stop,Leaf.Delay $((t + 7)) Leaf.SendHome"
	t=$((t + 11))
done
TCMDS="$T" SLOT=O7Frames HOLDER=${HOLDER:-o7-frames} Tools/tree_test.sh custom $((t + 4)) > /dev/null 2>&1
F=Saved/Logs/TreeTest-custom.log
cp "$F" "Saved/Logs/O7Frames-l$L-s$S.log"
grep -a "LogLeafline" "$F" | grep -a -E "TestWander: worker|Cut frames|arc's route judged|Short route: building|Fatal|cut ends" | sed 's/^.*LogLeafline: //' | cut -c1-400

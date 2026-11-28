#!/usr/bin/env bash
# O7 follow-up tests (held into reach, refused-press shake and tick, target outline in and out of reach): one fresh day,
# Leaf.ReachEdge to stand the ant just inside or outside the cut reach of a leaf. Shots in Saved/RefShots/o7b/.
set -u
cd "$(dirname "$0")/.."
W=${WALK:-60}
T="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.StartDay 1,Leaf.FrameLog 1,Leaf.Delay 3 Leaf.GoLeaf,Leaf.Delay 4 Leaf.ReachEdge 20" # finds a leaf with a clear approach (slow: seconds)
T="$T,Leaf.Delay 14 Leaf.ReachEdge 20,Leaf.Delay 15 shot showui"                                   # 1 outside: faint
T="$T,Leaf.Delay 16 Leaf.ReachEdge -10,Leaf.Delay 17 shot showui"                                  # 2 inside: pulsing
T="$T,Leaf.Delay 18 Leaf.ReachEdge 20,Leaf.Delay 18.5 Leaf.Hold cut 0.1,Leaf.Delay 18.58 shot showui" # 3 refused: shake
T="$T,Leaf.Delay 20 Leaf.ReachEdge 30,Leaf.Delay 20.5 Leaf.Hold cut 3,Leaf.Delay 21 Leaf.ReachEdge -10"    # pressed 0.5 s before
T="$T,Leaf.Delay 24 Leaf.ReachEdge 30,Leaf.Delay 24.5 Leaf.Hold cut 3,Leaf.Delay 25.7 Leaf.ReachEdge -10"  # pressed 1.2 s before
T="$T,Leaf.Delay 28 Leaf.ReachEdge $W,Leaf.Delay 28.5 Leaf.Hold cut 4,Leaf.Delay 28.5 Leaf.AutoMove 1,Leaf.Delay 32 Leaf.AutoMove 0" # a real walk in
T="$T,Leaf.Delay 33 Leaf.Tune cut bCutHeldIntoReach 0,Leaf.Delay 33.5 Leaf.ReachEdge 30,Leaf.Delay 34 Leaf.Hold cut 3,Leaf.Delay 34.5 Leaf.ReachEdge -10" # off
T="$T,Leaf.Delay 37.5 Leaf.Tune cut bCutHeldIntoReach 1,Leaf.Delay 38 Leaf.ReachEdge 30,Leaf.Delay 38.3 Leaf.Teleport L0 0.1,Leaf.Delay 39 Leaf.Hold cut 0.1" # no leaf near
T="$T,Leaf.Delay 40 Leaf.Tune cut bCutRefusedFeedback 0,Leaf.Delay 40.5 Leaf.ReachEdge 20,Leaf.Delay 41 Leaf.Hold cut 0.1" # feedback off
T="$T,Leaf.Delay 42 Leaf.Tune cut bCutTargetOutline 0,Leaf.Delay 43 shot showui"                # 4 outline off, outside
mkdir -p Saved/RefShots/o7b; rm -f Saved/RefShots/tree-custom-*.png
TCMDS="$T" SHOTS=1 SLOT=O7b HOLDER=${HOLDER:-o7b-test} Tools/tree_test.sh custom 46 > /dev/null 2>&1
cp Saved/Logs/TreeTest-custom.log Saved/Logs/O7b-w$W.log
n=0; for f in Saved/RefShots/tree-custom-*.png; do n=$((n + 1)); cp "$f" "Saved/RefShots/o7b/o7b-$n.png"; done
grep -a "LogLeafline" Saved/Logs/O7b-w$W.log | grep -a -E "ReachEdge:|Leaf.Tune|Cut button|cut press refused|held into reach|refused press feedback|cutting leaf|cut ends|Teleport|outline shake" | sed 's/^.*LogLeafline: //' | cut -c1-200

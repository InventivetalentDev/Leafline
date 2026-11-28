#!/usr/bin/env bash
# O7: a scripted held-cut session that walks the cut button through the cases a player meets (a held cut, a press while
# carrying, at the nest with no leaf near, a press while gripping held on into reach, a tap, a cut held through a pause),
# then counts the log with Tools/cut_presses.sh. The counts are by construction; the point is that each case is logged
# with its reason. Count the owner's own play log with Tools/cut_presses.sh <log>.
set -u
cd "$(dirname "$0")/.."
T="Leaf.ResetSave,Leaf.OneTree 1,Leaf.Recruits 1,Leaf.StartDay 1"
T="$T,Leaf.Delay 3 Leaf.GoLeaf,Leaf.Delay 4 Leaf.Hold cut 1.2"           # a held cut
T="$T,Leaf.Delay 6 Leaf.Hold cut 0.4"                                    # a press while carrying
T="$T,Leaf.Delay 7 Leaf.SendHome,Leaf.Delay 12 Leaf.Hold cut 0.4"        # the next worker at the nest: no leaf near
T="$T,Leaf.Delay 13 Leaf.Hold cut 3,Leaf.Delay 13.5 Leaf.GoLeaf"           # held, then put into reach: no new press
T="$T,Leaf.Delay 17 Leaf.Hold cut 0.01"                                  # a tap (one frame)
T="$T,Leaf.Delay 18 Leaf.CutInputTest focus"                             # focus lost mid-cut (device events)
T="$T,Leaf.Delay 21 Leaf.CutInputTest lost"                              # a missed release after a 200 ms stall
T="$T,Leaf.Delay 24 Leaf.Hold cut 3,Leaf.Delay 25 pause,Leaf.Delay 26 pause" # a pause mid-cut
TCMDS="$T" SLOT=O7Presses HOLDER=${HOLDER:-o7-presses} Tools/tree_test.sh custom 30 > /dev/null 2>&1
cp Saved/Logs/TreeTest-custom.log Saved/Logs/O7Presses.log
grep -a "LogLeafline" Saved/Logs/O7Presses.log | grep -a -E "Cut button|cut press refused|Cut press refused|held into reach|cut ends|cutting leaf|Cut input test" | sed 's/^.*LogLeafline: //' | cut -c1-200
Tools/cut_presses.sh Saved/Logs/O7Presses.log

#!/usr/bin/env bash
# D (voters' first five minutes): a fresh save played like a first-time player through day 1 and into day 2, from the
# log and screenshots. A new save slot each run (title screen first), scripted input: worker 1 climbs the trunk with
# forward input, then is put beside a leaf (Leaf.GoLeaf stands in for finding one), holds cut 3 s and sends it home;
# workers 2 and 3 ride the trail out, cut and send home. The harvest runs 30 s, then the
# recap and the nest are confirmed and day 2 plays the same way with rides. The HUD logs every hint, large prompt,
# banner and prompt line ("HUD on:" / "HUD off:", UI/HudTimeline.*); Tools/d_timeline.sh turns the log into a timeline.
# Usage: [Q=0|1] [TAG=name] Tools/d_first5_test.sh   (Q: the hint queue, Leaf.Tune day bHintQueue; default as built)
# Shots in Saved/RefShots/d-first5-<tag>/, the log Saved/Logs/D-first5-<tag>.log.
set -u
cd "$(dirname "$0")/.."
TAG=${TAG:-q${Q:-def}}
SLOT=DFirst5${TAG}$(date +%H%M%S)
s() { local t=$1; shift; T="$T,Leaf.Delay $t $*"; }
T="Leaf.FrameLog 0"
[ -n "${Q:-}" ] && T="$T,Leaf.Tune day bHintQueue $Q"
s 5 shot showui                               # 1 title
s 7 Leaf.Confirm                              # day 1 starts: worker 1 at the nest
s 8 shot showui                               # 2 banner + climb goal
s 9 Leaf.Aim trunk 15
s 9.5 Leaf.AutoMove 1                         # walk to the trunk and climb (a first-timer: no sprint)
for t in 14 22 30 38; do s $t shot showui; done # 3-6 climbing
s 44 Leaf.AutoMove 0
s 44.2 Leaf.GoLeaf                            # stands in for finding a leaf
s 46 shot showui                              # 7 leaf in reach
s 47 Leaf.Hold cut 3                          # 8-9 cutting: clean cut prompt, cut arc label
s 48 shot showui
s 49.6 shot showui
s 53 shot showui                              # 10 carrying
s 55 Leaf.SendHome                            # worker 1 walks home on its own; worker 2 sets out
for t in 57 60 64; do s $t shot showui; done  # 11-13 worker 2 at the nest: ride goal, large ride prompt
s 66 Leaf.Hold follow 25                      # ride the blue-green trail out
for t in 70 78 88; do s $t shot showui; done  # 14-16 riding
s 92 Leaf.GoLeaf
s 94 shot showui                              # 17
s 95 Leaf.Hold cut 3
s 96.5 shot showui                            # 18
s 100 Leaf.SendHome                           # worker 3 sets out
for t in 103 107; do s $t shot showui; done   # 19-20
s 110 Leaf.Hold follow 20
s 116 shot showui                             # 21 riding
s 120 shot showui                             # 22
s 126 shot showui                             # 23
s 131 Leaf.GoLeaf
s 133 Leaf.Hold cut 3
s 134.5 shot showui                           # 24
s 138 Leaf.SendHome                           # harvest
for t in 142 155 168; do s $t shot showui; done # 25-27 harvest
s 172 Leaf.SkipHarvest
s 178 shot showui                             # 28 recap
s 182 Leaf.Confirm
s 185 shot showui                             # 29 nest
s 187 Leaf.NestSelect 7
s 187.5 Leaf.Confirm                          # day 2
s 189 shot showui                             # 30
s 193 shot showui                             # 31
s 196 Leaf.Hold follow 25                     # day 2 worker 1 rides a trail
for t in 200 210 220; do s $t shot showui; done # 32-34
s 222 Leaf.GoLeaf
s 223 Leaf.Hold cut 3
s 224.5 shot showui                           # 35
s 228 Leaf.SendHome
for t in 231 236; do s $t shot showui; done   # 36-37
s 238 Leaf.Hold follow 25
for t in 245 255 262; do s $t shot showui; done # 38-40
s 264 Leaf.GoLeaf
s 265 Leaf.Hold cut 3
s 266.5 shot showui                           # 41
s 270 Leaf.SendHome
for t in 274 280 290 300; do s $t shot showui; done # 42-45
OUT=Saved/RefShots/d-first5-$TAG
mkdir -p "$OUT"; rm -f Saved/RefShots/tree-custom-*.png "$OUT"/*.png
TCMDS="$T" SHOTS=1 SLOT=$SLOT HOLDER=${HOLDER:-d-first5} Tools/tree_test.sh custom ${SECS:-310} > /dev/null 2>&1
cp Saved/Logs/TreeTest-custom.log "Saved/Logs/D-first5-$TAG.log"
rm -f "Saved/SaveGames/$SLOT.sav" "Saved/SaveGames/$SLOT"*.sav
n=0; while [ -e "Saved/RefShots/tree-custom-$((n + 1)).png" ]; do n=$((n + 1)); mv "Saved/RefShots/tree-custom-$n.png" "$OUT/d-$(printf %02d $n).png"; done # in order: 1, 2, ... 10
echo "log Saved/Logs/D-first5-$TAG.log, $n shots in $OUT"

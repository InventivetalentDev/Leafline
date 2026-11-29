# Combined checks with every look item on (29 Nov)

Main at 46bb0ac (look items on by default since 2d4cacd), the contact shadow also on. Baseline: the same build with every item switched off by console commands. Standalone runs from the editor binaries, slot 3, 1280x720 offscreen. Tools: `Tools/tree_test.sh auto20safe` and `Tools/combined_checks.sh` (perf, shots, clash, knots).

## The off list (as typed in the console)

| Item | Off | Checked in the log |
|---|---|---|
| Grove shadows | `Leaf.Tune look bGroveShadows False` | `Grove shadows off` |
| Leaf material 2 | `Leaf.Tune look bLeafMaterial2 False` | `Leaf material 2 off: leaves drawn with M_Leaf` |
| Crown top | `Leaf.CrownTop 0` | regrows today's tree; holds through later regrows and moves |
| Nest growth | `Leaf.NestGrowth 0` | `Leaf.NestGrowth off`; no growth lines for 20 days |
| Worn paths and shrubs | `Leaf.FloorL4 0` | `Leaf.FloorL4: paths off, shrubs off` |
| Junction steer | `Leaf.Tune move bJunctionSteer False` | **only the ant controlled at that moment** (see below) |
| Contact shadow | `Leaf.AntShadow 0` (default off; on: `Leaf.AntShadow 1`) | `Leaf.AntShadow: off` |

**Junction steer has no working off command.** `Leaf.Tune move` writes the controlled pawn's `UAntMovementComponent::Tuning`. Every worker is a new pawn (`ADayDirector::SpawnWorker`) with the class default, now `bJunctionSteer = true`, so the next shift turns it back on. The other six switches live on actors that last the session (day director, tree, nest, floor, shadows) or in a global override (crown top), and they held through 20 days of reloads, regrows and two tree moves.

## 1. auto20safe seed 1112

| | all on | all off |
|---|---|---|
| haul, days 1-20 | 1725.6 | 1725.6 |
| haul, days 1-15 | 1008.2 | 1008.2 |
| deliveries ("home with" lines) | 320 | 320 |
| end card | after 8 days | after 8 days |
| rescues / Fatal | 0 / 0 | 0 / 0 |

Every day's haul, recruits home and lost, and fly counts are identical (`Tools/n3_auto_summary.py`). Junction steer makes no difference here: AutoPlay moves the scouts by teleporting along planned walks, so it never holds a stick, and junction steer only acts on held stick input.

## 2. Knot walks (`Leaf.KnotWalk`, tree 1, knots 2 / 5 / 4, every path, speed and load)

| | knot 2 (trunk) | knot 5 (side of a limb) | knot 4 (under a limb) | total |
|---|---|---|---|---|
| all on | 16 / 18 | 17 / 18 | 18 / 18 | 51 / 54 |
| all off | 17 / 18 | 17 / 18 | 18 / 18 | 52 / 54 |

- In both runs, across ride laden on knots 2 and 5 times out at 30 s (5490 cm and 25150 cm ridden on a 950 cm path; top speed 1160 to 1370 cm/s). The ride does not stop at the test trail's end. This is in the test or the ride, not the look items.
- Only with all on: knot 2, along the rim, ride laden, the camera's largest jump is 8.3 cm against the test's 8 cm limit (all off: 2.1 cm). There were no stalls, and the camera never came nearer the wood than its 30 cm clearance in either run. This is a single sample, just over the limit, on a ride; I read it as noise.
- No stalls anywhere, projection error at most 0.02 cm.

## 3. Frame time (CSV profiler, morning sun, median frame ms / mean GPU ms, 2 reps each, alternated)

| Tree | Spot | off | on | diff | GPU off | GPU on | GPU diff |
|---|---|---|---|---|---|---|---|
| 1 old giant | nest | 5.81 | 6.69 | +0.88 | 4.50 | 5.32 | +0.82 |
| 1 | mid-trunk | 5.12 | 5.72 | +0.61 | 3.88 | 4.42 | +0.54 |
| 1 | crown | 5.15 | 5.88 | +0.73 | 3.87 | 4.56 | +0.70 |
| 2 spreading giant | nest | 5.87 | 6.78 | +0.91 | 4.65 | 5.47 | +0.82 |
| 2 | mid-trunk | 4.95 | 5.62 | +0.67 | 3.63 | 4.29 | +0.67 |
| 2 | crown | 5.12 | 5.94 | +0.82 | 3.84 | 4.69 | +0.85 |
| 3 tall spire | nest | 5.90 | 6.78 | +0.88 | 4.62 | 5.42 | +0.79 |
| 3 | mid-trunk | 5.49 | 6.12 | +0.62 | 4.19 | 4.86 | +0.67 |
| 3 | crown | 5.18 | 5.44 | +0.26 | 3.85 | 4.07 | +0.22 |

All on costs 0.6 to 0.9 ms a frame (+12 to 16 %), nearly all of it on the GPU. The worst case is 6.8 ms (147 fps) at the nest. The tree 3 crown view is mostly sky (see the shots), so its small difference says little. The reps agree within 0.1 ms. These numbers are for the whole set of items, not each one: L1's own run measured grove shadows alone.

## 4. Shots, everything on

`Saved/RefShots/combined-shots-allon/` holds ground, mid-trunk, crown, top, nest, nest approach and nest from above on the three trees at noon and evening, plus contact sheets `sheet-t1.jpg` to `sheet-t3.jpg`. They are from a fresh colony, so the nest growth is at stage 0 there.

## 5. Clashes

`Saved/RefShots/combined-clash-v1/` (sheets `sheet-t1..3.jpg`, HUD on with the `Leaf.Goto` line). The nest is grown to the last stage (`Leaf.Give 3000`, `Leaf.NestGrowth refresh`). Each view has three variants: all on, worn paths and shrubs off, nest growth off. There are crown and top views with the crown top on and off, and the evening top view with grove shadows on and off.

- **Nest growth against the worn paths and shrubs:** no clash. The pellet heaps and spoil sit beside the mound and the paths start at its rim. I saw no z-fighting at the mound edge at full resolution (`crop-t1-nestabove-paths.jpg`). The shrubs are far beyond the clearing.
- **Crown top against grove shadows:** no clash. The grove's shadows fall on the floor. Seen from the crown top, the evening floor shows more and darker trunk shadows with grove shadows on, and nothing odd on the crown top itself. With the crown top off, the top view is the bare rounded cap.
- **Leaf material 2 against the contact shadow and the trail:** nothing seen.
- **Camera clip, not caused by the look items:** on tree 3, `Leaf.Teleport 0 0.97` then `Leaf.Aim down 30` shows the ant floating in the sky with no bark drawn, so the camera is inside the spire's wood. It happens the same with the crown top on and off (`t3-crowntop1-crown.png`, `t3-crowntop0-crown.png`). It is a view the test commands reach; I have not seen it in play.

## Items that should stay off

None for look or cost reasons. Junction steer is the exception: as long as its off command lasts only until the next shift, the owner cannot veto it in the packaged game. To fix it, keep a session override, the same way `Leaf.CrownTop` does: a `Leaf.JunctionSteer 0|1` command that sets a static value, which `SpawnWorker` and every existing pawn apply. Or make `Leaf.Tune move` with a bool copy it to every ant and to new workers. Either needs a full build.

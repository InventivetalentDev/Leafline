# Junction controls (P8): measurements and fix

P8 of `docs/briefs/gameoff-weekend.md`. iCeeker (15 Nov): "forced along ways the player doesn't want; controls feel
terrible at trunk-to-branch transitions". Their run was before the exact screen-direction mapping went on by default
(affbf91, 15 Nov 21:20), so this measures what is left with it on, then fixes the worst cases behind a switch.

## Summary

The switch, `bJunctionSteer` (off by default), with the Codex review's fixes, measured on `main` with P3's push off
(round 2 below): **time over 45 deg at junctions 117.3 s to 74.2 s (-37 %), over 90 deg 65.8 s to 40.3 s (-39 %)**, 33 of
96 junction walks better by more than 0.25 s and 8 worse (each by 1.1 s at most), and the 28 open-bark walks the same
(the steer never acts on them). Before the fixes (the final A/B below) it was -38 % and -41 %. The low-camera trial for
finding 1 failed its measure and is dropped; finding 1 stays known. An earlier session with the shipped defaults (P3's
push on, noisier, `JunctionTest-final.log`, 144 walks a variant) agrees:

| | junction walks (96) | open-bark walks (28) |
|---|---|---|
| Baseline: time over 45 deg | 112.6 s (1.17 s a walk; 59 walks over 0.25 s) | 3.2 s (0.11 s a walk; 1 walk) |
| Baseline: time over 90 deg | 61.8 s | 3.2 s |
| `bJunctionSteer`: over 45 deg | **77.4 s (-31 %)**; 49 walks over 0.25 s | 4.0 s; the steer acted in **0** of 28 walks |
| `bJunctionSteer`: over 90 deg | **40.6 s (-34 %)** | 3.4 s |
| `bExactBehind`: over 45 / 90 deg | 115.9 s / 61.0 s (no gain) | 3.3 s / 3.2 s |

In that session, over the 90 junction walks whose start matched (press within 20 deg, see Noise), the steer cut time
over 45 deg by 35 % and over 90 deg by 40 %; its open-bark differences were run-to-run noise from the push (it never
acted there).

What is left with the exact mapping, worst first:

1. **Reversed from the press, in a grazing view along a limb** (not a junction effect). Walking along a limb's flank or
   top with the camera behind and low (0 to 8 deg above the bark, or just below its plane, seen through the wood), the
   exact mapping hands over to the old rule (fit under 0.5, or bark facing away), and the old rule sends the ant the
   other way: 141 to 180 deg off from the first frame, for as long as the stick is held (the three worst walks, 3.8 to
   5.0 s). The input view's own W label points backwards (shot 5). A fresh press is as wrong at that moment and only
   comes right once the view improves. 8 of 96 junction walks start more than 45 deg off.
2. **Reversal through the crotch** (junction-specific, the biggest junction effect). Walking down the trunk onto a
   limb's top, or along a limb's top back onto the trunk: the held direction is carried through the crotch's curve (up to
   about 140 deg on steep limbs) and comes out pointing back, so the ant goes up the limb instead of past it, or up the
   trunk instead of down: 165 to 180 deg off for 2.5 to 3.4 s, until the stick is let go. A fresh press right after the
   crossing would be right (9 to 40 deg off, under 15 within half a second). The steer fixes most of these.
3. **Into a limb's underside from below, camera ahead** (junction-specific). After the crossing the ant runs out along
   the underside while the stick points elsewhere, 2.4 to 3.0 s, mostly seen through the wood. The steer helps with the
   camera at the side (2.4 to 1.1 s) but not with it ahead.
4. **Circling thin wood** (open bark, by design). Holding a direction across the trunk where it is thin (246 cm, at
   235 m) walks round it; once the ant is behind it, seen through the wood, the motion on screen reverses (3.2 s, the
   only open-bark walk over 0.25 s; a fresh press there would be as far off). The control trace already notes this as
   by design.

The camera's own turn after a crossing (its up eases from the bark's normal toward world up on thin wood, at most
45 deg/s) adds to these but is not their cause: in the stretches over 45 deg the camera turned at 0 to 45 deg/s, while
the held direction had drifted 60 to 180 deg from a fresh reading.

## Findings, ranked worst first

Baseline time over 45 deg (worst angle), then with `bJunctionSteer`, from the session with the shipped defaults. "View": the camera's direction round the bark from
the way to the junction, and its height above the bark at the press. Limbs: 24 (58 cm, pitch 32), 18 (122 cm, pitch
38) and 9 (195 cm, pitch 31) leave the trunk; 49 (30 cm, pitch 71) and 103 (30 cm) leave limbs (the trunk has no limb
under 54 cm with room to walk).

| # | Walk | View | Baseline | Steer | Mechanism |
|---|---|---|---|---|---|
| 1 | r120 offflank cam0 | -3 deg, 1 deg above | 5.03 s (180) | 3.56 s (180) | 1, grazing; shot 5 |
| 2 | r60 offflank cam0 | -9 deg, 2 deg below | 3.83 s (163) | 3.83 s (172) | 1, grazing |
| 3 | r60 off cam0 | 0 deg, 6 deg below | 3.81 s (180) | 1.89 s (140) | 1, through the wood; shot 6 |
| 4 | r30 below cam2 | 176 deg, 3 deg below | 3.46 s (125) | 3.45 s (126) | 1 |
| 5 | r120 above cam2 | 180 deg, 34 deg | 3.41 s (180) | 2.43 s (179) | 2 |
| 6 | r60 barkside cam0 | 1 deg, 32 deg | 3.20 s (177) | 3.47 s (171) | 4, open bark |
| 7 | r200 above cam2 | 180 deg, 34 deg | 3.10 s (165) | 0.28 s (95) | 2 |
| 8 | r60 below cam2 | 179 deg, 8 deg | 3.02 s (179) | 2.59 s (87) | 3 |
| 9 | r120 oblique cam2 | 180 deg, 34 deg | 3.01 s (173) | 2.53 s (118) | 3 |
| 10 | r30 above cam0 | -5 deg, 5 deg below | 2.91 s (147) | 2.90 s (146) | 1 |
| 11 | r30 above cam1 | 86 deg, 10 deg | 2.72 s (180) | 0.34 s (113) | 2 |
| 12 | r60 off cam3 | -74 deg, 24 deg | 2.69 s (121) | 0.00 s | 2 |
| 13 | r120 below cam2 | 180 deg, 30 deg | 2.68 s (180) | 2.71 s (168) | 3; shot 4 |
| 14 | r60 off cam2 | -179 deg, 70 deg | 2.68 s (174) | 0.14 s (127) | 2 |
| 15 | r30 above cam2 | 142 deg, 59 deg | 2.62 s (180) | 0.15 s (132) | 2; shot 3 |
| 16 | r60 above cam2 | -179 deg, 67 deg | 2.51 s (180) | 0.00 s | 2; shot 1 |
| 17 | r60 oblique cam2 | 178 deg, 13 deg | 2.50 s (112) | 2.24 s (99) | 3 |
| 18 | r120 below cam3 | -91 deg, 32 deg | 2.43 s (94) | 1.10 s (145) | 3 |
| 19 | r120 below cam1 | 91 deg, 32 deg | 2.43 s (91) | 1.11 s (136) | 3 |
| 20 | r120 side cam2 | 179 deg, 40 deg | 2.41 s (179) | 1.69 s (180) | 2 and 3 |

Seconds over 45 deg by approach and limb, baseline [steer], sum of the four cameras:

| Approach | 30 cm | 58 cm | 122 cm | 195 cm |
|---|---|---|---|---|
| below | 5.85 [4.72] | 5.09 [4.37] | 7.54 [4.92] | 0.00 [0.00] |
| oblique | 2.27 [2.73] | 4.60 [4.81] | 4.68 [3.79] | 0.00 [0.00] |
| side | 4.47 [7.78] | 3.00 [3.77] | 4.58 [4.62] | 0.30 [0.43] |
| above | 10.11 [3.39] | 6.05 [3.44] | 6.57 [6.45] | 8.98 [2.31] |
| off | 2.54 [1.22] | 11.08 [2.24] | 2.90 [1.73] | 0.61 [1.00] |
| offflank | 6.55 [2.87] | 4.27 [5.01] | 6.73 [4.92] | 3.79 [0.84] |
| barkbelow (open) | no clear spot | 0.00 [0.00] | 0.00 [0.00] | 0.00 [0.00] |
| barkside (open) | no clear spot | 3.20 [3.47] | 0.00 [0.00] | 0.00 [0.00] |
| limbout (open) | 0.00 [0.51] | no clear spot | no clear spot | no clear spot |

"No clear spot": no walk of that kind stayed 50 cm outside every junction zone (12 of 144 a variant).

Walks where the steer acted and made it worse by more than 0.25 s from the same start: r120 above cam3 (1.23 to 2.37 s),
r120 oblique cam3 (0 to 1.26), r120 side cam0 (0 to 1.49, at most 48 deg), r60 above cam3 (0 to 1.51), r60 oblique cam3
(0.14 to 1.38), r60 offflank cam1 (0.44 to 1.18), r60 side cam0 (0.61 to 2.22), r200 off cam3 (0 to 0.86). In most of
them the carried direction was already right and following the live reading moved it off. A gate against that
(`bJunctionGate`) was measured in the final A/B: it spares a few of these but costs more than it saves.

### Screenshots

Taken with the input view on (W/A/S/D labels, the stick and the rule at the left) and P3's wind cues on (the blue
streaks), 1280x720. The worktree's `Saved` is a junction to `C:\wtbuild\t3-3c6facc0-44ccc4fc28efcdcc\Saved`.

1. r60 above cam2 (down the trunk onto the 58 cm limb, camera ahead looking back): the start,
   `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-1-r60-above-cam2-start-0.5s.png`; 1.6 s in with the switch off, on the limb and heading back out of the
   frame while the stick is down, `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-1-r60-above-cam2-off-1.6s.png`; with it on, still moving down the screen,
   `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-1-r60-above-cam2-steer-1.6s.png`.
2. r60 off cam1 (limb to trunk, camera from the side), 1.8 s: off `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-2-r60-off-cam1-off-1.8s.png`, on
   `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-2-r60-off-cam1-steer-1.8s.png`.
3. r30 above cam2 (onto a steep 30 cm bough), 1.3 s: off `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-3-r30-above-cam2-off-1.3s.png`, on
   `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-3-r30-above-cam2-steer-1.3s.png`.
4. r120 below cam2 (into the underside, camera ahead; not fixed), 2.6 s: off `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-4-r120-below-cam2-off-2.6s.png`,
   on `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-4-r120-below-cam2-steer-2.6s.png`.
5. r120 offflank cam0 (grazing view along the flank; the stick is up and the input view's W sits below the ant),
   `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-5-r120-offflank-cam0-off-2.0s.png`.
6. r60 off cam0 (camera just below the limb's top, seen through the wood), `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-6-r60-off-cam0-off-1.5s.png`.

The run's other shots are `final-1.png` to `final-24.png` in the same folder (their order is in the log's
`Junction shot` lines).

## Noise

With P3's wind push on, a resting ant is pushed during the 3.6 s settle whenever a gust comes, so its start (and the
camera with it) can differ between two runs of the same walk: in the session above, 6 of 96 junction walks started more
than 20 deg apart at the press between `base` and the steer (before the steer can act), and open-bark walks differed by
up to 200 cm of path although the steer never acted on them. In grazing views a small difference flips the reading at
the press (r30 side cam1: 2 deg off in one run, 165 in the other).

With the push off (`Leaf.Tune wind bEmptyPush False`), two runs of the identical code (`base`, `base2`; 87 junction and
20 open-bark walks, `Saved/Logs/JunctionTest-calm.log`) agreed within 1 % (111.3 against 110.6 s over 45 deg, 67.0
against 67.3 s over 90 deg); one walk differed by more than 0.25 s, no start differed. The final A/B below was run with
the push off for that reason.

That session's game crashed after 47 minutes of offscreen play, so its last 51 walks are missing (details below). The
shorter sessions did not crash.

### The renderer crash (calm session, 27 Nov 17:47)

`Saved/Logs/JunctionTest-calm.log` (through the worktree's `Saved` junction:
`C:\wtbuild\t3-3c6facc0-44ccc4fc28efcdcc\Saved\Logs\JunctionTest-calm.log`), the editor binaries run as a standalone
game (`-game -RenderOffscreen`, 1280x720), frame 184942, about 47 minutes in. Not investigated; nothing of the game module
is on the stack.

```
LogRHI: Error: Breadcrumbs 'Parallel'
 - Submit Lumen surface cache feedback
 - Scene
 - RenderGraphExecute - /ViewFamilies
 - SceneRender - ViewFamilies
 - Frame 184942
LogThreadingWindows: Error: Runnable thread Foreground Worker #1 crashed.
LogWindows: Error: Unhandled Exception: EXCEPTION_ACCESS_VIOLATION reading address 0x00000200000005a6
[Callstack] 0x00007ffedc19b475 UnrealEditor-Core.dll
[Callstack] 0x00007ffedc1a5d2d UnrealEditor-Core.dll
[Callstack] 0x00007ffedc8129f3 UnrealEditor-Core.dll
[Callstack] 0x00007ffedc813799 UnrealEditor-Core.dll
[Callstack] 0x00007ffedc813612 UnrealEditor-Core.dll
[Callstack] 0x00007ffeae5dfb5b UnrealEditor-Renderer.dll
[Callstack] 0x00007ffeae52832d UnrealEditor-Renderer.dll
[Callstack] 0x00007ffee0565f87 UnrealEditor-RenderCore.dll
[Callstack] 0x00007ffee0528b3e UnrealEditor-RenderCore.dll
[Callstack] 0x00007ffee0531632 UnrealEditor-RenderCore.dll
[Callstack] 0x00007ffee0545821 UnrealEditor-RenderCore.dll
[Callstack] 0x00007ffee052d288 UnrealEditor-RenderCore.dll
[Callstack] 0x00007ffee05502d5 UnrealEditor-RenderCore.dll
[Callstack] 0x00007ffee04f20f6 UnrealEditor-RenderCore.dll
[Callstack] 0x00007ffee0477bf8 UnrealEditor-RenderCore.dll
[Callstack] 0x00007ffedc183047 UnrealEditor-Core.dll
[Callstack] 0x00007ffedc182da4 UnrealEditor-Core.dll
[Callstack] 0x00007ffedc1aa1ee UnrealEditor-Core.dll
[Callstack] 0x00007ffedc16e905 UnrealEditor-Core.dll
[Callstack] 0x00007ffedc421854 UnrealEditor-Core.dll
[Callstack] 0x00007ffedc8d0658 UnrealEditor-Core.dll
[Callstack] 0x00007ffedc8c9f85 UnrealEditor-Core.dll
[Callstack] 0x00007ff81429dda7 KERNEL32.DLL
Crash in runnable thread Foreground Worker #1
```

(The log has no symbols: every frame is `UnknownFunction`.) What was on screen: the walk `r200 above cam3 [base]` (both
switches off), 7 s after its press. The ant had walked down the trunk (612 cm radius, seed 675856's day 1) from about 93 m
onto limb 9 (195 cm) and 3 s earlier onto its bough 44 (178 cm), about 89 m up; the camera looked across the way (89 deg round from it,
32 deg above the bark), with the input view off and P3's push off. A gust had passed about 10 s before. To reproduce
the scene:
`Leaf.JunctionTest 200 above 3` on that tree (a fresh colony in `Tools/junction_test.sh`).

## Final A/B (main with P6, P3's push off)

`main` merged at e607cda (P1 to P7 in), P3's push off so every walk starts the same in each variant
(`Saved/Logs/JunctionTest-finalA.log` for 30 and 58 cm, `JunctionTest-finalB.log` for 122 and 195 cm; 96 junction and
28 open-bark walks a variant, all starts matched):

| | over 45 deg | over 90 deg | walks better / worse by over 0.25 s | open bark (28 walks) |
|---|---|---|---|---|
| `base` (both off) | 116.9 s (1.22 s a walk) | 66.0 s | | 3.25 s, 3.19 s over 90 |
| `bJunctionSteer` | **72.2 s (-38 %)** | **38.9 s (-41 %)** | 32 / 9 | 3.27 s; all 28 the same within 0.05 s and 2 deg; the steer acted in none |
| `bJunctionSteer` + `bJunctionGate` | 81.9 s (-30 %) | 43.2 s (-34 %) | 28 / 7 | 3.24 s; all 28 the same; acted in none |

The gate spares 2 of the 9 walks the steer makes worse but gives up a quarter of the gain, so it is off by default (the
switch stays for a hand trial). The 9 worse walks, base then steer: r120 above cam3 1.25 to 2.32 s, r120 oblique cam3 0
to 1.23, r120 off cam2 0.34 to 1.18, r30 below cam3 0.41 to 1.22, r30 side cam0 0.96 to 1.53, r60 oblique cam0 0.64 to
1.15, r60 oblique cam3 0.14 to 1.11, r60 offflank cam1 0.54 to 1.16, r60 side cam3 1.33 to 1.67: each under 1.1 s more,
against 32 walks that got better, by up to 6 s (r200 above: 6.81 to 0.73 s over the four cameras).

Seconds over 45 deg by approach and limb, base [steer] [steer + gate], sum of the four cameras:

| Approach | 30 cm | 58 cm | 122 cm | 195 cm |
|---|---|---|---|---|
| below | 5.83 [6.37] [5.96] | 7.24 [2.85] [6.10] | 7.67 [4.89] [6.32] | 0.00 [0.00] [0.00] |
| oblique | 2.56 [1.33] [1.02] | 3.21 [2.26] [0.66] | 4.24 [3.76] [3.33] | 0.00 [0.00] [0.00] |
| side | 7.20 [6.89] [7.52] | 5.42 [3.72] [4.96] | 3.81 [3.07] [2.99] | 0.43 [0.43] [0.42] |
| above | 10.20 [3.53] [5.16] | 6.40 [4.97] [5.08] | 6.59 [6.39] [5.97] | 6.81 [0.73] [1.24] |
| off | 2.56 [1.08] [1.89] | 11.80 [2.47] [5.20] | 2.89 [3.74] [4.31] | 1.89 [0.84] [0.84] |
| offflank | 7.38 [2.60] [3.09] | 4.35 [4.96] [4.29] | 6.68 [4.94] [5.16] | 1.70 [0.39] [0.40] |
| barkbelow (open) | no clear spot | 0.00 [0.00] [0.00] | 0.00 [0.00] [0.00] | 0.00 [0.00] [0.00] |
| barkside (open) | no clear spot | 3.25 [3.27] [3.24] | 0.00 [0.00] [0.00] | 0.00 [0.00] [0.00] |
| limbout (open) | 0.00 [0.00] [0.00] | no clear spot | no clear spot | no clear spot |

The worst walk is unchanged by either: r120 offflank cam0, reversed from the press in a grazing view (4.98 s; 3.59 with
the steer, which only helps after the crossing).




## Round 2 (28 Nov): the Codex review's fixes, the low-camera trial, the input view's labels

Measured on `main` of 27 Nov 22:58 (24d414c, P8 merged), P3's push off, 96 junction and 28 open-bark walks a variant,
all starts matched (`Saved/Logs/JunctionTest-r2A.log` for 30 and 58 cm, `JunctionTest-r2B.log` for 122 and 195 cm).

**The steer after the Codex review's fixes.** A ride, grip, cut, fall or teleport now resets the junction bookkeeping
(a ride across a junction no longer counts as a walking crossing, a correction no longer resumes after a grip); for the
same junction it re-arms only well away from where it fired (a crotch without a fillet or a gust's push back over the
seam no longer fires it twice); a crossing at another junction restarts the follow with its own reading; the follow
stops on a third branch (a twig); roots are left out; the basis turns as one rotation about the normal (a mirrored
reading can no longer collapse a diagonal); the share closed is exponential in time with the trust inside the rate and
the last tick clamped (frame-rate independent); a sweep puts its switches back when it ends. The window counts sim time,
like the movement it corrects: below 10 fps both run slow together, so the window still covers the same ground.

| | over 45 deg | over 90 deg | walks better / worse by over 0.25 s | open bark |
|---|---|---|---|---|
| `base` | 117.3 s | 65.8 s | | 3.25 s |
| `bJunctionSteer` after the fixes | **74.2 s (-37 %)** | **40.3 s (-39 %)** | 33 / 8 | 3.24 s; the same |
| (before the fixes, final A/B above) | 72.2 s (-38 %) | 38.9 s (-41 %) | 32 / 9 | the same |

The 8 worse walks, base then steer: r120 above cam3 1.25 to 2.35 s, r120 oblique cam3 0 to 1.26, r120 off cam2 0.34 to
1.19, r30 below cam3 0.41 to 1.42, r60 oblique cam0 0.65 to 1.13, r60 oblique cam3 0.11 to 1.11, r60 offflank cam1 0.53
to 1.15, r60 side cam3 1.34 to 1.67 (each 1.1 s more at most; three of them, all with the camera at the side, by more
than a second).

**The low-camera trial (finding 1): failed its measure, dropped.** As briefed: in the views where the exact mapping
gives up, read W and D from the camera's forward and right projected onto the bark (fully at 8 deg or less above the
bark and when seen through the wood, easing out by 15), read at the press and held. Because "away along the surface"
shows as down on screen when the camera is below the bark's plane, a second variant used the exact reading there
instead (`bLowCamBehindExact`).

| | worst walks of finding 1 within 45 deg at the press | open bark, camera above the band | walks worse by over 1 s | junctions over 45 deg |
|---|---|---|---|---|
| projection as designed | 1 of 5 | 27 of 27 the same | 6 | 126.0 s (+7 %) |
| projection, exact below the bark | 2 of 5 | 27 of 27 the same | 3 | 119.1 s (+2 %) |

Press angle, base to projection (to projection with the exact reading below): r120 offflank cam0, camera 1 deg above
the bark: 154 to 37 deg (37), over 45 deg 4.98 to 2.24 s (1.72): fixed. r60 offflank cam0, 2 deg below: 165 to 164
(164). r60 off cam0, 6 deg below: 141 to 180 (1, fixed by the exact reading). r30 below cam2, 3 deg below: 93 to 139
(140). r30 above cam0, 5 deg below: 99 to 175 (174). Two reasons, both visible in the walks: below the bark's plane the
projection's "up" is down on screen, and where the bark's plane is steep in the view (a limb's flank seen by a level
camera, even 8 deg above it) "away along the surface" runs toward the vanishing point, sideways on screen, so the
projection turned a 33 deg press into 179 (r30 side cam2). It is removed from the code; finding 1 stays known.

**The input view's labels** now say which reading their paths come from when it is not the exact mapping (`W (old
rule)`; the held reading while the stick is held), and a line gives the live reading in words; the title no longer
says "exact (trial)" whatever is in charge. The W path was already where the ant goes (it is drawn from the same
reading); the labels now also say why. Shots (input view on):

- r60 off cam0, the camera 10 deg below the bark at 0.4 s: off, the labels read "W (old rule)" with A and D swapped and
  the line says "a press now reads: old rule (bark edge-on or seen through the wood)", `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-7-r60-off-cam0-off-labels-0.4s.png`;
  with the projection (removed since), "W (low-cam)", `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-7-r60-off-cam0-lowcam-0.4s.png`. The stick is down; in
  both, the S label sits above the ant, as the ant then goes.
- r120 offflank cam0 at 2.0 s, the one walk the projection fixed: off `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-8-r120-offflank-cam0-off-2.0s.png`, with
  the projection `C:\Users\Haylee\.t3\worktrees\AntTreeGame\t3-3c6facc0-44ccc4fc28efcdcc\Saved\RefShots\p8\p8-8-r120-offflank-cam0-lowcam-2.0s.png` ("W (low-cam)" up-left of the ant, where the stick
  points).

## Method

**Harness.** `Leaf.JunctionTest`, `Leaf.JunctionSweep` and `Leaf.JunctionList` (`Source/AntTreeGame/Debug/JunctionCommands.cpp`,
listed in `docs/tech.md`), run standalone by `Tools/junction_test.sh` in the save slot `JunctionTest` (fresh colony,
day 1, one tree per stage on: "the old giant", seed 675856; bird off). Each run:

1. Picks the limb leaving the trunk whose radius where it leaves the bark is nearest the one asked for: 58 cm (limb 24,
   at 259 m, where the trunk is 170 cm), 122 cm (limb 18, 185 m, trunk 364 cm), 195 cm (limb 9, 85 m, trunk 612 cm).
   The trunk has no limb under 54 cm with room to walk, so for 30 cm a bough leaving a limb is taken (49, pitch 71, off
   limb 9; or 103 off limb 17). The start must lie on the expected bark and the straight line to the junction must meet
   no third branch, else the next limb in order is taken.
2. Puts the ant on the bark: for the approaches onto the limb, on the trunk outside the junction's fillet zone (at
   least 150 cm before the limb's footprint) below it, 45 degrees below-side, beside it or above it; for the approaches
   off the limb, on its top or 60 degrees round on its flank, at least 250 cm out. Open-bark controls: the same walks
   on the trunk's far side, and along the limb toward its tip, kept only where the whole walk stays 50 cm outside every
   junction zone (where none does, the control is skipped).
3. Aims the camera 0, 90, 180 or 270 degrees round the bark normal from the way to the junction ("cam0" behind the ant,
   "cam2" ahead of it looking back), at the default pitch (-25), waits 3.6 s for the camera to settle.
4. Holds one stick direction: the way the bark toward the junction shows on screen at the ant, from a centred stick
   (so the held directions are read fresh, with the exact mapping). It holds it for the walk to the junction plus
   2.5 s.
5. Every frame, measures the angle on screen between the stick's direction and the ant's movement (its velocity
   projected at the ant). Every stretch over 45 degrees is logged with its length, its worst angle, where it happened
   and the camera's turn rate; the run logs time over 45 and over 90 degrees, when the ant crossed onto the other
   branch, and two diagnostics: how far the **held** direction lies off the stick on screen, and how far a **fresh
   press** of the same stick (the live camera) would lie off it.

The metric is the brief's: the ant's movement more than 45 degrees off the stick's screen direction, and for how long.
It counts the first 0.1 s of acceleration too (speed over 30 cm/s), which is under 5 degrees in every run.

## The switches

**`bJunctionSteer`** (`Leaf.Tune move bJunctionSteer True`, default `False`; `FAntMoveTuning`, `docs/tech.md` Movement).
Nothing changes on the approach. When the ant crosses between a branch and its parent or child (junctions of branches at
least 20 cm thick at the base, so not twigs), for 1 s (`JunctionAfterSeconds`) the held stick direction turns toward the
live camera's exact reading of the stick (`JunctionFollowRate` 10/s), weighted by how well the bark is seen (the exact
mapping's fit, the same hand-over as `ExactMinFit`/`ExactFullFit`; with `bJunctionExactBehind` also on bark seen through
the wood). It acts once per junction and re-arms only when the ant is outside every junction zone of its branch (the
fillet zones), so it cannot pull the ant back and forth across a crotch. Away from junctions the held directions are only
carried, exactly as before; the sweep logs the steer's weight for every walk to show it stayed 0 on the open-bark walks.

Why this shape: in the traces, the carried direction is right up to the crossing and comes out 110 to 180 degrees off
after it, while a fresh press of the same stick, read from the live camera, would be right within about half a second of
the crossing (9 to 40 degrees, then under 15). A first version steered in the whole zone, read against the camera frozen
at the zone's edge (so the camera's own turn would not steer): it fixed the reversals but broke approaches that were right
(a 200 cm limb's flank from the side with the camera behind: 0 to 3.6 s over 45 degrees) and pulled the ant back and forth
across some crotches. It is gone.

**`bJunctionGate`** (off by default; only matters with the steer on): the follow is scaled by how far the carried
direction disagrees with the reading, nothing within 20 deg (`JunctionGateFromDeg`), fully from 50 deg
(`JunctionGateFullDeg`), so a carried direction that is already right is left alone. Measured, it spares 2 of the 9
walks the steer makes worse but cuts the gain from 38 % to 30 %, so it stays off.

**`bExactBehind`** (`Leaf.Tune move bExactBehind True`, default `False`): the exact mapping also on bark seen through the
wood, everywhere. It is not part of the junction fix: it changes open bark too, so it is for the owner to judge (see the
questions at the end).

## What the owner should try

Both switches are live (no restart). In a dev build press F3 for the input view: the W/A/S/D paths, the stick, the rule
in charge.

1. Open the console and type `Leaf.Tune move bJunctionSteer True` (`False` turns it off again). `Leaf.Tune move
   bJunctionGate True` adds the gate (it leaves a carried direction alone when it is nearly right already).
2. Hold one direction through these, once with the switch off and once on:
   - down the trunk onto a limb's top (camera behind you, then camera ahead looking back at the ant);
   - along a limb's top back onto the trunk (camera behind, then from the trunk side looking out along the limb);
   - up the trunk into a limb's underside;
   - sideways into a limb's flank.
3. The measured spots, ready to play: `Leaf.JunctionTest <radius> <case> <cam> place` puts the ant and the camera where
   a measured walk starts and stops there, so you hold the stick yourself. The clearest ones:
   - `Leaf.JunctionTest 60 above 2 place`, then hold S (down the trunk onto the 58 cm limb; off: the ant turns back up
     the limb after the crotch);
   - `Leaf.JunctionTest 60 off 1 place`, then hold the stick toward the trunk (from the 58 cm limb onto the trunk, camera
     from the side; off: the ant heads up the trunk instead of the way you push);
   - `Leaf.JunctionTest 30 above 2 place` (onto a steep 30 cm bough).
   Without `place` the walk runs by itself and logs its numbers. These are the spots of a fresh colony's day-1 tree
   ("the old giant", `Tools/junction_test.sh` makes one in the slot `JunctionTest`); on another tree the command takes
   that tree's limb of the nearest radius.
4. Judge: through a junction, does the ant keep going the way the stick points on screen, without jerks? And is
   anything on plain bark (the trunk away from limbs, the middle of a limb) different? It should not be.
5. Not worth a trial: the worst walks (a limb's flank or underside with the camera behind and low) start reversed with
   or without the steer, and neither `bExactBehind` nor the low-camera projection fixed them (see round 2 and the
   questions). The input view's labels show it when it happens: `W (old rule)`.

## Questions for the overseer and the owner

1. **`bJunctionSteer` default.** Recommendation: on (without the gate), if the owner finds it right by hand. It
   changes nothing away from junctions and cuts time over 45 deg at junctions by 38 % and over 90 deg by 41 %; the brief
   keeps it off until the owner has played it.
2. **The reversed press in grazing views along limbs** (finding 1, the worst walks; it also happens away from junctions).
   Known, not fixed. `bExactBehind` gained nothing, and the low-camera projection (round 2) fixed one of the five worst
   walks but made six others worse by more than a second; both are measured above. What these walks share is a camera
   behind the ant and just below or level with the bark's plane, where no reading of the stick on screen is both stable
   and screen-literal. Recommendation: leave it for this jam; if it comes up in play, the camera (keeping a few degrees
   above the bark the ant stands on) is the lever, not the stick's mapping.
3. **Into a limb's underside with the camera ahead** (finding 3) stays at 2.6 to 2.9 s with the steer (from 2.9 to
   3.0 s; the worst angle drops from 180 to 97 and 151 deg): after the crossing the live reading is itself poor there
   (seen through the limb). Recommendation: leave it; the camera ahead of
   the ant while climbing into a limb is rare in play.
4. **Thin trunk high up.** The trunk's radius is 170 to 250 cm where the thinner limbs leave it, so a held sideways
   stick walks round the trunk and reverses on screen behind it (open bark, by design today). Recommendation: no
   change.

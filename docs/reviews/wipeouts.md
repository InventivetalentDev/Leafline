# Gust wipe-outs in the multi-seed auto20 (baseline 26c67cc)

Diagnosis for the overseer (agent "wipeout", 27 Nov). No gameplay change. The only new code is a debug trace, `Leaf.WipeoutLog` (a console variable, off by default, reads only).

**Data.** The seeds agent's six baseline runs: `auto20` (20 days, 3 lines a day, harvest skipped, buying upgrades) on base seeds 1112, 1, 2, 3, 4 and 5, build 26c67cc. The logs are now at `D:\UnrealProjects\wt\build\t3-16957815-f0f991a0d649069b\Saved\RefShots\seeds\base-26c67cc\auto20-s<seed>.log`. A wipe-out day is defined as in the seeds summary: recruits lost at least 5 pieces to the wind and more than they brought home. That gives 22 days:

- seed 1: days 4, 5, 19
- seed 2: days 8, 10
- seed 3: days 5, 9, 16, 18, 20
- seed 4: days 3, 11, 18, 20
- seed 5: days 1, 6, 11, 13, 15, 17
- seed 1112: days 16, 18

**Instrumented rerun.** The baseline logs do not say where on a route a piece was lost, so one seed was rerun with the trace on. Main asked for one confirming run instead of six. The build was commit 26c67cc plus the trace (local branch `wipeout-base-trace`, not for merging), built in this worktree. The command line was the seeds agent's seed-5 line plus `Leaf.WipeoutLog 1`. The traced run matches the baseline on all 20 days (haul, pieces home, pieces lost), so the trace changes nothing. Seed 5 was chosen because it has the most wipe-out days (6) and they fall on all three trees. The trace log is `D:\UnrealProjects\wt\build\t3-e28c39b6-f99f3eca556e64c2\Saved\Logs\Wipeout-auto20-s5.log`. The baseline checkout was not touched. The other five seeds take about 5 minutes each with the same build if they are wanted. The trace committed on this branch is the same code on main's tree, where it also honours shelter knots; it compiles on main.

## Answers

**a. Does AutoPlay cut pieces the arc calls risky or too big? Yes, and every wipe-out comes from a "too big" cut.** AutoPlay draws one size a day between 0.3 and 0.95 and uses it for all three scouts. It never looks at the arc.

- Over the 120 baseline days the arc would have called that size "too big" on 58 days, "risky" on 56 and "safe" on 6.
- All 22 wipe-out days are "too big" days.
- All 309 recruit pieces lost to the wind are from "too big" days, and so are all 93 scout pieces blown off.
- On the 62 risky and safe days, 482 recruit pieces went home and none was lost.

So the wipe-outs are the test's own doing: a player who never cuts in the red can never lose a piece to the wind.

**b. Are pieces the arc calls safe ever wiped out? No. It cannot happen, and it never did.** The arc does not judge the spot where the ant cuts, or any spot. Its ratio is the piece's force over hold in a full gust on fully exposed bark (exposure 1). That is the worst any point on any route can be, so the label is an upper bound for every stretch of every trail. In the code, the force over hold a piece feels anywhere is strength × exposure × R. That is never more than R, the label's own number. In the data, 0 of 482 pieces were lost on risky or safe days. On seed 5's risky days, routes had bark at exposure 0.96 to 0.99, yet the worst force over hold any laden ant met was 0.84, on day 10, where R was 0.88.

The suspected bug (the label judging the cut spot rather than the worst stretch) does not exist. What does exist is the opposite weakness: "too big" covers both outcomes. On seed 5, day 19 (R 1.01) lost 0 of 10 pieces and day 17 (R 1.08) lost 8 of 8. The difference is the route, and the route is known when the piece is cut. See the options at the end.

**c. Is the loss all-or-nothing because the test is a fixed threshold? Yes.**

- A piece is blown off when strength × exposure × R > 1 at one of its four checks a second during the rise and the hold. Nothing is random.
- AutoPlay's one size a day gives every recruit on all three lines the same R. Exposure is a fixed property of each point (apart from the wind's ±8° wander), and the strength is the same for every ant.
- So every recruit on a stretch where exposure > 1/R is lost if it is there once the strength passes 1/(exposure × R). That happens in the last 0.2 to 0.6 s of the 1.2 s rise and lasts through the whole hold. Every recruit off such a stretch is untouched.
- AutoPlay's three lines usually climb the same side of the trunk to the same limb, and its recruits leave 1.5 s apart at the same speed. A gust that catches one line catches the whole file: up to 6 pieces in one gust.
- Per gust cycle, a stretch is deadly for 3.2 to 5.7 s of a 16.9 to 21.4 s cycle. The safe gap between deadly windows is 11.2 to 17.9 s on average, and down to about 10 s once the calm reaches its 4 s floor.
- Laden recruits need 12 to 15 s to cross the 22 to 32 m windward trunk climbs, and 25 to 27 s for the 59 m climb on seed 5 day 17.
- Day 17: 0 of 8 got through the climb. Days 13 and 15: 1 of the 15 recruits that reached the climb got through it, and it was then lost on the trunk's foot below. Day 1, the first day on a tree with 9 to 15 s calms: 2 of 5 got through, both in calm.
- The second kind of loss is at the leaves: 11 of seed 5's 42 lost pieces. A recruit stands still while it cuts. If the cut finishes during a deadly window on windward bark, the piece is gone within 0.1 to 1.6 s.

**Main's added question: what "risky" means.** "Risky" is the band 0.6 ≤ R < 1. Nothing in the game's wind can take a risky piece, whatever the route, exposure, day or gust. Only the bird (any size, from bird days on) and the 420 s rescue can take one, and they take safe pieces just the same. Details and numbers are in their own section below.

## How the label and the blow-off are computed

**The cut arc label** (`ALeaflineHUD::DrawCutArc`; the same on main):

```
R = AWindSystem::PredictRiskRatio(DiameterForSize(size), GripMultiplier)
  = PeakForce(day) * (BodyArea + (D / FragmentAreaDiameter)^2) / (BaseGrip * GripMultiplier)
  = PeakForce * (1 + (D / 40)^2) / Grip            with D = 30 + 70 * size cm
R >= 1                    "Too big: gusts blow it off exposed bark"   (red)
0.6 <= R < 1 (RiskyRatio) "Getting big: risky in gusts"               (amber)
R < 0.6                   "Good size: safe in gusts"                  (green)
```

Position is not an input. The design (design.md: "safe, risky, will be blown off in a full gust on an exposed route") and tech.md ("using today's full gust strength and an exposure of 1") say the same.

**The blow-off test** (`AAntPawn::UpdateWind`) applies to recruits and to scouts walking home alike. It runs every 0.25 sim s while the gust is `Rising` or `Holding`, never in `Falling`:

```
Force / Hold = Strength * PeakForce * Exposure * (1 + (D/40)^2) / Grip  =  Strength * Exposure * R
```

- **Strength** is at most 1. The hold runs at 0.94 to 1.00 × the gust peak. The peak is 1 because `TriggerGust` clamps to 1 and is not called in a skipped harvest.
- **Exposure** is `Facing × Open`, at most 1. Facing is 1 square into the wind, 0.5 on the top of a level branch and 0 on the lee face. Open is 0.25 where bark lies within 4 m upwind. Exposure is 0 in a knot on main.
- **Recruits** carry the line's template (the scout's cut size), use the same grip multiplier as the label (`ULeaflineGameInstance::GetGripMultiplier`), and never grip.

**AutoPlay** (`Leaf.AutoPlay`, `LineDebugCommands.cpp`) draws one size a day, `FRandRange(0.3, 0.95)` seeded from `seed + 31 * day`, for all three scouts. Its test walks (`BuildTestWalk`) cross the ground, turn round the trunk's foot, climb straight up the side that the leaf's limb leaves from, then run along the top of each branch. On a level branch top the exposure is 0.5, so a piece needs R above 2 to be lost there; the largest R in the 120 days is 1.73. The trunk's vertical bark reaches exposure 1 on the side that faces the wind. Whether a day's climb is deadly therefore depends on the angle θ between that side and the wind: exposure 0.5 + 0.5 cos θ > 1/R. That means θ < 48° for R 1.2 and θ < 70° for R 1.5.

## a. AutoPlay's cuts by label (120 baseline days)

| cut arc | days | wipe-out days | recruit pieces home | recruit pieces lost | scout pieces blown off |
|---|---|---|---|---|---|
| safe (R < 0.6) | 6 | 0 | 75 | 0 | 0 |
| risky (0.6 to 1) | 56 | 0 | 407 | 0 | 0 |
| too big (R ≥ 1) | 58 | 22 | 298 | 309 | 93 |

The chance of a wipe-out rises with R among the "too big" days:

| R | days | wipe-out days | pieces home / lost |
|---|---|---|---|
| 1.0 to 1.1 | 14 | 1 | 134 / 26 |
| 1.1 to 1.2 | 15 | 5 | 69 / 79 |
| 1.2 to 1.3 | 10 | 4 | 47 / 61 |
| 1.3 to 1.4 | 8 | 4 | 31 / 39 |
| 1.4 to 1.5 | 5 | 5 | 0 / 57 |
| 1.5 to 1.8 | 6 | 3 | 17 / 47 |

The largest size the arc does not call "too big" was 0.48 to 0.82 depending on the day, and the largest "safe" size 0.18 to 0.47. AutoPlay's draw went up to 0.95.

## The 22 wipe-out days (from the baseline logs)

R is the cut arc's ratio for the day's size. "Exposure where lost" is the range over that day's blow-off lines. "Lost in rise / hold" is the gust phase of each loss.

| seed | day | tree / day on it | size (cm) | peak force | grip | R | cut arc | haul | recruit pieces home / lost | lost on line 1 / 2 / 3 | exposure where lost | gusts that took pieces (most in one) | lost in rise / hold | scouts lost | mean calm / hold (s) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 4 | 1 / 4 | 0.63 (74) | 0.26 | 1.00 | 1.15 | too big | 28.9 | 5 / 7 | 0 / 2 / 5 | 0.87 to 0.99 | 5 (3) | 1 / 6 | 2 of 3 | 8.2 / 4.5 |
| 1 | 5 | 1 / 5 | 0.90 (93) | 0.27 | 1.25 | 1.38 | too big | 12.3 | 2 / 10 | 0 / 4 / 6 | 0.73 to 0.98 | 5 (3) | 4 / 6 | 3 of 3 | 7.0 / 4.8 |
| 1 | 19 | 3 / 9 | 0.85 (90) | 0.46 | 2.15 | 1.29 | too big | 0.0 | 0 / 17 | 3 / 7 / 7 | 0.80 to 0.99 | 7 (4) | 8 / 9 | 3 of 3 | 4.0 / 6.5 |
| 2 | 8 | 2 / 3 | 0.94 (96) | 0.30 | 1.50 | 1.35 | too big | 9.8 | 1 / 6 | 1 / 4 / 1 | 0.81 to 0.99 | 5 (2) | 3 / 3 | 3 of 3 | 9.3 / 4.1 |
| 2 | 10 | 2 / 5 | 0.83 (88) | 0.33 | 1.50 | 1.29 | too big | 0.0 | 0 / 6 | 0 / 3 / 3 | 0.84 to 1.00 | 3 (3) | 5 / 1 | 3 of 3 | 7.2 / 4.8 |
| 3 | 5 | 1 / 5 | 0.94 (96) | 0.27 | 1.25 | 1.45 | too big | 0.0 | 0 / 12 | 5 / 3 / 4 | 0.72 to 0.95 | 5 (4) | 6 / 6 | 3 of 3 | 7.5 / 4.7 |
| 3 | 9 | 2 / 3 | 0.88 (92) | 0.30 | 1.50 | 1.25 | too big | 42.2 | 5 / 7 | 0 / 2 / 5 | 0.86 to 0.99 | 5 (2) | 2 / 5 | 3 of 3 | 9.4 / 4.0 |
| 3 | 16 | 3 / 7 | 0.93 (95) | 0.42 | 1.80 | 1.55 | too big | 0.0 | 0 / 12 | 4 / 2 / 6 | 0.66 to 0.94 | 6 (4) | 6 / 6 | 3 of 3 | 4.3 / 5.6 |
| 3 | 18 | 3 / 9 | 0.82 (87) | 0.46 | 1.80 | 1.48 | too big | 37.1 | 0 / 15 | 1 / 7 / 7 | 0.69 to 0.99 | 3 (6) | 3 / 12 | 0 of 3 | 4.1 / 6.4 |
| 3 | 20 | 3 / 11 | 0.71 (80) | 0.49 | 2.15 | 1.13 | too big | 0.0 | 0 / 18 | 2 / 8 / 8 | 0.87 to 1.00 | 5 (6) | 8 / 10 | 3 of 3 | 4.0 / 7.2 |
| 4 | 3 | 1 / 3 | 0.90 (93) | 0.25 | 1.00 | 1.60 | too big | 0.0 | 0 / 7 | 1 / 3 / 3 | 0.66 to 0.98 | 4 (3) | 3 / 4 | 3 of 3 | 8.9 / 3.9 |
| 4 | 11 | 3 / 3 | 0.91 (94) | 0.34 | 1.50 | 1.47 | too big | 0.0 | 0 / 7 | 1 / 1 / 5 | 0.68 to 0.90 | 3 (4) | 3 / 4 | 3 of 3 | 9.5 / 4.2 |
| 4 | 18 | 3 / 10 | 0.86 (90) | 0.47 | 1.80 | 1.59 | too big | 0.0 | 0 / 11 | 3 / 5 / 3 | 0.64 to 0.98 | 4 (4) | 2 / 8 | 3 of 3 | 4.0 / 6.9 |
| 4 | 20 | 3 / 12 | 0.75 (82) | 0.51 | 1.80 | 1.49 | too big | 0.0 | 0 / 18 | 6 / 6 / 6 | 0.69 to 1.00 | 7 (5) | 6 / 12 | 3 of 3 | 4.0 / 7.7 |
| 5 | 1 | 1 / 1 | 0.77 (84) | 0.22 | 1.00 | 1.19 | too big | 4.7 | 1 / 5 | 0 / 4 / 1 | 0.90 to 0.95 | 4 (2) | 4 / 1 | 3 of 3 | 12.0 / 3.1 |
| 5 | 6 | 1 / 6 | 0.82 (87) | 0.29 | 1.25 | 1.34 | too big | 37.6 | 4 / 7 | 2 / 4 / 1 | 0.81 to 0.96 | 5 (2) | 1 / 6 | 1 of 3 | 6.0 / 5.2 |
| 5 | 11 | 2 / 3 | 0.95 (96) | 0.30 | 1.50 | 1.36 | too big | 37.4 | 4 / 5 | 1 / 0 / 4 | 0.76 to 0.95 | 3 (2) | 2 / 3 | 3 of 3 | 10.0 / 4.2 |
| 5 | 13 | 3 / 2 | 0.91 (94) | 0.33 | 1.50 | 1.43 | too big | 0.0 | 0 / 5 | 1 / 1 / 3 | 0.83 to 1.00 | 2 (4) | 4 / 1 | 3 of 3 | 10.4 / 4.0 |
| 5 | 15 | 3 / 4 | 0.80 (86) | 0.36 | 1.80 | 1.12 | too big | 0.0 | 0 / 12 | 2 / 5 / 5 | 0.90 to 0.94 | 4 (4) | 9 / 3 | 3 of 3 | 8.2 / 4.2 |
| 5 | 17 | 3 / 6 | 0.69 (78) | 0.40 | 1.80 | 1.07 | too big | 0.0 | 0 / 8 | 0 / 4 / 4 | 1.00 to 1.00 | 2 (4) | 8 / 0 | 3 of 3 | 5.3 / 5.5 |
| 1112 | 16 | 3 / 8 | 0.86 (90) | 0.44 | 2.15 | 1.25 | too big | 0.0 | 0 / 13 | 1 / 5 / 7 | 0.82 to 1.00 | 5 (5) | 9 / 4 | 3 of 3 | 4.4 / 6.0 |
| 1112 | 18 | 3 / 10 | 0.75 (82) | 0.47 | 2.15 | 1.15 | too big | 0.0 | 0 / 18 | 7 / 4 / 7 | 0.88 to 1.00 | 7 (4) | 7 / 11 | 3 of 3 | 4.0 / 6.6 |

Over the 22 days: 22 recruit pieces home and 226 lost; 99 gusts took pieces; 104 losses fell in the rise and 121 in the hold (one more was logged as the hold ended); 60 of 66 scouts were blown off on their way home. All 402 wind blow-offs in the 120 days (309 recruits, 93 scouts) were at an exposure at or above that day's 1/R. The closest logged force 2.15 against a hold of 2.15, which is within the logs' rounding.

## Where the pieces went: seed 5, traced, per line

Each day's size, and therefore R, is the same on all three lines:

| day | tree / day on it | size (cm) | peak force | grip | R | blown off where exposure > | mean cycle (calm, shortest calm, hold) | recruits home / lost |
|---|---|---|---|---|---|---|---|---|
| 1 | 1 / 1 | 0.77 (84) | 0.220 | 1.00 | 1.18 | 0.84 | 21.4 s (12.0, 9.1, 3.2) | 1 / 5 |
| 6 | 1 / 6 | 0.82 (88) | 0.286 | 1.25 | 1.33 | 0.75 | 17.2 s (5.8, 4.0, 5.2) | 4 / 7 |
| 11 | 2 / 3 | 0.95 (96) | 0.296 | 1.50 | 1.34 | 0.75 | 20.3 s (10.0, 7.9, 4.2) | 4 / 5 |
| 13 | 3 / 2 | 0.91 (94) | 0.326 | 1.50 | 1.41 | 0.71 | 20.6 s (10.6, 8.3, 3.8) | 0 / 5 |
| 15 | 3 / 4 | 0.80 (86) | 0.363 | 1.80 | 1.14 | 0.88 | 18.6 s (8.2, 5.7, 4.2) | 0 / 12 |
| 17 | 3 / 6 | 0.69 (78) | 0.400 | 1.80 | 1.08 | 0.93 | 16.9 s (5.3, 4.0, 5.4) | 0 / 8 |

How to read the per-line table:

- **Worst exposure** is measured along the line's route for the day's wind, with the place it occurs.
- **Full-gust force vs hold** is at that worst point.
- **Exposed** means a stretch where exposure × R > 1, so a full gust blows the piece off. The table gives the longest such stretch and the total over the route.
- **Lost** splits the line's lost recruit pieces by place: the trunk climb (including its foot), the last 5 m at the leaves, or elsewhere.
- **Crossed alive** counts recruits that got through the whole longest stretch; in brackets, how many of them did it in calm.
- **Timing** compares the laden recruits' time to cross that stretch with the safe gap between its deadly windows, then gives how long it is deadly per cycle.

| day | line | route | worst exposure: value at m from nest / m to the cut, height, part, facing from upwind | full-gust force vs hold there | longest exposed stretch; all exposed | recruit pieces lost: trunk / leaves / elsewhere | crossed alive (in calm) | to cross it vs safe gap; deadly per cycle |
|---|---|---|---|---|---|---|---|---|
| 1 | 1 | 58 m | 1.00 at 56.6 / 1.4 m, 32 m, twig, 2° | 1.19 vs 1.00 | 17.4 to 39.8 m (22.4 m, 4 to 26 m high, trunk, E up to 0.96); 32.8 m | 0 / 0 / 0 | 0 (0) | no laden recruit; gap 17.9 s; 3.5 s |
| 1 | 2 | 59 m | 0.94 at 5.6 / 53.4 m, 0 m, trunk, 28° | 1.12 vs 1.00 | 17.4 to 39.8 m (22.4 m, 4 to 26 m high, trunk, E up to 0.96); 32.6 m | 4 / 0 / 0 | 2 (2) | 12.0 s vs 17.9 s; 3.5 s |
| 1 | 3 | 62 m | 0.94 at 5.6 / 56.2 m, 0 m, trunk, 28° | 1.12 vs 1.00 | 17.4 to 39.8 m (22.4 m, 4 to 26 m high, trunk, E up to 0.96); 32.8 m | 0 / 1 / 0 | 0 (0) | no laden recruit; gap 17.9 s; 3.5 s |
| 6 | 1 | 79 m | 0.92 at 73.7 / 5.1 m, 50 m, bough, 33° | 1.54 vs 1.25 | 72.4 to 78.8 m (6.4 m, 49 to 54 m high, bough, E up to 0.94); 7.6 m | 0 / 2 / 0 | 1 (1) | 3.1 s vs 11.6 s; 5.6 s |
| 6 | 2 | 82 m | 0.93 at 80.2 / 1.9 m, 56 m, bough, 31° | 1.55 vs 1.25 | 72.4 to 80.8 m (8.4 m, 49 to 56 m high, bough, E up to 0.95); 9.6 m | 0 / 4 / 0 | 2 (2) | 3.9 s vs 11.5 s; 5.6 s |
| 6 | 3 | 97 m | 0.84 at 73.0 / 24.2 m, 49 m, bough, 47° | 1.40 vs 1.25 | 72.3 to 73.4 m (1.1 m, 49 m high, bough, E up to 0.85); 3.7 m | 0 / 0 / 1 | 0 (0) | 0.5 s vs 11.7 s; 5.5 s |
| 11 | 1 | 101 m | 0.97 at 97.2 / 3.8 m, 38 m, limb, 21° | 1.94 vs 1.50 | 5.7 to 15.7 m (10.0 m, 0 to 3 m high, trunk foot, E up to 0.95); 15.2 m | 0 / 1 / 0 | 1 (1) | 4.4 s vs 15.7 s; 4.6 s |
| 11 | 2 | 105 m | 0.99 at 100.7 / 4.7 m, 38 m, twig, 11° | 1.98 vs 1.50 | 5.7 to 15.7 m (10.0 m, 0 to 3 m high, trunk foot, E up to 0.95); 15.6 m | 0 / 0 / 0 | 0 (0) | no laden recruit; gap 15.7 s; 4.6 s |
| 11 | 3 | 110 m | 0.99 at 104.5 / 5.3 m, 44 m, bough, 8° | 1.98 vs 1.50 | 5.7 to 15.7 m (10.0 m, 0 to 3 m high, trunk foot, E up to 0.95); 21.2 m | 1 / 1 / 2 | 3 (3) | 4.4 s vs 15.7 s; 4.6 s |
| 13 | 1 | 60 m | 1.00 at 60.0 / 0.0 m, 39 m, twig, 4° | 2.13 vs 1.50 | 14.4 to 46.3 m (31.9 m, 4 to 32 m high, trunk, E up to 1.00); 35.6 m | 1 / 0 / 0 | 0 (0) | 13.6 s vs 16.2 s; 4.4 s |
| 13 | 2 | 61 m | 0.99 at 43.1 / 18.2 m, 29 m, trunk, 13° | 2.11 vs 1.50 | 14.4 to 46.3 m (31.9 m, 4 to 32 m high, trunk, E up to 1.00); 35.4 m | 1 / 0 / 0 | 0 (0) | 13.5 s vs 16.2 s; 4.4 s |
| 13 | 3 | 66 m | 0.99 at 43.1 / 22.9 m, 29 m, trunk, 13° | 2.11 vs 1.50 | 14.4 to 46.3 m (31.9 m, 4 to 32 m high, trunk, E up to 1.00); 35.4 m | 2 / 1 / 0 | 0 (0) | 15.0 s vs 16.2 s; 4.4 s |
| 15 | 1 | 67 m | 0.97 at 43.3 / 23.5 m, 29 m, trunk, 21° | 1.98 vs 1.80 | 16.0 to 45.4 m (29.3 m, 4 to 31 m high, trunk, E up to 0.99); 33.5 m | 2 / 0 / 0 | 1 (1) | 12.0 s vs 14.1 s; 4.5 s |
| 15 | 2 | 71 m | 0.97 at 43.3 / 27.6 m, 29 m, trunk, 21° | 1.98 vs 1.80 | 16.0 to 45.4 m (29.3 m, 4 to 31 m high, trunk, E up to 0.99); 33.5 m | 5 / 0 / 0 | 0 (0) | 12.6 s vs 14.1 s; 4.5 s |
| 15 | 3 | 72 m | 0.97 at 43.3 / 28.4 m, 29 m, trunk, 21° | 1.98 vs 1.80 | 16.0 to 45.4 m (29.3 m, 4 to 31 m high, trunk, E up to 0.99); 33.5 m | 4 / 1 / 0 | 0 (0) | 12.5 s vs 14.1 s; 4.5 s |
| 17 | 1 | 78 m | 0.98 at 58.6 / 19.2 m, 38 m, bough, 17° | 1.88 vs 1.80 | 5.9 to 12.9 m (6.9 m, 1 to 4 m high, trunk foot, E up to 0.96); 7.1 m | 0 / 0 / 0 | 0 (0) | no laden recruit; gap 13.7 s; 3.2 s |
| 17 | 2 | 79 m | 1.00 at 63.4 / 15.2 m, 58 m, trunk, 5° | 1.92 vs 1.80 | 5.9 to 65.3 m (59.4 m, 1 to 59 m high, trunk, E up to 1.00); 59.4 m | 4 / 0 / 0 | 0 (0) | 26.9 s vs 11.2 s; 5.7 s |
| 17 | 3 | 80 m | 1.00 at 63.4 / 17.0 m, 58 m, trunk, 5° | 1.92 vs 1.80 | 5.9 to 65.3 m (59.4 m, 1 to 59 m high, trunk, E up to 1.00); 59.4 m | 4 / 0 / 0 | 0 (0) | 25.0 s vs 11.2 s; 5.7 s |

The 42 lost recruit pieces by place: 28 on the trunk climb or its foot, 11 in the last 5 m at the leaves, and 3 on exposed limb or bough stretches. Scouts walking home met the same rule: 16 of the 18 scouts were blown off on these six days, at exposures of 0.75 to 0.99.

All three lines of a day share the same trunk climb, because AutoPlay picks the lowest leaves left, which hang from the same low limb, and its walks climb the limb's side of the trunk. The cut spot's own exposure ranged from 0.00 to 1.00 and does not predict the losses. For example, on day 15 line 2 the cut spot was at 0.00, yet the line lost 5 of 5 on the trunk.

## c. How long the spot is deadly compared with the time to pass it

At exposure E with ratio R, a spot is deadly once the strength exceeds s* = 1/(E × R):

- **In the rise**, the strength climbs from 0.35 to 1 over 1.2 s (a smoothstep). The spot becomes deadly partway through, from 0.2 s before the end of the rise (s* 0.96) to 0.6 s before it (s* 0.71).
- **In the hold**, the whole hold is deadly when s* ≤ 0.94; above that, only part of it, as the strength wavers between 0.94 and 1.00 every 0.7 s.
- **The fall is never checked**, so the safe gap is fall + calm + warning + the early rise.

From `FWindTuning`, on day k on a tree:

| | per cycle |
|---|---|
| calm | max(4, U(9, 15) − 1.2 (k − 1)) s |
| warning | 3 s |
| rise | 1.2 s |
| hold | U(2.5, 4) + 0.4 (k − 1) s |
| fall | 2 s |

So the safe gap is about 15 to 21 s on a tree's first day and falls to about 10 s once the calm hits its 4 s floor (from day 6 to 11 on a tree). The deadly window grows from about 3 to about 7 s.

Laden recruits walk about 180 to 250 cm/s here: `WalkSpeed` 200 × the carry factor × `HomeSpeedScale` 1.5. Scouts walk 125 to 166 cm/s, without the scale. Against those speeds:

| seed 5 day | longest exposed stretch | recruits' time to cross it | safe gap (mean / shortest) | deadly per cycle | recruits that crossed it alive / lost on it |
|---|---|---|---|---|---|
| 1 | 22.4 m of trunk | 12.0 s | 17.9 / 15.0 s | 3.5 s | 2 (both in calm) / 3, and 1 more on the trunk's foot |
| 13 | 31.9 m of trunk | 13.5 to 15.0 s | 16.2 / 13.9 s | 4.4 s | 0 / 4 |
| 15 | 29.3 m of trunk | 12.0 to 12.6 s | 14.1 / 11.6 s | 4.5 s | 1 (then lost on the 4 m stretch below) / 10 |
| 17 | 59.4 m of trunk | 25.0 to 26.9 s | 11.2 / 9.9 s | 5.7 s | 0 / 8 |

- **When crossing takes longer than the gap** (day 17, and in practice days 13 and 15, where the gap is only a second or two longer than the climb), timing cannot save a recruit. Every one is lost, whenever it sets out.
- **When the gap is longer** (day 1, a tree's first day with 9 to 15 s calms), the outcome depends on when a recruit reaches the stretch: 2 of 6 got through.
- **Short stretches** (days 6 and 11: 1 to 10 m, 0.5 to 4.4 s to cross) were crossed 7 times, with 1 loss on them (day 6, line 3's 1.1 m of bough). Day 6 lost 6 of its 7 pieces at the leaves, where a recruit standing still to cut has no gap to hit. Day 11 lost 2 at the leaves and 3 on short stretches: the bough 6.4 m from the cut, the limb, and the trunk's foot.

The late tree-3 wipe-outs of the other seeds (days 7 to 12 on that tree: seed 1 day 19, seed 3 days 16, 18 and 20, seed 4 days 18 and 20, seed 1112 days 16 and 18) look the same in the baseline logs: mean calm 4.0 to 4.4 s, holds of 5.6 to 7.7 s, 11 to 18 pieces lost and 0 home on each. That is consistent with the same long windward climbs, but those days were not traced.

## What "risky" means (main's added question)

**The band.** The arc is amber, "Getting big: risky in gusts", for 0.6 ≤ R < 1 (`FWindTuning::RiskyRatio` 0.6), with R as above. R is the force over hold the piece would feel in a full gust on fully exposed bark today.

**What can take a risky piece:**

- **Wind, anywhere on the route: no.** The greatest force over hold possible is R × strength × exposure ≤ R < 1. The label already assumes the worst point, so a different exposure on the route than at the cut spot changes nothing. In the 120 baseline days, 0 of 407 risky pieces were lost.
- **A later day's stronger gust: no.** A piece never outlives its day. `ALineSystem::StartDay` resets lines and recruits, and the day's peak force is fixed in `AWindSystem::StartDay`. Grip upgrades are bought between days.
- **P3's push: no.** It moves only an empty controlled ant along the bark, and an empty ant is never blown off (`bEmptyNeverBlownOff`).
- **A knot: no.** Exposure in a knot is 0.
- **Gripping: no.** It multiplies the hold by 2.5.
- **The bird: yes, but not because of size.** From bird days on, during shifts only, it knocks off any laden ant that is not gripping on bark with exposure ≥ 0.6 (`LeafExposure::IsExposed`), whatever the piece's size. It takes safe pieces just as readily.
- **The rescue: yes, but not because of size.** A recruit still out after `RescueAfter` (420 s) counts its piece as lost.
- **The player's own drop** (`AAntPawn::DropCarried`, the bait action) is a choice, not a risk.

So "risky" names no wind risk that exists in the code.

**As a margin for later days.** The same size gets a new label on a later day:

- **Gust peak per day.** `PeakForce = 0.22 × GustMul(tree) × (1 + 0.06 × (day on tree − 1))`, with GustMul 1.0, 1.2 and 1.4 for trees 1 to 3. On one tree that is +6.0 % from day 1 to day 2, falling to +3.7 % from day 11 to day 12.
- **Peaks in the runs:**
  - tree 1: 0.220, 0.233, 0.246, 0.260, 0.273, 0.286, 0.299, 0.312 (days 1 to 8)
  - tree 2: 0.264, 0.280, 0.296, 0.312, 0.327
  - tree 3: 0.308, 0.326, 0.345, 0.363, 0.382, 0.400, 0.419, 0.437, 0.456, 0.474, 0.493, 0.511 (days 1 to 12)
- **A move lowers it.** Tree 2's first day (0.264) is below tree 1's day 7 (0.299).
- **Hold.** `Hold = BaseGrip 1 × Grip` (1, 1.25, 1.5, 1.8, 2.15, 2.55, 3 for levels 0 to 6), × 2.5 while gripping.
- **How fast the band is used up.** A piece at the top of the band (R 0.99) is too big the next day. One at the bottom (R 0.6) on a tree's first day needs the peak to grow 1.67-fold, which takes until about day 12 on that tree.

Band edges as piece sizes (safe below the first number, risky up to the second, too big above it):

| | Grip 0 | Grip 1 | Grip 2 | Grip 3 |
|---|---|---|---|---|
| tree 1 day 1 (0.220) | 0.32 / 0.65 | 0.46 / 0.81 | 0.58 / 0.95 | 0.70 / 1 |
| tree 1 day 8 (0.312) | 0.12 / 0.42 | 0.25 / 0.56 | 0.36 / 0.69 | 0.47 / 0.82 |
| tree 2 day 1 (0.264) | 0.22 / 0.53 | 0.35 / 0.68 | 0.46 / 0.81 | 0.58 / 0.95 |
| tree 3 day 1 (0.308) | 0.13 / 0.43 | 0.26 / 0.57 | 0.36 / 0.70 | 0.48 / 0.83 |
| tree 3 day 6 (0.400) | 0 / 0.27 | 0.11 / 0.40 | 0.21 / 0.52 | 0.32 / 0.64 |
| tree 3 day 12 (0.511) | 0 / 0.13 | 0 / 0.26 | 0.07 / 0.37 | 0.17 / 0.48 |

The smallest piece (size 0.08) has R 0.39 on day 1 at Grip 0, but 0.92 on tree 3 day 12 at Grip 1. Late on tree 3, every piece is at least risky.

## Options (for the overseer; none decided)

The overseer has already ruled out a gust cap and a change to the threshold.

1. **AutoPlay cuts only what the arc does not call too big.** For example, it could take the largest size with R < 1, or draw below it. Expected effect: no wind losses at all, by construction. In the six baseline runs that is 309 recruit pieces and 93 scout pieces. The pieces would be smaller (at most 0.48 to 0.82 instead of up to 0.95), so the net change in haul needs a run. The seeds-baseline checkout already carries a commit that does this (`aafd618`, "AutoPlay safecut").
2. **Keep AutoPlay's random sizes, but report the haul by label.** For example, the haul over days without a "too big" cut, so economy comparisons are not decided by where the 22 gust days land.
3. **Judge "too big" on the scout's own trail.** At cut time, the trail home and the day's wind direction (±8°) are known. Exposure along the trail and at the patch could be sampled as the trace does: about 1,500 exposure tests for a 60 m trail, once per cut. The arc would then turn red only where the trail has a stretch with exposure × R > 1. Expected effect on seed 5: days 5 and 19 (R 1.08 and 1.01, under 0.1 m exposed, 0 lost) would not show red, and days 13, 15 and 17 would. The label would then change with the route walked, and AutoPlay's trail is not a player's.
4. **The "risky" wording** (the overseer's call, see the section above). The amber band carries no wind risk; it only marks sizes that will be too big on a later day, or a few days later.

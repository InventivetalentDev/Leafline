# Leafline: build plan

Ordered work from an empty template to two jam submissions. Read `design.md` (what) and `tech.md` (how) first. Tick items here as they land, and add a line to `devlog.md` at each milestone.

## Clock

| Point | Time (CET) |
|---|---|
| Planning finished | Thu 12 Nov, late morning |
| **Feature freeze** | **Sat 14 Nov 23:00**, moved to Sunday by the owner |
| **Our submission deadline** | **Sun 15 Nov 23:00 at the latest** (owner, 15 Nov evening; was 22:00) |
| MegaJam hard deadline | Mon 16 Nov 02:59 |
| Game Off hard deadline | Tue 1 Dec 22:37 |

The owner playtests at the end of each milestone. M1 and M2 may both land on Thursday if quota allows; the order matters more than the day.

## Who does what

| Agent | Owns |
|---|---|
| **Main Claude session (Opus)** | The Unreal project and the editor. All gameplay C++, materials, levels, packaging. The only writer of `.uasset` and `.umap` files. |
| **Parallel Claude agents** | Jobs that never touch the editor: the Blender ant, the audio script, the dev log. Use a cheaper model for mechanical ones. |
| **Codex** | Concept and key art, an independent code review after each milestone, and self-contained C++ on a branch (save game and upgrades). Briefs in `docs/briefs/codex.md`. |
| **Fable** | Brought back only for a hard problem or a milestone review. |
| **Owner** | Playtesting and feel, the video, itch pages, joining the jams, final calls. |

Rules for parallel work:
- One writer for binary assets. Parallel agents deliver source files (`.py`, `.wav`, `.fbx`, `.png`) into `Art/` or `Tools/`; the main session imports them.
- Code branches from parallel agents touch only the files named in their brief, and are worked on in a **separate git worktree or clone**. Never switch branches in the main working tree while the editor or the main session is using it.
- Every agent follows the clean-room rule in `CLAUDE.md`.

## M0: Bootstrap

- [x] `git init`, `.gitignore` for Unreal (`Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, `.vs/`), Git LFS for `*.uasset`, `*.umap`, `*.png`, `*.jpg`, `*.wav`, `*.fbx`, `*.blend`.
- [x] Run `python3 Tools/strip_image_metadata.py` (see `docs/tools.md`) so no photo metadata is committed.
- [x] Delete the template content: `Content/Characters`, `Content/ThirdPerson`, `Content/LevelPrototyping`, `Content/Input`, and the template's external actors. Fix `DefaultEngine.ini` map and game mode entries that point at them.
- [x] Set `ProjectName=Leafline` in `DefaultGame.ini`.
- [x] Add the C++ module (`Source/AntTreeGame`, the two target files, the `Modules` entry in the `.uproject`). Enable the `ModelContextProtocol` and `ProceduralMeshComponent` plugins.
- [x] `Scripts/build_editor.bat` and `Scripts/package_win64.bat` (see `CLAUDE.md`). First successful build.
- [x] Empty level `/Game/Leafline/Maps/L_Main` with sky, sun, fog; set as default map. `LeaflineGameMode` set as default.
- [x] Editor opens, MCP server answers, a screenshot can be captured.
- [x] First commit (done). Private GitHub repo created and pushed on 2026-11-12: https://github.com/InventivetalentDev/Leafline (SSH remote `origin`). Making it public needs a fresh yes on Sunday.

**Done when:** the editor opens the empty level from a clean clone and build, and the MCP tools respond.

## M1: The pillar (tree, walking, camera)

- [x] `TreeSkeleton`: seeded trunk, limbs, boughs, twigs, root flare and roots.
- [x] `TreeField`: distance, gradient, project, march, with the ground included.
- [x] `TreeMeshBuilder` and `TreeActor`: smooth tubes, flat placeholder bark colour.
- [x] Lighting check by screenshot (see Verify in `tech.md`).
- [x] `AntPawn` with `AntMovement`: walking in any orientation, sprint, stamina.
- [x] `AntCamera`: lazy up vector, orbit, spring follow, field-based avoidance.
- [x] Input created in C++; keyboard, mouse and gamepad.
- [x] Debug commands: `Leaf.AutoMove`, `Leaf.AutoTurn`, `Leaf.Teleport`, `Leaf.NewDay`, `Leaf.DebugField`.
- [x] Minimal canvas HUD: stamina bar.

**Done when:**
- An unattended test (`Leaf.AutoMove 1` with a slow `Leaf.AutoTurn`) runs for five minutes across trunk, junctions, undersides and twig tips with no stall and projection error under 1 cm in the log.
- Circling the trunk takes 20–25 s walking.
- **The owner has played it and says the movement and camera feel right, or has listed what to change.** Do not move on to M3 with open feel problems.

## M2: The loop (cut, carry, trail, shift)

- [x] `LeafSet`: leaf placement on twigs, quads rendered with a placeholder green.
- [x] Cutting: prompt, hold to grow, bite written to the leaf, fragment attached to the ant, speed penalty.
- [x] `TrailNetwork`: path recording, ribbon rendering, riding.
- [x] Send home: unattended replay; roster; next worker spawns; camera glide.
- [x] `NestActor`: deposit on arrival.
- [x] `DayDirector`: day start, shifts, all home, recap screen, new day with a new seed.
- [x] HUD: carried load, worker pips, prompts.
- [x] **First packaged build** with `Scripts/package_win64.bat`. Run it outside the editor.

**Done when:** a full day can be played from the packaged build: three workers out, three fragments home, recap, next day on a different tree.

*Parallel jobs to start once M1 is underway: the ant mesh, audio, Codex key art.*

## M3: Wind

- [x] `WindSystem`: daily direction, gust phases (parameter collection waits for the leaf material in M5).
- [x] Exposure and the blow-off test; `Falling` and the walk home.
- [x] Grip action.
- [x] Risk colour on the cutting arc.
- [x] Leaf sway, streaks, wind audio hooked to strength.
- [x] `Leaf.Gust`.

**Done when:** a large fragment on the exposed side is blown off in a full gust; the same fragment on the sheltered side, or with grip held, survives; and both outcomes are visible in the log.

## M4: Progression

- [x] `LeaflineGameInstance`, `LeaflineSaveGame`, the five upgrades and their effects. (Good Codex branch task once the interfaces in M2 exist.)
- [x] Nest upgrade screen between days.
- [x] Colony meter, three milestones, end card, continue.
- [x] Day scaling: leafy height, gust strength and frequency.
- [x] Title and pause screens.
- [x] Codex code review of M1–M3; fixed (docs/reviews). M4 screens, audio and pause reviewed too; five fixes (docs/reviews/codex-m4-audio.md), four of them checked by reading only.

**Done when:** a fresh save can be played to the end card in about 15 minutes, and quitting and relaunching keeps the colony.

## M5: Presentation

Order by visible impact per hour:

- [x] Bark material (plates, fissures, moss). Rebuilt as `M_TreeBark`: seamless world-scale noise on a cylinder per branch, with the camera cutaway. Bark relief in field and mesh not done (cut list item 3).
- [x] Leaf material: shape, veins, backlight, bite edges, wind sway.
- [x] Lighting pass against concept image 01: sun angle per shift, volumetric shafts, fog, mild depth of field, exposure. Continued as M5d (look pass).
  - Pass 1 (Thu evening): `FLookTuning` on the day director, tunable live with `Leaf.Tune look`. Sun warmth per shift (4600/5600/3800 K), haze based at the ground, stronger shafts, sun glow in the fog. Leaves 1.5 times as dense; the distant grove has leaf crowns. Reference shots with `Tools/ref_shots.sh`. Still open: ground colour (M_Ground, needs the editor), leaves dithering near the camera, exposure.
- [x] Final ant mesh with shader gait; carried fragment mesh (placeholder disc).
- [x] Trail shader (soft-edged translucent cyan; no flow yet).
- [x] Ground material. Distant trunks with leaf crowns (scenery only).
- [x] Audio: runtime WAV loader (no import tool), all sounds hooked up. Mix not yet checked by ear. (The owner set the wind mix on 15 Nov: the calm bed about 4.5 dB lower, the gust loop without its whistle.)
- [x] Onboarding prompts for the first day; recap screen titled as the day's cut.
- [ ] Screens moved to Slate if time allows. Not done: the canvas screens ship (first item of the cut list below).
- [x] Options in the pause menu (Thu evening): mouse sensitivity, invert look, volume, graphics quality (Low to Epic; Low turns Lumen off). Keys, pad and mouse; saved in GameUserSettings.ini.
- [x] Wind readability, first pass: an arrow by the wind gauge shows which way it blows relative to the view, "Here: sheltered / partly exposed / exposed" under it, and the gust warning says to grip or get to the side away from the arrow (or that you are sheltered).
- [x] Cut sequence, first pass: sawing, a tear line on the leaf, the piece swinging onto the back.
- [x] Small moments (Thu evening): at the nest the ant walks into the entrance and sinks out of sight while its piece drops in; a banner "Worker 2 of 3 sets out" (the day's first also names the tree); when blown off, the piece flutters away on the wind instead of vanishing, and a fall camera watches from outside and above.
- [x] Fix: blown-off ants flew straight through the trunk (on the windward face the wind points into the wood) and the camera showed only bark. The fall now peels off the surface and glances off wood on the way down.
- [x] Tree character (Thu evening): day 1 is the classic tree; later days take turns as a spreading giant (longer, flatter limbs), a tall spire (taller, narrower, more and steeper limbs) and a leaning elder (lean, wobble, six roots). Every tree has one broken limb low down, a bare stub, as a landmark. The name shows in the HUD and on the recap. Walking surface checked on all four (`Leaf.MeshGap` worst 0.00 cm). `Leaf.Tune day TreeShapeOverride <0-3>` forces one.
- [x] Owner playtest 1 (Thu): all seven notes fixed (`docs/playtest-notes.md`). Bark look and the camera cutaway await the owner's verdict; leaves are not dithered yet.

**Done when:** a screenshot from play, set beside concept image 01, clearly shows the same game, and a new player reaches their first cut without being told the controls.

**Feature freeze: Saturday 23:00** (moved to Sunday by the owner). After this, only fixes.

## M5b: The line (Thu night to Fri; owner's verdict Friday evening)

Spec: `docs/briefs/the-line.md`; work split and interfaces: `docs/briefs/line-contract.md`. Tagged `pre-line` before it started; commits start with `Line:`. If the owner cuts it, `FDayTuning::bRecruits` ships off and nothing is reverted.

- [x] Lines: a scout's piece on its way home turns its loop-free route (from the cut, `BuildReturnRoute`) into a line; the patch is the walkable leaves around the cut leaf (`ATreeActor::BuildPatch`, `BuildLeafApproach`).
- [x] Recruits (`ALineSystem`): one pool from Brood, three trips each, leave 1.5 s apart, same wind test as scouts, blown-off recruits lose the trip, stripped patches send them home without using one.
- [x] Fixed-step sim: recruits, the wind clock and (in the harvest) returning scouts step in 1/120 s steps, so a skipped harvest is the same simulation.
- [x] Day end: every ant home; harvest phase at 5×, skippable; camera at the nest looking up the trunk, Tab hops to the patches.
- [x] Richer leaves (1× to 3×, paler green), patch read-out and outline before cutting.
- [x] Trail brightness by patch (replaces the age fade).
- [x] Six-level ladders, Brood as the recruit pool, two milestone sets, save version 2 with v1 migration, best day; `-LeafSlot` test slot.
- [x] Number-go-up: "+N" at the nest with a rising chime, colony counter, one row per line, recap counting up line by line.
- [x] Off switch `Leaf.Recruits 0|1`.
- [x] Codex review of the day-end state machine (7 findings, all fixed). Second pass over the later changes: 3 findings (a rescued, possessed scout could leave the player with no ant; an ant handed to the sim clock could move twice in one frame; scout rescue and the wind clock ran on real time), all fixed.
- [x] Acceptance tests (`Tools/line_test.sh`, seed 517192, day 1, pool 4 unless noted; Thu night):
  1. One line 27.3, three lines 45.5. Pass.
  2. Pool 6: the first patch ran dry with two scouts still waiting ("6 idle"), and all six recruits moved to the second line. Pass.
  3. Large pieces lose 8 to 9 of 12 recruit trips, small pieces 0. Pass. Windward versus lee routes: 9 versus 7 and 8 versus 6 lost; the direction holds but the gap is small, because the test routes run along branch tops (exposure at most 0.5) and only differ on the trunk.
  4. Economy model only (`Tools/econ_sim.py`): end card at 16.8 min with the line, 18.5 min without. Needs the owner's play.
  5. Economy model only: day hauls grow 10.1× from day 1 to the end card.
  6. Watched versus skipped harvest, day 2, three large-piece lines with losses: 19.4 both, 4 home, 8 lost. Pass.
  7. Twenty unattended days (`Leaf.AutoPlay`), twice: every day ended. Recruit cuts that missed their leaf (fallback): 144 of 341 before followers stepped onto their route when pinned, 0 of 358 after. Pass.
  8. Editor-binary standalone, 1280x720: two lines with pool 0 game thread 1.9 ms, pool 10 at work 2.5 ms, pool 10 in the 5× harvest 5.6 ms; 60 fps throughout. Pass.
  - Seen in the runs: from about day 6 the gusts (peak +15 % a day, lines over 100 m) blow off nearly every laden recruit unless Grip is high. That is the existing difficulty curve; the owner should decide whether to cap it.
- [x] Leaf colour by richness in `M_Leaf`: base colour blends toward pale young green (0.32, 0.56, 0.11) by vertex alpha × 0.9 (`Constant3Vector_4`, `Multiply_12`, `LinearInterpolate_2`). Subtle in a first look from the trunk; the owner may want it stronger.

## M5c: One tree (Fri; owner's verdict Friday evening, with the line)

Spec: `docs/briefs/one-tree.md`; work split: `docs/briefs/one-tree-contract.md`. Tagged `pre-one-tree` before it started; commits start with `Tree:`. If the owner rejects it, `FDayTuning::bOneTree` ships off and nothing is reverted. It comes before the bird, which moves to Game Off unless this is kept and finished early.

- [x] Persistent tree across days, the flag (`Leaf.OneTree`, latched at dawn), leaves that can no longer be cut (bare stalk, or bitten blade with vertex R = 0 for brown).
- [x] Saving and loading: bites and the day's routes written with the day's haul at day end, save version 3 (versions 1 and 2 load as 0 and migrate), one leaf-mesh build on load, leaf-count check.
- [x] Density by height (sparse ×12 over 55 m on tree 1, ×8 over 45 m on trees 2 and 3), stage scaling (`FDayTuning::Stages`), moves at the second and third milestones (one a day), the move card, the climb hint on each tree's first day, "Stripped. Fresh leaves are higher up.", the colony meter's "new tree" marks.
- [x] Yesterday's trails: faint, ridable, no recruits, gone after the second night and on a move.
- [x] Wind: direction turns 70–290° a day; within a stage peak force ×(1 + 6 % per day on the tree), the stage's gust multiplier on a move.
- [x] Codex review of the save and load paths and the day start: 6 findings (mid-day flag toggle, debug purchases saving mid-day haul, stale tree after switching off, reset then day end, recruits-off migration stage, debug move skipping a tree), then 3 more on the fixes (all debug paths); all fixed.
- [x] Economy numbers from the measured trees (`Tools/econ_sim.py`, `docs/economy.md`): one-tree thresholds 25 / 155 / 270 with recruits, 5 / 60 / 95 by hand. Since 15 Nov the set with recruits is 25 / 190 / 335 (recruits from day 1 and the climb curve, `RichnessHeightScale` 40).
- [x] `M_Leaf`: vertex R = 0 turns a leaf brown: `OneMinus_2` on `VertexColor_0.R` drives `LinearInterpolate_3` (base colour toward 0.20, 0.115, 0.04, `Constant3Vector_5`) and `LinearInterpolate_4` (backlight toward 0.30, 0.15, 0.035, `Constant3Vector_6`). R was unused before (G is colour variation, A richness). Wiring checked over MCP; no close-up screenshot of a brown leaf yet. Screenshots: `Saved/RefShots/tree-movecard.png` (the card over the new trunk), `tree-bare-low-bough.png` (a bare low bough on the first tree).
- [x] Package and zip from 852145d (13 Nov 11:28, `Build/inventivetalent_Leafline.zip`, 463 MB); packaged smoke test in slot `PackSmoke`: two days on a kept tree, no fatal lines.
- Acceptance tests (`Tools/tree_test.sh`, slot `TreeTest`; Fri morning):
  1. Two days, quit, relaunch: same tree (seed 675856), same 6 bites (22,620 pieces left), day 3. Pass; re-run on the final build after the review fixes: pass.
  2. Twenty scripted days (lowest leaves first, bough by bough, Brood first to level 2, save reloaded every morning): on the morning of day 4 the three lowest boughs (33.0, 35.5 and 37.5 m) had no live leaf left, and the 30–40 m band was empty. Pass.
  3. Mean height of the day's cuts on tree 1, days 1–12: 36.7, 36.7, 36.7, 46.6, 46.5, 49.5, 54.2, 57.5, 61.1, 59.1, 59.5, 59.7 m (lowest cut 32.4 m on days 1–3, 41.1 on days 4–5, then 44–59 m); on tree 2, days 1–8: 45.8, 45.8, 53.1, 53.6, 54.6, 58.5, 60.7, 63.5 m. It rises within each stage, with two dips on tree 1 (0.1 m on day 5, 2 m on day 10 after a day of high picks). Pass, with those dips.
  4. Seven days with 100 haul given each morning: milestone 1 on day 1 did not move the colony; milestone 2 on day 2 moved it to the spreading giant on day 3 (card, fresh leaves, no trails); milestone 3 on day 5 showed the end card and moved it to the tall spire on day 6; play continued there. Pass.
  5. Economy model on the measured trees (`Tools/econ_sim.py`, `Tools/tree_bands_measured.txt`): with recruits, thresholds 25 / 155 / 270, four days on tree 1, one on tree 2, end card on day 5 at 17.1 min (15.8 skipping harvests); by hand 5 / 60 / 95, four days on tree 1, end card at 18.6 min. Pass (model; needs the owner's play).
  6. Day start with a kept tree 1–2 ms, with a grown one 300–460 ms. Pass.
  7. Twenty unattended days with the save read again and the tree regrown from it before every day (`Leaf.AutoPlay 20 3 skip buy reload report`), three runs: every day ended; one run moved twice (tree 2 on day 13, the third milestone on day 20). Pass.
  8. A copy of the owner's packaged version-2 save (day 12, Grip 2, Brood 1): migrated to version 3 with day, levels and haul kept, a fresh first tree (its 89 hauled is one milestone), and the day played and saved. Pass.
  9. One tree off, final code: day 1 (seed 517192) 8140 leaves in 21 chunks, richness median 1.74, mean 1.73; day 2 (seed 103900, spreading giant, 27 m) 6731 leaves in 17; day 3 seed 67120 (tall spire, 34 m) and day 4 seed 208038 (leaning elder, 41 m) as before; old milestone sets. Identical to `pre-one-tree`. Pass.
  10. Yesterday's routes load next morning ("3 yesterday's routes", 2839 points after a relaunch), drawn at 0.3, no lines on them, and are replaced the next night and dropped on a move ("0 yesterday's routes" on each move day). Pass (by the log; the faint look is not in a screenshot yet).
  11. Wind direction on one tree, final code: tree 1 days 1–12 at 133, 325, 216, 23, 201, 70, 334, 130, 225, 33, 210, 312 degrees; consecutive days differ by 95 to 193 degrees (an earlier run had 67 then 68, which led to the 70–290 degree daily turn). Pass.
  12. Sparse tree, pool 3 (Brood level 2), lines to the lowest leaves: patches of 1–2 leaves (2–5 pieces); one line 9.0, three lines 36.7. From 60 m up (after `Leaf.Strip 60`): patches of 2–3 leaves (5–7 pieces); one line 19.9, three 41.1. Pass.
  13. Recruits off with one tree on, twenty scripted days: milestone 2 moved the colony to tree 2, milestone 3 showed the end card on day 14 and moved it to tree 3. All four flag combinations, seven days with 100 haul given each morning: every one reached the end card; with one tree on and recruits off both moves fell due on day 1, and the second followed a day later. Pass.
  14. Three cuts mid-day, quit, relaunch: day 3 again with 22,620 pieces and 6 bites, mass unchanged (20.39). Pass; re-run on the final build after the review fixes: pass (mass 18.69 before and after).

## Playtest round, Fri 13 Nov afternoon

From `docs/playtest-notes.md`; each feel change has an off switch for the owner's verdict tonight.

- [x] Wind map on held Tab / LB (`AExposureOverlay`, brief `docs/briefs/exposure-overlay.md`, `M_Exposure`); tap still switches workers. 1,459 to 1,940 dots within 7 m, filled in 0.9 to 1.4 s.
- [x] Steering wheel full up to 200 cm radius, fading by 320 cm (was 90 / 200). `Leaf.Orbit`: the 140 cm limb that turned the ant back now 2.6 laps in 12 s, three runs; 40 cm 9 laps, 90 cm 4.1, trunk unchanged.
- [x] Gait: 36 cm per leg cycle, at most 7 Hz (was 14 cm, 14 to 28 Hz); body rocks 4°, wags 3°, bobs 0.45 cm; `M_Ant` lift 2.2 cm, swing 2.8 cm. Stills only.
- [x] Walk-home fast-forward (`FDayTuning::bFastForwardHome`): seven scripted days with recruits off and seven with recruits on all ended, every recruits-off day and day 1 with recruits on through it.
- [x] Smoke trails (`M_TrailSmoke`, `SmokeHeight` 6 cm, `Leaf.Smoke 0|1`). Stills only.
- [x] One tree off still identical (seed 517192: 8140 leaves; 103900: 6731).
- [x] Package and zip from f92ca3b (13 Nov 12:52, 463.5 MB); packaged smoke test in slot `PackSmoke`: two days with the fast-forward and the wind map, no fatal lines.
- [x] Owner's verdict on all of the above, the line and one tree. No separate verdict is recorded; settled by what ships: the line (recruits), one tree, the wind map, the walk-home fast-forward and the smoke trails are on by default. The steering wheel was replaced the same afternoon by the screen-direction controls below.
- [x] Key and pad icons: Xelu's CC0 pack, light keys and Xbox-style buttons for every pad (owner's choice), drawn from tokens in HUD text for the device used last (`UI/PromptIcons.*`, `Leaf.PadIcons`).
- [x] Package and zip from 6865416 (13 Nov 13:10, 463.6 MB, 48 files, no saves); packaged smoke test: two days, wind map, icons load from the pak, no fatal lines.
- [x] Package and zip from f9d8b6d (13 Nov 13:33, 463.6 MB, no saves): the stronger smoke ribbon. Packaged smoke test: two days, wind map (one 3.5 ms tick logged), no fatal lines.
- [x] Controls: the stick is a screen direction everywhere with a camera snapshot (owner's design, 13 Nov afternoon); input view F3 / `Leaf.InputViz`; control trace in the log. Explainer page for the owner: https://claude.ai/artifact/GiZG9aHE4z9zALjSjgUvSB. Package and zip from 8563559 (13 Nov 14:40, 463.6 MB); packaged smoke test: input view, two days, no fatal lines.
- [x] Controls follow-ups (owner): twig snap off by default, the stick read against the branch's on-screen direction, one lap a second; package and zip from 4f356c2 (13 Nov 15:37); packaged smoke test passed.
- [x] Owner on the new controls (13 Nov, 15:37 package): "that feels pretty good now".
- [ ] Still open: PS5 audio check (needs the owner's pad). Aiming stays as it is (owner).

## M5d: Look pass (Fri evening; brief `docs/briefs/look-pass.md`; owner's verdict from a package)

Tagged `pre-look` before it started. Commits start `Look:` (and `HUD:` for the HUD, which has no off switch).

- [x] Part 0: views `junction` (limb 21 at -80°, the black wedge) and `sunward` (shift 1, lee side, toward the sun) in `Tools/ref_shots.sh`, plus `bough`, pitch sweeps, `SHIFT=`, `--probe`, and every run in the slot `RefShot` with a check that the owner's save is untouched. Before set `look0` (old bark, both modes). By a Claude agent; report `docs/reviews/look-shots.md`.
- [x] Part 1 (tuning only): sky light 3 with a cool tint, exposure bias 0.2, `WoodClearance` 60 (the "amber wash" on near bark was the cutaway digging a trench under a camera 12 cm above the bark). Fog unchanged. The dark morning sky is the low sun plus metering, not a bug.
- [x] Part 2, the wedge: bark buried inside the neighbouring branch, seen through the cutaway, black because nothing lights it. The mesh now marks buried bark in vertex alpha and `M_TreeBark2` hides it; gone at the `junction` pose (still there with `Leaf.Bark 0`). `ThickWoodRadius` made no difference anywhere. Cutaway band, taper and near fade are live in `MPC_View` and `Leaf.Tune cam`. Depth of field focuses on the ant's real distance.
- [x] Part 2, look-up assist behind `bLookUpAssist` (off; the owner tries `Leaf.Tune cam bLookUpAssist True`).
- [x] Framing: `BoomLength` 170 (was 220), `DefaultPitch` -25 (was -20). Needs the owner's verdict.
- [x] Part 3: `M_TreeBark2`, code in `Tools/materials/` (long ridges and soft furrows, relief from the normal, fine grain up close, moss in patches). `Leaf.Bark 0` returns to `M_TreeBark`.
- [x] Part 4: HUD restyle by Codex in a worktree (style table, panels, larger text, worker states, stamina label, the screens too); checked at 1280x720 and 3840x2160 with key and pad icons.
- [x] After set `look1` (both modes), pitch sweeps at the junction and on a 30 cm bough (no black area or inside view at any pitch), wind map and brown stalks readable (a single shot with rich, plain and brown leaves together still missing), `Leaf.MeshGap` worst 0.00 cm (no geometry moved), a pre-look save loads with its 12 bites, packaged smoke test with and without ray tracing (two days each, no fatal lines). Frame times (packaged, 1080p): Epic 4.0 to 4.3 ms GPU, Low 1.2 to 1.6 ms; nothing measurable from the new bark.
- [x] Shadowed new bark read slate grey-green (its colour was too grey; the sky tint made no difference): ridges warmed to a red/blue ratio of about 2.2, a little less moss.
- Still for the owner (from `docs/reviews/look-shots.md`): wood within half a metre of the camera blurs into streaks; fold-like light and dark triangles on bark at grazing angles; cutaway holes still visible at some pitches (soft now, never black); a cut-highlight outline that outlasts a faded leaf; looking up from the trunk shows less sky (19% of the upper frame against 49%) since the camera keeps 60 cm from thick wood.
- [x] Owner's verdict. No separate verdict is recorded; settled by what ships: the look-pass camera and sky ship (`BoomLength` 170, `DefaultPitch` -25, `ExposureBias` 0.2, `SkyLightIntensity` 3, `WoodClearance` 30 since look pass 2); the bark is `M_TreeBark3` (`Leaf.Bark 2`, default since 15 Nov); collars are off in favour of fillets. Veto list and undo as it was: bark `Leaf.Bark 0`; collars `Leaf.Collars 0`; camera `Leaf.Tune cam WoodClearance 12`, `BoomLength 220`, `DefaultPitch -20`, `ExposureBias -0.4`; sky `Leaf.Tune look SkyLightIntensity 1`, `SkyLightColor (R=1,G=1,B=1,A=1)`; HUD: revert its commit.
- [x] Owner playtest of the 17:28 package: holes where roots and big limbs meet the trunk. Caused by the buried-bark mask (clamped distances across 300 cm trunk triangles; parents masked inside children whose open base ring pokes out). Fixed: unclamped distance in UV3.y, parents masked only inside sealed bases. A/B with `Leaf.Bark 0` on the owner's tree (the root at the nest) by a Claude agent.
- [x] Faint bottom-left build and position line with a pasteable `Leaf.Goto` (owner's idea); `Tools/write_buildinfo.sh` before packaging.
- [x] Branch collars (owner's polish note, smoother junctions): `bBranchCollars`, `Leaf.Collars 0|1`; no twig collars, leaf count unchanged. Bark ridges follow a bark radius without flare and collars, so the trunk flare no longer reads as paving stones.
- [x] Package and zip from 8e4b36e (13 Nov 18:42, 463.8 MB, no saves): packaged smoke test with and without ray tracing (two days each, no fatal lines); the corner line shows the commit. Concept comparison shots on this build: `Saved/RefShots/concept-compare/` (six pairs and a README, for a Codex review).
- [x] Roots: cobble-like plates gone on open root (14 Nov night, ui-text, 70f3cf2): each root's bark radius is held near where it leaves the trunk (`Leaf.RootBark`, default on). The arch where a root rises into the trunk keeps roundish plates (cause not found; needs the bark material's radius debug view in the editor).
- [ ] Still open from the shots: dark cutaway views can still happen near junctions while walking (a frame from the 02 walk).
- [ ] Part 5 (trail near the camera, leaf tone variation, framing foliage on the grove) only if time remains before the freeze.
  - Framing foliage done 14 Nov night (ui-text, 1b5713b): an understory of 16 smaller leafy trees in front of the grove's giants (`Leaf.GroveUnder`, on). The trail fades near your ant since bb587e0. Leaf tone variation still open.

## M5e: Look pass 2 (Fri evening; brief `docs/briefs/look-pass-2.md`)

- [x] Item 1: the bark's cutaway opens only when the line from the camera to the ant runs through wood (`BarkCut`, `Leaf.CutLog`); leaves and the near-camera fade unchanged.
- [x] The hard-edged dark area at the gathering pose was not the cutaway but a hole from the buried-bark mask; hiding a parent's bark inside a child is now off (`bMaskParentInChild`).
- [x] Item 2: nest generated in Blender (owner's OK) with `M_NestSoil`; ground litter spots rarer, smaller, ochre. Root flare: long ridges since the bark radius.
- [x] Item 3: bark furrows narrower and shallower, plates that end, moss olive grey; the triangular seams were the relief (F2 gradient switches), found with debug views.
- [x] Item 3, carried piece veins: done 14 Nov night (ui, b80a20d): the piece takes the UVs, tone and richness of the leaf it was cut from; `Leaf.PieceVeins 0` gives the old look back.
- [x] Re-tests after collars: `Leaf.MeshGap` worst 0.00 cm (collars on and off); a pre-look save loads with all 12 bites.
- [x] Collars off by default: the owner saw square intersections and wants fillets (the walking surface's smooth blend shown on the mesh). Fillets: a Claude agent in the worktree `leafline-fillet` (branch `fillets`).
- [x] Acceptance (shots agent, `Saved/RefShots/cutaway2/`): test 2 passes at the concept pose (the 6 s pose failed only on the mask hole, since fixed), test 3 passes (factor 0 while the line is clear, up to 1.00 on two stretches 26 and 31 cm deep, back to 0 within about 1 s), test 4 passes; tests 5 and 6 not isolated in a still (leaf and near fade code unchanged). `WoodClearance` 60 no longer needed: 30 now.
- [x] Nest checks (test 7, a Claude agent): the ant neither floats nor sinks from four sides. First import had dropped the vertex colours (black mound, bleached ground through exposure, glowing scraps): fixed with SM_Nest2, lighter soil, plain green scraps.
- [x] Package and zip from 0dfba20 (13 Nov 20:16): packaged smoke test with and without ray tracing (two days each, no fatal lines); Epic 4.0 to 4.2 ms GPU (unchanged).
- [x] Owner playtest notes (13 Nov evening): the broken limb cut back to a stump after growth (it was 5 to 12 m, "a weird huge stump"); camera pitch range -65 to 80 (was -80 to 60: looking up stopped too soon on big wood, looking nearly straight down went through the wood above the ant). The `junction` reference view's -80 is now clamped to -65.
- [x] Fillets (owner): junction fillets in the walking field and skirts on the mesh, on by default (`bFillets`, `Leaf.Fillets`), by a Claude agent in a worktree. Leaf counts equal with and without (leaves are placed against a field without fillets), `Leaf.MeshGap` unchanged, 60 to 100 ms more per tree build.
- [ ] Fillets, still open:
  - **Seam lines.** The bark pattern switches with a hard line where the crease was (child to parent), and bark switches to ground at the foot. A shader cross-fade would need the second branch's coordinates in spare vertex channels (UV0 is unused by M_TreeBark2; vertex alpha is free). **Done 14 Nov night (ui, 005f1b8):** M_TreeBark3 cross-fades the two barks across the old crease and grades bark into soil at the foot (`Leaf.Bark 2`; on by default since the owner's decision of 15 Nov; no measurable GPU cost).
  - **Ground fillet (off by default).** With `Leaf.Fillets 1 -1 -1 -1 80`, ground columns are dropped when they do not start on the tree, end on the ground and stay within 3 radii of their outline point. Neighbours are not joined across sharp outline corners (seed 675856: 17 of 489 columns dropped round a small island of root at the ground; 517192 and 377994: 1 each; 2 to 5 unjoined pairs per tree). The lip where a root meets the trunk at the ground (shots `ground-artifact-*`) is smaller since 14 Nov: runs of failed columns are filled from their neighbours and the columns at open ends of the strip are laid onto the wall and ground (`leaf.GroundFill`, `leaf.GroundClose`); on seed 675856 a dark band remains in that corner (6 of 17 failed columns filled). On 517192 a few grey "slats" stand on the trunk wall at the root corner with or without this; they are not ground-skirt strip ends (probably a root's junction skirt near the ground), not diagnosed. With fillets walked, the ant floats over the closed end columns by up to the fillet's lift.
  - **Skirts are looks only (14 Nov).** The ant walks on the field without fillets, up to about 40 cm under the skirt in the crease of a big limb; ants, trail ribbons and exposure spots are drawn lifted onto the skirts (display only). `Leaf.SurfaceGap` and `Leaf.MeshGap` check the walking field and the tubes as before fillets; `Leaf.FilletCheck` checks the skirts against the skirt field.
  - **Walking on the fillets again (`fil-walk`, branch `fillet-walk`, 14 Nov evening).** The stuck recruits were the follower creeping at 1 cm/s along route steps that run through the wood, not the field. `bFilletWalk` (default on, `Leaf.FilletWalk 0` gives the looks-only split back): auto20 with fillets walked 487.9 hauled, no rescues; with `Leaf.Fillets 0` identical to the baseline. Merged 14 Nov, on by default since the 14:56 package; this replaces the looks-only split above.
- [x] Owner playtest notes, evening: sounds ducked during the fast-forward and the end jingle on its own (a Claude agent); the ant's head joined by a neck and the mesh lowered 1.2 cm onto the bark (a Claude agent, SM_Ant2); the bark cutaway keeps a faint dithered layer (`CutawayFloor` 0.35).
- [x] Package and zip from 763b3db (13 Nov 22:28) with fillets, the stump, the camera range, the sound, the ant and the cutaway floor: packaged smoke test with and without ray tracing (two days each, no fatal lines); Epic 4.1 to 4.3 ms GPU.
- [x] Carried-piece veins: merged 14 Nov night (b80a20d), auto20 unchanged.

## M6: Stretch (only if M0–M5b are complete before the freeze; the bird waits for the owner to keep the line)

1. Bird: perches, notices exposed ants, swoops; dropping a food item distracts it. Needs a model (Blender script), simple state machine, and a food pickup. Nothing harmful is shown happening to the bird.
2. Taking control of an ant that is already returning.
3. Walking on leaf blades.

## M6a: Saturday 14 Nov (owner chose: the bird, in-world wind cues, the video kit; freeze 23:00)

Agents in herdr tab `sat`; the main session merges, builds materials and imports, and packages.

- [x] Baseline before the bird (bird brief test 1): `Tools/tree_test.sh auto20` twice, fillets on (Sonnet `bd-base`). Results in `Saved/RefShots/bird-baseline/summary.md`.
- [x] Bird tier 1 with a placeholder shape, tests 2 to 5 (Opus `bd-core`, worktree `leafline-bird`, brief `docs/briefs/bird.md`). Codex reviews the bird's clock.
- [x] Bird mesh `Tools/blender/make_bird.py` and `Tools/materials/bird.hlsl` (`lk-nest`); main session imports `SM_Bird` and builds `M_Bird` (wing flap through a MID, like the ant's gait).
- [x] Bird sounds `bird_call`, `bird_pass`, checked with earshot (Sonnet `bd-sound`).
- [x] Package for the owner by 14:00 (tier 1). Second package by 17:00 (model, sounds, tier 2 if tier 1 is clean). Packages: 13:30 (98bf4e0), 14:14 (130e235), 14:56 (84c59a9), 15:47 (e8958d7), 16:54 (3bbb4ed), the 20:00 candidate at 18:25 (c5d301b), and the night packages at 23:55 (bf1e875: veins, root bark, grove understory, review fixes; relief, seams and the climb curve in but off) and 00:15 (4f2a74a: plus `Leaf.Milestones`); auto20 unchanged, 208 fps trunk and canopy with ray tracing on a quiet machine.
- [x] Owner's go or no-go on the bird, tier by tier: both ship, on by default (owner, 15 Nov: "keep em on, haven't noticed the bird too much so it at least shouldn't be a bad thing to have").
- [x] In-world wind cues (Opus `cues`, worktree `leafline-cues`, brief `docs/briefs/in-world-cues.md`): gust front, the ant's own spot, gripping.
- [x] Video kit (Codex `video`, worktree `leafline-video`, brief `docs/briefs/video-kit.md`): `Leaf.Cinematic`, `Leaf.Shot`, `Leaf.ShotList`, `Leaf.Slomo`; built and tested by `bd-base`. The reveal follows the step-4 path and ends on its 6 s pose.

- [x] Package of 14 Nov 13:30 (98bf4e0): the bird (tiers 1 and 2, MaxSwoopsPerDay 2, camera nudge during a dive at the player's ant), in-world wind cues, the ant's new look (`Leaf.AntLook`, default A) and the forest floor (`Leaf.Floor`), the video kit (reveal ending still being simplified). Fillets off. Twenty `auto20` days on merged main identical to the fillets-off baseline; packaged smoke test with and without ray tracing and DX11 passed (GPU 4.2 to 4.6 ms). Zip 0.44 GB.
- [x] Bird: wing flap visible across frames; shadow seen on days whose windward bark is sunlit (78319b2); during a dive at your ant the camera turns toward the bird and pulls the boom back ×1.8 (`NudgeKeepAnt` 1.1); circle brought in to 20–25 m; the bird prefers the player's laden ant (`PlayerPreference` 1). Economy rerun with PassHeight 150 and BirdScale 4 (hold and grip): 504.9 hauled with the bird against 469.5 without, end card day 16 against 17; the pair is noisy (one gust day decides it), so it shows only that the bird costs little against a gripping player.
- [x] Fillets display-only lift (`lk-fillet`), credits screen (`ui`), video reveal ending (Codex).
- [x] Fillets walked again (`fil-walk`, `bFilletWalk`, `Leaf.FilletWalk`), merged and on by default.
- [x] Pause menu Controls and Credits pages (credits from `Content/Leafline/UIRaw/credits.txt`); skins hook (`Leaf.Skin`, `Leaf.ReloadSkin`, `docs/ui-skin.md`; flat panels without a skin).
- [x] HUD icons (`Leaf.HudIcons`): wind, exposure, bird, carrying; the colony counter (hauled in all, bar to the next milestone) and the worker row.
- [x] UI text pass (`docs/ui-text.md`): every player-facing line in plain words; the cut arc and the carry read-out show weight with the value multiplier beside it.
- [x] Trails: one colour per line; fade with distance from your ant (`MPC_View` TrailFade*, checked in real runs 14 Nov 18:49).
- [x] Forest floor: grass from the clearing edge (2,850 tufts, `M_Grass2` backlit, dark foot), litter (`M_Litter`), NaN-vertex fix; floor seen from the tree (brief `docs/briefs/floor-from-above.md`): haze from 15 m, `M_Ground2` far look (`Leaf.Ground`), relief beyond the ants' reach behind `Leaf.Relief` (off at first; rolling hills from 90 m out, on by default since 15 Nov).
- [x] 20:00 candidate (c5d301b, 18:25): auto20 0 rescues, 487.77 hauled, end card after 16 days (same as the three runs before); packaged smoke test with and without ray tracing and DX11 (average fps: trunk 115, canopy 95 with ray tracing); zip 0.44 GB.

## M6b: Sunday 15 Nov (the owner's decisions before the release candidate)

- [x] Recruits from day 1: Brood level 0 has two recruits, the ladder is 2 / 3 / 4 / 6 / 8 / 10 / 12; with recruits on the bird first comes on day 2, with one gentle swoop and the hint (brief `docs/briefs/recruits-day-1.md`, 6eec0b0).
- [x] Bird and bait ship, on by default (9437179; the go above).
- [x] Climbing pays: `RichnessHeightScale` 40 and one-tree milestones 25 / 190 / 335 with recruits (variant B of `docs/economy.md`, 5be2add).
- [x] Relief (rolling hills on the far ground) and the seam-blended bark `M_TreeBark3` (`Leaf.Bark 2`) on by default (cd5b935).
- [x] Wind mix: the calm bed about 4.5 dB lower, gusts as loud as before, the gust loop without its whistle (volumes in `FWindTuning`, ef61b1b).
- [x] Background music: three tracks from `Tools/audio/make_music.py`, one per day in turn (golden pads, kalimba drift, music-box arpeggio, then the first again), on by default (`FWindTuning::bMusic`; 1d8d468, 86c1ff0).
- [x] UI polish: nest, recap, title, pause, options, move card and end card sized to their content; nest costs coloured by affordability, maxed in gold (5b47275).
- [x] Build line off in the submission build; the F3 input view stays (9a0c609, 4331542).
- [x] Credits: no UI art credit; Friend A commented out until their feedback comes in (4333c2d).
- [x] Tools: `Tools/release_build.sh` (package and check the submission build, d1a1e40) and `Tools/itch_shots.sh` (itch screenshots from the packaged build, with JPEG copies, efe9783 and 05f0b71).

## M7: Ship (Sunday)

- [x] Set `bShowBuildLine=False` under `[/Script/AntTreeGame.LeaflineHUD]` in `Config/DefaultGame.ini` (the faint build and position line). `Tools/release_build.sh` refuses to package while it is on. Done: off in the submission build; `Leaf.BuildLine 1` shows it while playing.
- [x] Bug fixing from Saturday's playtest. Done: the playtest notes of 14 Nov and iCeeker's quick fixes of 15 Nov.
- [x] F3 input view: stays in the submission build (owner, 15 Nov: obscure enough that players won't stumble on it; useful for testing). `bInputVizKey=True`.
- [x] Final packaged Windows **development** build. Run it from a path with spaces and from a fresh folder (`Tools/release_build.sh` does both). 15 Nov 21:20 from 9a98dd5: all checks passed (`Saved/Release/9a98dd5-2120/report.md`).
- [x] Zip as `inventivetalent_Leafline.zip`; confirm it is under 1 GB (0.44 GB in every package of 15 Nov). Final: 0.47 GB with the music, SHA-256 ca4f14c4….
- [x] A 30–60 s gameplay video at 1920x1080 or higher, uploaded by the owner. Filmed and cut with `Tools/video_capture.sh` and `Tools/video_edit.py` (final cut list of 15 Nov, `docs/ship/video.md`); the upload is still to do. Re-filmed with the final UI and uploaded: https://www.youtube.com/watch?v=lo9zXlSoQFE.
- [x] Codex produces the cover image and screenshots are captured for the itch pages. Key art banner with the title in both sizes (7374d38); screenshots from the packaged build with `Tools/itch_shots.sh` (JPEG copies for itch's 3 MB limit). Retake them from the final build. Final screenshots: `Saved/ItchShots/final/`.
- [x] Two itch pages: one for the MegaJam (frozen), one for Game Off. Drafts: `docs/ship/itch-megajam.md` and `docs/ship/itch-gameoff.md`, with `.html` copies to paste. MegaJam page published (https://inventivetalent.itch.io/leafline-megajam); the Game Off page is next.
- [x] Submission form: full name and Epic account email, game name, video link, dev log link, tools used, sourced assets list, and the note about the earlier prototype (see `devlog.md`). Draft: `docs/ship/submission-form.md`.
- [x] Owner chooses a licence: MIT (15 Nov). `LICENSE` added; `README.md` copied from `docs/ship/README-draft.md` (its URL placeholders are filled once the pages exist).
- [x] Owner says yes, then make the GitHub repo public and add its link to the Game Off page. Do this **before** submitting, because the dev log link must open for the judges. If the repo stays private, post the dev log on the itch page instead. Public since 15 Nov ~21:35 (the owner flipped it).
- [x] No trademarks or logos anywhere except the Unreal Engine logo.
- [x] **The owner submits to both jams in person by 23:00 CET at the latest** (the MegaJam's own deadline is Mon 16 Nov 02:59). Agents must not submit (MegaJam rules §17).
- [x] Tag the commit `megajam-submission`. On 9a98dd5, the final package's commit.
  - MegaJam: submitted by the owner on Sun 15 Nov, about 22:08. Game Off: still to submit (deadline Tue 1 Dec 22:37).

## After the MegaJam (to 1 Dec)

- [ ] A proper app icon (`Build/Windows/Application.ico` in the project, baked into the exe at packaging), e.g. from the key art; and a friendlier exe or launcher name than `AntTreeGame.exe` (renaming the project is risky; the zip already unpacks to `Leafline/`). Owner, 15 Nov.

Pick from `design.md`, "Out of the MegaJam build", after seeing what players say. Likely order: taking over returning ants, the visible fungus garden and skill tree, several trees. The bird already shipped in the MegaJam build.

## After the jam

- [ ] AutoPlay test walks record steps of up to 4 m through wood (P2 soak): make them record like a real walk.
- [ ] AutoPlay: schedule line-laying at a sim time (as hold<S> does), so every seed repeats exactly; re-baseline after.

## If time runs short

Cut in this order, last item first to go:

1. Slate screens (keep canvas)
2. Distant trunks, ground detail
3. Bark relief geometry (keep shader-only bark)
4. Day scaling beyond a single number
5. Trail riding at forks (always follow the newest path)
6. Two of the five upgrades (keep Mandibles, Grip, Brood)

Never cut: the feel of movement and camera, the cut-size trade-off, unattended return with the shift, wind, a packaged build that runs, and the video.

## M8: Game Off (27 Nov to 1 Dec; brief `docs/briefs/gameoff-weekend.md`, agent rules `docs/briefs/gameoff-agents.md`)

Deadline Tue 1 Dec 22:37 CET. Content freeze Sun 29 Nov 22:00. Every gameplay change has an off switch; on by default only after its test passes.

- [x] Wave 0 (27 Nov, about 11:10): scripts run from Git Bash (port merged d45cb65; lock test 64/64), CLAUDE.md and tools.md for Windows, `.gitattributes` keeps scripts LF, `.mcp.json` for Windows (Blender path, earshot through WSL), tree clean, stale worktrees pruned, T3 worktrees build into `D:/UnrealProjects/wt/build/` through junctions (C: is nearly full). unreal-mcp works; earshot and blender-mcp need a `/mcp` reconnect after the config change. `skirt-edge` not merged: debug views only, its finding (nothing to fix in the mesh) is in its commit.
  - Baseline (main 26c67cc, 27 Nov): editor build up to date. `auto20` (log `Saved/Logs/TreeTest-auto20-base1127.log`, 176 s): 20 days all ended normally, **1497.2 hauled**, end card after **8 days**, **0 rescues**, no Fatal lines, 43 recruit pieces lost to the wind (13 on day 16 and 18 on day 18, both days 0 hauled). Per day: 38.5, 16.5, 64.9, 23.1, 36.6, 66.9, 83.6, 106.2, 45.9, 15.5, 126.7, 67.7, 101.6, 119.4, 177.9, 0, 127.2, 0, 140.6, 138.4. The bird made **0 swoops**: `auto20` skips the shift and the bird acts only in shifts, so bird packages compare with `auto20hold` (below).
  - Baseline `auto20hold` (hold240, log `Saved/Logs/TreeTest-auto20hold-base1127.log`, 664 s): 20 days ended, **1447.4 hauled**, end card after **8 days**, 0 rescues, no Fatal lines; the bird **20 swoops, 12 pieces knocked off** (7 of them recruits'), 8 missed, none held by gripping, no bait taken.
- Comparisons report haul two ways (overseer, 27 Nov): all twenty days and days 1 to 15. Baseline auto20: 1497.2 / 1091.0; auto20hold: 1447.4 / 1051.4.
- Known late-game issue (overseer, 27 Nov): in the baseline auto20, days 16 and 18 (tree 3, after the end card) lose every recruit piece to gusts. Left for now. After N1 and P2 merge: log peak force, exposure along the lines and piece size on those days; if a careful line (lee side, smallest piece) still loses everything, the overseer caps gust growth on tree 3; if only AutoPlay's lines lose, it stays.
- First stacked run, single seed (main 3c9fdf9: P1, P2, P3, P5, P7 on; before P4, N1, N3): auto20 2139.1 / 1127.4 (all / days 1-15), end card day 7, 0 rescues, 29 recruit pieces lost; auto20hold 1559.8 / 1148.9, end card day 8, 0 rescues, bird 22 swoops / 15 knocked off. Against the baseline 1497.2 / 1091.0 and 1447.4 / 1051.4. One seed only: see the measurement item.
- [ ] Measurement (overseer, 27 Nov): one auto20 run is noise (470 apart for the same feature). Multi-seed auto20 (at least three base seeds, same seeds for the baseline and main; days 1-8, 1-15, 1-20 and end-card day per seed; Sonnet `seeds`). A package moves the economy only if it moves the mean beyond the baseline's own range.
- Multi-seed auto20 (six seeds 1112, 1-5; seeds agent): baseline days 1-8 / 1-15 / 1-20 mean 316.3 / 755.4 / 1094.9, end card 9.5 days (8..11); main (P1 P2 P3 P5 P7) 324.5 / 872.4 / 1439.9, end card 9.0 (7..11); seed-by-seed difference +8 (spread 19) / +117 (154) / +345 (272). Overseer, 27 Nov: milestones stay 25 / 190 / 335; change only if Sunday's combined run moves the end-card day by more than one on most seeds. No gust cap yet: wipe-out days happen on every tree (seed 5 day 1, seed 4 day 3, seed 3 day 5); Opus `wipeout` diagnoses them (risk label of AutoPlay's cuts, worst exposure on the route, all-or-nothing threshold). New scenario `auto20safe` (largest piece the arc calls safe) on the six seeds; if quiet it is Sunday's economy measure, plain auto20 stays the stress run (rescues, Fatal lines). Wipeout finding: all 22 wipe-out days and every lost piece come from AutoPlay cutting pieces the arc calls "too big"; 0 of 482 lost on safe or risky cuts. Overseer: no gust cap, no threshold change; the meaning of "risky" goes to the docs and text pass. Diagnosis on main (docs/reviews/wipeouts.md): "risky" (0.6 <= R < 1) can never be blown off on its day; it is the margin later days eat (gust peak +6% of day 1 per day, stages 1.0/1.2/1.4); "too big" covers both outcomes depending on the route; losses are all-or-nothing (no randomness, recruits 1.5 s apart).
  - Multi-seed auto20 (`seeds`, 27 Nov; `Tools/auto20_seeds.sh`, `docs/tools.md`): base seeds 1112 1 2 3 4 5, set by `Leaf.Tune day BaseSeed` before the reset (`SEED=` in `tree_test.sh`; no code change). Seed 1112 is the shipped one: it reproduces the single-seed runs exactly (baseline 1497.2 / 1091.0, main 2139.1 / 1127.4), also with two runs at once. Baseline = 26c67cc (worktree `D:/UnrealProjects/wt/seeds-baseline`); main = 35201ea, gameplay as 3c9fdf9 (P1, P2, P3, P5, P7 on; before the P3 fixes, P4, N1, N3). Per day and per seed: `Saved/RefShots/seeds/summary.md`.

    | auto20, 6 seeds | days 1-8 mean (range) | days 1-15 | days 1-20 | end card after | rescues, Fatal | recruit pieces lost to wind |
    |---|---|---|---|---|---|---|
    | baseline 26c67cc | 316.3 (226.1..436.3) | 755.4 (444.4..1091.0) | 1094.9 (774.5..1497.2) | 9.5 days (8..11) | 0, 0 | 51.5 (30..67) |
    | main 35201ea | 324.5 (259.7..421.3) | 872.4 (529.4..1127.4) | 1439.9 (1003.1..2139.1) | 9.0 days (7..11) | 0, 0 | 43.7 (26..66) |
    | main minus baseline, seed by seed | +8.2 (-15.0..+37.8), 4 of 6 up | **+116.9** (+36.4..+426.6), 6 of 6 up | **+345.1** (+89.4..+721.8), 6 of 6 up | -0.5 | | |

    End card after (baseline / main) for seeds 1, 2, 3, 4, 5, 1112: 10/10, 11/11, 9/8, 8/8, 11/10, 8/7; milestone 3 on those days.
  - The base seed sets the trees, not only the weather, and 1112's trees are the most generous of the six (twenty days 1497 against 775 to 1372; end card on day 8 against 8 to 11). The mean across seeds is not the shipped game's number, and the baseline's own range (775 to 1497) is wider than any package's effect: compare builds seed by seed (`Tools/auto20_seeds.sh compare <A> <B>`).
  - Gust wipe-outs (recruits lose at least 5 pieces to the wind and more than they bring home): 2 to 6 days per seed in the baseline (22 in all), 2 to 5 in main (19). On seeds 1 to 4 they fall on the same days in both builds (the seed's gusts decide them); on seeds 5 and 1112 they moved (baseline days 11, 13, 15, 17 and 16, 18; main 20 and 9, 11), and those two seeds give the two largest gains (+722, +642). Leaving out every day that either build wiped out, main is still up on every seed (+98 to +314). So a wipe-out that moves still dominates one seed's twenty-day difference; across six seeds the sign holds.
  - Noise: the paired differences spread (standard deviation across seeds) 19 for days 1-8, 154 for days 1-15, 272 for days 1-20, against 73, 252 and 288 between seeds of one build. Suggested rule in place of "beyond the baseline's own range": a package moves the economy when the paired mean is more than twice its standard error (sd / sqrt(6)) and most seeds move the same way. Here: days 1-20 +345 (3.1 standard errors, 6 of 6), days 1-15 +117 (1.9, 6 of 6), days 1-8 +8 (1.1, 4 of 6: no change).
  - **auto20safe, the economy measure** (overseer, 27 Nov): AutoPlay's `safecut` (9eabe10) cuts, every day, the largest piece the cut arc calls safe (R under 0.6), so no piece can be blown off; `docs/reviews/wipeouts.md` showed every wipe-out came from AutoPlay's random sizes that the arc calls too big. The baseline carries only that commit, cherry-picked (aafd618, throwaway branch `seeds-baseline` from 26c67cc). With the option off, both rebuilt binaries give their auto20 seed-1112 numbers exactly (1497.2 / 1091.0 and 2139.1 / 1127.4).

    | auto20safe, 6 seeds | days 1-8 mean (range) | days 1-15 | days 1-20 | end card after | rescues, Fatal, wind losses |
    |---|---|---|---|---|---|
    | baseline 26c67cc | 326.3 (278.9..359.5) | 841.1 (789.0..946.9) | 1453.4 (1369.1..1611.2) | 8.7 days (8..10) | 0, 0, 0 |
    | main 35201ea | 352.0 (301.6..375.9) | 938.0 (878.0..1026.0) | 1612.0 (1412.5..1787.8) | 8.2 days (8..9) | 0, 0, 0 |
    | main minus baseline, seed by seed | **+25.6** (+13.3..+54.0), 6 of 6 up | **+96.9** (+36.4..+237.0), 6 of 6 up | **+158.5** (+15.2..+369.2), 6 of 6 up | | |
    | spread of those differences (sd), mean in standard errors | 14.7, 4.3 | 72.3, 3.3 | 115.8, 3.4 | | |

    End card after (baseline / main) for seeds 1, 2, 3, 4, 5, 1112: 9/8, 8/8, 10/8, 8/8, 9/9, 8/8. Main is up 7.9 / 11.5 / 10.9 % on days 1-8 / 1-15 / 1-20. With random sizes the same builds differed by +2.6 % on days 1-8 (1.1 standard errors, no signal), +15.5 % and +31.5 %, the latter two inflated by where the gusts landed.
  - Is it quiet? Yes, much quieter than auto20. Within one build, the twenty-day haul spreads across seeds by 87 (baseline) and 142 (main), against 288 and 411 with random sizes; days 1-15 by 59 and 65, against 252 and 208. The seed-by-seed differences spread 15 / 72 / 116 (days 1-8 / 1-15 / 1-20), against 19 / 154 / 272. No wind losses and no wipe-out days; the haul grows smoothly day by day. It repeats exactly: main seed 1112 run again after a Windows restart gave the same twenty days (haul, pieces, safe sizes). What spread remains is the economy compounding: seed 3 gains the most (+369 over twenty days) because main reaches the end card two days earlier (day 8 against 10). Recommendation: judge packages by auto20safe's paired differences on days 1-8 and 1-15. Days 1-20 adds the end-card days, where the compounding dominates.
  - **Milestones under safe cuts (for the overseer).** Day 1's safe size is 0.32 on every seed, which hauls 21 to 25 on day 1, just under milestone 1 (about 25). So milestone 1 comes on day 2 on five of six seeds in both builds, the shipped seed 1112 included (milestones 2/6/8 there, against 1/6/8 with random sizes). Milestone days (1/2/3), baseline: 1/6/9, 2/5/8, 2/7/10, 2/5/8, 2/6/9, 2/6/8; main: 1/6/8, 2/5/8, 2/6/8, 2/5/8, 2/6/9, 2/6/8 (seeds 1, 2, 3, 4, 5, 1112). If auto20safe sets the milestones, the "1 / 6 / 8" target needs restating for a careful player (or milestone 1 lowered a little); question for the overseer.
  - Plain auto20 is the stress run (rescues, Fatal lines; 0 and 0 on all twelve runs). Its haul split by how the arc labels each day's size (`Tools/auto20_seeds.sh`; days 1-20, mean over the six seeds) is 69.0 on safe days, 559.6 on risky days and 466.2 on too-big days in the baseline. Every wind loss falls on a too-big day. Main minus baseline on the days that are not too big: +133.3 (+21 %), spread 125, 5 of 6 seeds up.
  - auto20hold (hold240, the bird; random sizes, so its haul also carries the gust wipe-outs and is not an economy measure). Baseline seeds 1112 and 2 ran on 26c67cc's own binary, seeds 1, 3, 4 and 5 on aafd618 (identical with the option off).

    | auto20hold, 6 seeds | days 1-8 mean (range) | days 1-15 | days 1-20 | end card after | bird: swoops / pieces knocked off / missed, all seeds |
    |---|---|---|---|---|---|
    | baseline 26c67cc | 274.9 (143.8..400.1) | 734.5 (391.3..1051.4) | 1161.0 (884.3..1447.5) | 10.5 days (8..15) | 124 / 75 (32 recruits') / 53 |
    | main 35201ea | 282.3 (156.1..432.9) | 777.4 (432.1..1148.9) | 1240.5 (1032.9..1569.8) | 10.2 days (8..13) | 127 / 76 (30 recruits') / 53 |
    | main minus baseline, seed by seed | +7.3 (-19.8..+32.8), 4 of 6 up | +42.9 (-10.0..+97.5), 5 of 6 up | +79.4 (+14.0..+156.3), 6 of 6 up | | |

    Per seed, baseline / main (seeds 1, 2, 3, 4, 5, 1112). Swoops / knocked off / missed: 20/9/11 and 21/10/11; 20/14/7 and 22/13/10; 23/13/11 and 24/14/11; 19/9/10 and 19/10/9; 19/15/6 and 19/14/5; 23/15/8 and 22/15/7. End card: 10/10, 9/9, 12/12, 9/9, 15/13, 8/8. No piece was held by gripping (AutoPlay does not grip) and no dropped piece was taken. 0 rescues, 0 Fatal lines. The bird's own day summaries count 23 swoops / 15 knocked off for the recorded baseline hold log (seed 1112), not 20 / 12 as noted above. Main's seed 1112 gives 1569.8 / 1148.9 against 1559.8 / 1148.9 in the stacked single-seed run on the same gameplay: days 1-15 are equal, days 16-20 differ by 10.0.
  - Raw numbers: `Saved/RefShots/seeds/summary.md` (all sets and comparisons), one folder per set beside it (`base-26c67cc`, `main-35201ea`, `-safe`, `-hold`) with the logs, `runs.tsv`, `days.tsv` and its own `summary.md`. To rerun on Sunday: `Tools/auto20_seeds.sh <label> auto20safe auto20` (add `auto20hold` for the bird), then `Tools/auto20_seeds.sh compare base-26c67cc-safe <label>` (and `base-26c67cc`, `base-26c67cc-hold` for the other scenarios; compare pairs runs by scenario and seed, `docs/tools.md`).
- [x] Milestone 1 (one tree, recruits) 25 to 20 (overseer, 27 Nov; 0173541). auto20safe on six seeds: milestone 1 on day 1 on all six (milestones 1/6/8, 1/5/8, 1/6/8, 1/5/8, 1/6/9, 1/6/8 for seeds 1, 2, 3, 4, 5, 1112), end card after 8 days (seed 5: 9), haul 351.8 / 937.7 / 1611.4 (days 1-8 / 1-15 / 1-20), unchanged against 352.0 / 938.0 / 1612.0. Ship docs still say 25 / 190 / 335 (docs pass).
- Plain auto20 is a stress run only (rescues, Fatal lines), not a haul measure; seed 2 is not repeatable there: AutoPlay lays lines on a real-time ticker while the wind clock runs from StartDay, so under machine load the sim time of line-laying shifts and seed 2's day 1 sits on a blow-off threshold (R1, 27 Nov). Overseer: keep AutoPlay as it is for Sunday; check auto20safe repeats on seeds 2 and 5; sim-time scheduling of AutoPlay goes on the after-jam list.
- Overseer on flies: -5.3 % on days 1-15 under careful cuts is on target (with clean cuts about +8 % the stack is near neutral). CalmReturnSeconds stays 3 unless the 1.5 variant stays under about -10 % on days 1-15 and loses no whole line on any seed.
- [ ] Sunday combined run (overseer, 28 Nov): auto20safe, auto20notbig and auto20route on the six seeds, all packages at final defaults. Per seed: milestone days, end-card day, move days to trees 2 and 3, and the day the notbig player can first afford Puffballs (80) and Guards 1. Milestones 190 / 335 stay if notbig's end card is on day 5-7 on at least five seeds and safe's on day 10 or earlier on all six; otherwise send the table. Milestone 1 at 20 must land on day 1 for notbig. If Puffballs or Guards 1 come after the end card on most seeds, the overseer lowers the price, not a milestone. (notbig = the player who reads the arc, the model's player, day 6 at 19.4 min; safe = the cautious player.)
- [ ] Sunday evening: multi-seed auto20 and auto20hold on the merged set (P2, P5, N1, N3 on together); milestone days must stay 1 / 6 / 8 (or the model inside 15 to 20 minutes). Report the sum, not only each package.
- [ ] Sounds generated while earshot was down, to be checked with earshot once it is reconnected. `cut_clean` (P5) checked 27 Nov, ship as is: earshot `measure` "0.240 s, RMS -30.8 dBFS, true peak -8.6 dBTP, attack 0 ms, decay 105 ms", -28.8 LUFS (cut_done -30.3); `describe` "a wooden block hit (z +3.2) ... a success chime (ui, z +2.7)"; `ab` against cut_done "different sounds (cosine 0.37)", darker (1.7 kHz vs 11.3 kHz), shorter tail; `compare` "fits the set", nearest ui_confirm (0.78), outlier only its 0 ms attack (fade-in 0.5 ms in make_audio.py; lengthen to about 2 ms if the owner hears a click).
- [ ] P1 Shift to any ant (`bShiftToReturning`): merged dd78ab7, on. Acceptance passes (shift, drop: bait taken, scout home empty; grip: home with its piece; off: knocked off). auto20 1497.2 / 1091.0 = baseline; auto20hold 1457.6 / 1051.4 (day 20 variance). Codex review running. Overseer, 27 Nov: shifting no longer stops a returning scout (it walks on until the first move, grip, drop or cut; one line "Worker N is walking home. Move to take over"); a shift from the bird prompt glides in about 0.4 s; dives at unattended scouts last `WarnSecondsUnattended` 4.0 (P4; auto20hold then differs from the baseline by design). Round 2 merged (de2c5a3): `bShiftWalksOn` on, quick glide 0.4 s, 5 review findings fixed; look-and-touch-nothing arrives home identical to not looking; auto20/hold identical off/on. Residual for P4: a watched scout counts as the player's for PlayerPreference.
- [x ] P2 Short routes for recruits (`bShortLines`): merged with its fix round (4a0d787), on. Every shortcut segment checked against the field (ShortcutCheck 8 of 8 refused: close twigs, grazing tips, a twig beside its parent, a corner); route only from the scout's own walk (TestSides: 0 points from another trail; exposure by height band equal to off except removed detours); lazy search, send-home 62 ms on the 130 m wander, 464 ms worst on a 322 m tangle. auto20 on 2100.7 / 1113.5, off 2113.7 / 1112.3. Recheck on main clean, but the Codex re-review found 3 new highs (cut connector, fallback trail, strict-check edge cases): **off by default** since 27 Nov evening, round 3 merged (289c2ee): cut spot recorded in the walk, raw-walk fallback only, junction-ring switches, ShortcutCheck 14 of 14; auto20 on 2080.4 / 1093.2, off 2113.7 / 1112.3. Still off: the third re-review found 4 more highs (raw walk edges through a thin twig, likely pre-existing; a 75 degree junction gap; two that need a mid-day toggle). Overseer: one last narrow round (H1 checked with P2 off and fixed in recording or follower under its own switch; H2 allowance tightened; H3, H4 and switch parity closed by reading the switch at day start), then a soak decides (six seeds auto20safe and auto20hold with Leaf.FollowDiag: 0 rescues, stalls, wrong-branch projections, builds under 100 ms; wander on three trees and around thin twigs). Clean: on for Sunday. One wrong-branch projection: parked off. Overseer, 28 Nov: only events P2 adds count (each on-event must match an off-event at the same day and route point, none on a laid shortcut, on counts no higher than off). Soak done (six seeds safe and hold): nothing on a laid shortcut, 0 rescues, hauls unchanged; every unmatched event at a scripted test step. Overseer: **on by default** for Sunday; `bRecordTurns` (recording laid in pieces round thin wood; a real shipped bug at 30 fps) on. Frame check done (Leaf.FrameLog): the build (52.8 / 61.7 / 69.7 ms on trees 1 / 2 / 3; 9.2 ms with short routes off) lands in the send-home frame, 1.4 s before the next ant takes control; left as is. P2 closed.
- [x] P3 Wind push without a piece and the vignette (`bEmptyPush`, `Leaf.Vignette`): merged e8d97d9, both on. Push (full gust, walk 200): red 131 into / 258 with / 62 drift, amber 155 / 214 / 38, green unchanged, gripping 0, never blown off; auto20 1497.2 / 1091.0 = baseline. Review fixes merged (1a6ac7c): drift stops at once on a switch or switch-off; on branches held to 0.65 of full input with small steps (twig test: the ant gains 15 to 19 cm/s against it); empty ants never blown off at any day (day 50 tree 3: held at force 1.06 to 1.21); vignette exactly zero where the HUD says sheltered, worst frame 1,632 triangles (was 2,832), no measurable frame cost (58 fps on, 56 to 57 off). auto20 = main's run with clean cuts. Owner judges push strength and warning darkness.
- [ ] P4 The bird hunts where the colony worked (`bHuntOldLines`, `bDiveFromAbove` MinDiveAngle 40): merged, on (overseer: on meanwhile). Cover protects (no downward-facing bark reachable; windward boughs 84 to 63 % reachable); WarnSecondsUnattended 4; watched is not controlled. Single seed auto20hold: P4 off 1628.5, 21/12/0/9 (swoops/hit/held/missed); on 1633.4, 18/12/0/6; holdgrip50 off 24/12/5/10, on 17/3/1/13 (overseer: the feature working). Multi-seed pairs (auto20hold, holdgrip50, P4 off/on) pending: if pieces lost to the bird per bird day fall below about half of P4-off, the area should follow today's lines sooner. Follow-up round: hint split into three short ones at their moments; maybe a height band in the HUD's bird line. Review round merged (0ac5c0c): one cover rule (`bCoverAtPass`) at pick, re-checks, pass, neighbours and dropped pieces (round-the-twig, bait-on-underside and neighbour tests pass on, fail off); `bWideApproach`; saved -1 crash fixed with a load test; three short hints at their moments; height band on the wind panel, relative to the player's ant since 26fba0e ("watching this bough" / "the boughs below you" / "around you" / "above you"; HuntBandAround 6 m). Six-seed pairs (knocked off per bird day, off / on): mean 0.68 / 0.39 (58 %), grip 0.59 / 0.30 (51 %); seeds 1, 3, 5 under half. P4b merged, on (28 Nov, 06dc641, `bHuntFollowsLaden`): the group is chosen at each look by laden ants the bird can reach on it or on its limb's way home; none anywhere means the whole crown at that look. Seeds 1/3/5 new on vs off: 0.35/0.45, 0.50/0.65, 0.55/0.80 (69 to 79 %); grip 0.35/0.45, 0.50/0.65, 0.55/0.70; swoops within 2 to 4 on 1 and 3, seed 5 5 fewer (P4-off runs had cover off too). Record seeds 1112, 2, 4: 0.70, 0.75, 0.70 (1112 and 4 slightly above off). Same-build control seed 3: about -10 % haul days 1-15 (the bird taking more). Overseer: passing, on; no control run with cover on; the bird package is closed. Sunday's combined run shows the cost to a careful player; nothing to tune before it.
- [x] P5 Clean cuts (`bCleanCut`): merged b3e0bf7; review fixes eb7607c; **on by default** 4ba4741. Check on main (P5 on): auto20 2113.7 / 1112.3 (all / days 1-15; baseline 1497.2 / 1091.0, so +2% over days 1-15), end card day 7, 0 rescues, 161 clean and 136 normal cuts. auto20 on 2114.98 (+41%, end card day 7; 479 of it from the two gust days), off identical to baseline; model at 50% clean 19.4 min. Overseer: on by default, unchanged, once the Codex review's findings are fixed and main has built (161 of 297 cuts clean at +15% is about +8% per piece, matching the +9% outside days 16 and 18; the rest is those wipe-out days falling differently). No milestone change for P5 alone: milestones are set once from the Sunday merged-set run.
- [x] P6 Faster trail rides (`bRideRamp`, `bBigRidePrompt`): merged with its review round (40a4c78), both on. Ramp 600 to 1,100 cm/s in 3 s, eases to `RideJunctionSpeed` 800 (default since the three-tree test: laden and empty, no snap, projection failure or fall; `Leaf.Tune move RideJunctionSpeed 600` for the old easing) before junctions, bends over 50 degrees and the trail end; keep-in-frame camera (`RideKeepInFrame`) instead of the speed lead; big ride prompt once per save. Review mediums fixed (hitch steps on twigs, dead-end spurs, forks and doglegs, trail density at speed) and the camera reset. auto20 identical to main.
- [x] P7 Idle ant (`Leaf.AntIdle`): merged; SM_Ant3 and M_Ant3 built by main (d09371e). On by default. Idle fades in at 2 s; off during grip and cut (back 2 s after); a laden ant keeps its head level; auto20 = baseline; `Leaf.AntIdle 0` gives back M_Ant2 + SM_Ant2. Antennae 1.8x longer past the elbow so the tap reaches the bark (`Leaf.AntIdle long 0` for the old ones). Shots `Saved/RefShots/p7-idle-close2/`. Codex review fixed (2b66f9d): no idle work when off, actions end an event at once, bounds scale 1.5 in code, events 8-14 s start to start, nearest trail; waiting recruits have no pawn (L6 covers it). auto20 = main stacked run. Owner judges the look, the longer antennae, the groom pose.
- [ ] P8 Controls where trunk meets branch: merged, `bJunctionSteer` **off** for the owner to play (`Leaf.Tune move bJunctionSteer True`; `Leaf.JunctionTest 60 above 2 place`, then hold S). 96 junction walks: over 45 deg off 116.9 s to 72.2 s (-38 %), over 90 deg 66.0 to 38.9 s; open bark unchanged. Left: reversed press in very low views along limbs: overseer asked for one trial, `bLowCamProject` (camera forward/right projected onto the bark in the fallback, blended over the failing band), off; passes if the worst walks start within 45 deg, open bark identical above the band, no walk worse by over 1 s. Renderer crash after 47 min in a test session (engine-only stack; details to docs/reviews/junction-controls.md). Findings `docs/reviews/junction-controls.md`. Codex review running.
- [x] N1 Shelter knots step 1 (`bKnots`, `Leaf.Knots`): merged with round 2 (b65bc18), on. Gusts: 0.00 in the knot, blown off 93 cm beside; bird: no target inside, knocked off 38 cm out; auto20 identical on/off; leaf counts unchanged. Pressed-flat pose only from a gust warning to the end of the gust and during dives. Lower lip readable from 10 m below on all three trees (local contrast 40-62x in shade, 17-24x in sun); owner judges the cream lip up close (K_LIP_MIX, K_LIP_LIFT). Review fixes 1-7 in (push stops inside a knot; unsigned seed mixing, knot positions unchanged). Step 2 (dents) may start, own switch off until its walks pass.
- [x] R1 The arc judges your trail (`Leaf.Tune cut bRouteRisk`): merged, **on** (owner's yes, tests pass, strict bound). Labels "Safe in any gust" / "Safe on this trail" / "Too big for this trail: the gust takes it on ...". Judges the line's route exactly as AddLine builds it with P2's builder (after the bite, with the cut spot; the arc also covers the walk near the cut), the follower's straight step every 2 cm and the walks to the leaves; tint only where the route ratio is 1 or more; log-only monitor. Baseline back-port: label 1 186 lines 0 lost, label 2 5 lines 0 lost, label 3 169 lines 309 lost; seed 5 days 17 and 19 red. After merging P2 (six seeds): label 1 198 lines 523 home 0 lost, label 2 7 lines 0 lost, label 3 155 lines 284 lost; monitor silent; ShortcutCheck 16/16; TestSides identical on/off. auto20route vs safe +1496, vs notbig -126. Codex review: 3 high (gaps between the shelter rays; followers reaching unsampled bark; committed line differing from the preview), 2 medium; fix round on the overseer's criteria (worst exposure over the wander band; label from the committed route, preview never less cautious, "too big for this trail after all" if worse; monitor on the committed label). Fallback if not closed by Sunday evening: amber shown as red, R >= 1 without a proven exposed stretch reads "Too big for a gust" (no place, no tint); switch `bRouteRiskAmber`. Does not hold the Sunday run. Fix round merged (28 Nov, df6c01a): exact worst facing over the wander band, no shelter or knots; each point judged where a follower stands, with a 3 cm corridor (1 cm let the strict monitor fire); label from the committed route ("Trail N: too big for this trail after all" if worse; 0 of 720 lines, so never seen on screen); R1's own work within 4 ms a frame, commit judgement about 1 ms; tint per stretch on the scout's own trail; `bRouteRiskAmber` fallback on. Six seeds: `auto20r1` 198/4/158 lines labelled 1/2/3, none lost on 1 or 2, both monitors silent, play identical; `auto20route` 254/106, none lost, haul -3.9 %. Re-review pending. Overseer (28 Nov): ship 3 cm and the stricter amber; if the re-review has no high, amber stays on and the fallback is not needed. Text pass: the first amber cut shows one hint, once per save, "Your trail keeps out of the wind, so this bigger piece gets home." (proposal in ui-text.md; the owner judges). Codex re-review: high 1 closed; new high crash (partial result into the tint loop; fix first, alone); high 2 (unbounded normals between probes) and high 3 (commit route differs from preview; "after all" hidden in the worker view; StartReturn from the current spot) open. Last round (overseer): junction zones (fillets plus corridor margin) count as facing 1.0; preview and commit one function on one input, StartReturn from the recorded cut, "after all" in the send-home line; stale cache falls back to red. Judge: six seeds in auto20r1, auto20route, auto20notbig with no label-1/2 loss and both monitors silent; a scripted windward-fork set at three limb sizes with the wind swept over its band; 0 "after all". All hold: amber ships with the monitors in. Any monitor fires: fallback (a), amber parked, no more rounds. One Codex bug pass on the crash fix and the junction rule. Last round merged (28 Nov, 82cfdf6; crash fix 2635c63 earlier): junction rule (`bRouteRiskJunctions`); one route for preview, walk home and line from the cut spot recorded at cut start (send home 62 to 64 ms down to 1 to 2 ms); "after all" shown 6 s after send-home; amber hint (`bRouteAmberHint`). Judge: six seeds x auto20r1/auto20route/auto20notbig, 0 label-1/2 pieces lost, both monitors silent, committed = previewed on 1,080 lines, fork set (72 routes, 1,728 followers) PASS. Amber now on 0 lines: the worst point is 1.0 at the trunk base, where ground, trunk and roots blend, on most routes; haul unchanged (auto20route 2,700 vs 2,702). Codex bug pass running; amber vs fallback (a) is the overseer's call.
- [ ] P2/R1 (overseer yes; own round after Sunday's run): P2's search resumable across frames (drop a timed-out `LastChain`; the arc searches with 4 ms a frame), to take R1's first-frame search (up to 60 ms on long wandering walks; AutoPlay median 5.7, worst 40) off the cut; until the search finishes the arc shows no label (a short "..." is fine), never a wrong one. Test: frame log at the first cut frame on the long wandering walks, worst frame under about 8 ms above the frame before; ShortcutCheck and TestSides unchanged; six-seed label table unchanged.
- [x] Quick package for the owner (27 Nov 17:44, ec341c2, QUICK=1, no checks): `Build/inventivetalent_Leafline.zip` 0.47 GiB; on: P1, P3, P5, P6, P7, N1; off: P2. MegaJam zip kept in `Build/megajam/`.
- [ ] N3 Flies and guards (`bFlies`, `bGuards`): merged, both on. Tests 1-7 pass (drop after 2 s in still air, gust hides the swarm, Guards pass, scatter and re-form after 60 s, no swarm on red bark, first fly day on tree 2 with the hint, MegaJam save loads with Guards 0). Per-row upgrade tops in the save (N2 adds one line). Hum checked with earshot (insects buzzing z +3.5). Cost single seed: 2.9 % on fly days in auto20, 5.4 % in auto20hold. Overseer: PesterSeconds 2.0, no SatedSeconds; CalmReturnSeconds 1.5 variant on six seeds; follow-up round: the "Flies wait on Worker N's way home" shift prompt (6 s to spare), swarm on the walked part of the route, flies row visible at a cut. Codex review: no critical; 4 medium (scatter frame-rate dependent, last trail skipped, possession protects the last scout in Harvest, contact through bark), 5 low; in N3's follow-up round. auto20safe six seeds with flies (main-n3 vs main-m1-20): days 1-8 -4.5 (-1.3 %), 1-15 -49.4 (-5.3 %, -7 to -100), 1-20 -97.0 (-6.0 %), 0 of 6 seeds up; end card 8 / 8 except seed 3 (8 to 9); 0 rescues. CalmReturnSeconds 1.5 vs 3 (six seeds): days 1-15 -0.4 % more, end card unchanged, no line wholly lost; overseer to choose. Repeatability: auto20safe seeds 2 and 5 identical day by day on a rebuilt binary.
- [ ] N3 Flies and guards (`bFlies`, `bGuards`): merged, both on. Tests 1-7 pass (drop after 2 s in still air, gust hides the swarm, Guards pass, scatter and re-form after 60 s, no swarm on red bark, first fly day on tree 2 with the hint, MegaJam save loads with Guards 0). Per-row upgrade tops in the save (N2 adds one line). Hum checked with earshot (insects buzzing z +3.5). Cost single seed: 2.9 % on fly days in auto20, 5.4 % in auto20hold. Overseer: PesterSeconds 2.0, no SatedSeconds; CalmReturnSeconds 1.5 variant on six seeds; follow-up round: the "Flies wait on Worker N's way home" shift prompt (6 s to spare), swarm on the walked part of the route, flies row visible at a cut. Codex review: no critical; 4 medium (scatter frame-rate dependent, last trail skipped, possession protects the last scout in Harvest, contact through bark), 5 low; in N3's follow-up round. auto20safe six seeds with flies (main-n3 vs main-m1-20): days 1-8 -4.5 (-1.3 %), 1-15 -49.4 (-5.3 %, -7 to -100), 1-20 -97.0 (-6.0 %), 0 of 6 seeds up; end card 8 / 8 except seed 3 (8 to 9); 0 rescues. CalmReturnSeconds 1.5 variant running.
- [ ] N2 The puffball (`Leaf.Tune bird bPuffball`, on in the branch; agent n2-puffball, branch `t3/add-puffball-upgrade`): the Puffballs row (one level, 80: econ_sim `--puffball`, out of reach before milestone 2 for the model's player, bought the day after it by one who saves), one table line plus the enum entry (the save clamps per row; the MegaJam save loads with Puffballs 0/1 and plays its next day). 2 to 3 puffballs each bird day on boughs not cut on, from 5 m under to 30 m above the lowest leaf still to cut (my addition: without it one grew 190 m up). Tests: none on day 1; a burst while the bird circles (the cut button), dives (`Leaf.PuffballBurst` 1 s into the dive) and is away after a pass (walking into one) each ends its day, logged with the state, `Leaf.BirdNow` refused after, no return in 40 s; a test swarm 3.1 m away scatters; recruits pass a puffball on their route without bursting it and are drawn round it. Level 0: auto20safe on the six seeds identical to main-n3 recap by recap, purchase by purchase and delivery by delivery (AutoPlay never buys the row; 4, 5 and 1112 on the committed build). `puffball_pop` earshot: "a cork pop" plausible z +2.6, nearest "a snare hit" z +4.4; -27.7 LUFS. Open: size (10 to 15 cm per the brief reads at 2 m, cannot be seen from the nest: it sits on top of boughs) and how a player finds one (proposal: a ring on the wind map). Merged into main fa9ca44, on. Overseer: size about 24 cm (20-28 by seed, tuning value), a day-start line and cream rings on the wind map, a softer pop ("a puff of air" / "cork pop" on top, "gunshot" under z 2). Codex review running. N2 Codex review: no high; 3 medium (fast rides miss contact, cut through bark, zero puffballs on a kept tree), 5 low; in N2's round. Round 2 merged: 20-28 cm, day-start line, cream wind-map rings, 8 review fixes; level 0 identical to main. Overseer: switch to puffball_pop_soft at the one-shots' loudness; ring colour the owner's call (fallback a dashed ring, not another colour).
- Renderer crash repro (28 Nov night): no crash in 10 runs with ray tracing, 10 without, on the packaged c0a71fe, nor in 5 MegaJam runs at the same spot (`Leaf.Goto 1009 -125 9261 -100 -25` on seed 675856). The original came 46 min into one long sweep; it may build up over a session. Setting ready if needed: `r.LumenScene.SurfaceCache.Feedback` 0 (not applied). Overseer: one 47-min packaged JunctionSweep soak tonight; crash: stack, then the same soak with the setting off; pass: record as one editor crash not reproduced in 25 short packaged runs and one long one; the 60-minute session on the final package stays the last gate. release_build's fresh-folder test now extracts with Windows tar (Git Bash unzip failed on the zip layout).
- To check in the packaged build: 160-340 ms frames in the second after a new worker comes out and recruits set out (seen in offscreen test runs with short routes on or off; maybe first-spawn shader or PSO cost). Log with Leaf.FrameLog during the 60-minute session.
- [ ] Before Monday's final package: one long session, 60 min of AutoPlay with the camera following, on the packaged build with all switches at defaults, must pass (overseer; after the 47-minute renderer crash). If it crashes, the stack and what was on screen go to the overseer.
- [ ] N1 step 2, knot dents (`Leaf.KnotDents`, off): merged (fe03046). Test 5 passes on three knots (54 walks on, 54 off: no stalls, projection error at most 0.03 cm, drawn turn at most 5.4 deg per frame, camera never in wood); MeshGap 0.00 cm outside dents; leaf counts equal; recruits pass dents without stalls; auto20 off/on 2113.7 / 2106.9 (one day differs by chance). Turning it on needs M_TreeBark5's PDO link (owner's hand drag) and one look that an ant shows in a dent.
- [x] Package for the owner (28 Nov 01:27, c0a71fe, quick, zipped by hand after a docs-only commit mid-build): `Build/inventivetalent_Leafline.zip` 0.47 GB, SHA-256 e22eaeed.... On: P1, P3, P4 (review high still open), P5, P6, P7, N1 knots, N3 (first round), milestone 1 at 20, flies calm return 1.5. Off: P2 short routes, P8 junction steer, knot dents. Not in it: R1, N2, N3 follow-up.
- [ ] Wave 2: L1 to L6. Wave 3: icon and name, first five minutes, docs, page, video, final package, tag `gameoff-submission`.

### M8 status at the pause (Fri 27 Nov, about 13:30 CET; main 1487164 plus plan commits)

- On main and built: P1 (needs its follow-up round), P2 (on; ships off tonight unless its two high review findings are fixed and re-tested), P3 (fix round running), P5 (on, done), P7 (on, Codex review running), M_TreeBark4 for N1, SM_Ant3 and M_Ant3.
- Agent rounds in flight (T3 threads; each reports to main): P1 follow-up (walk on until you act, quick glide, 5 review findings); P2 fix round; P3 review fixes (new worktree t3-dbac994c); P4 bird (WarnSecondsUnattended 4.0, camera nudge, bDiveFromAbove; acceptance runs); P6 ride ramp; P8 junction controls (owner plays before merge); N1 knots step 1; N3 flies and guards; seeds (multi-seed auto20 tool); lock false-stale fix; Codex review of P7.
- Waiting: N2 puffball starts after P4 merges. MegaJam test save for N2/N3: `Saved/SaveGames/Megajam-day3.sav.orig` (15 Nov package, day 3 next, Brood 1, Mandibles 1; log beside it). Wave 2 (L1 to L6) and Wave 3 not started.
- Tonight's package: from what has merged and passed review; note lists switches on/off with reasons and the owner's try-list (shift under a dive, clean cut, empty ant in a gust, edge warnings, idle ant, short routes if on) plus `Leaf.Tune wind EmptyPushSpeed`/`EmptyPushMax` and the Edge warnings Options row. MegaJam zip kept at `Build/megajam/inventivetalent_Leafline-megajam-9a98dd5.zip` (release_build moves Build/inventivetalent_Leafline.zip to Build/archive).
- Infra: agent worktrees are on C: (T3) with Intermediate/Binaries/Saved junctioned to `D:/UnrealProjects/wt/build/<worktree>/`; junction each new one before its first build. Main builds with `UNREAL_LOCK_SLOTS=3`. Live Coding off from the next editor start (Config/Windows); worktree builds pass -NoHotReloadFromIDE.

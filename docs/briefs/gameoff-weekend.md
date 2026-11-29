# Brief: the Game Off weekend (28 to 29 Nov)

For the main session. Written by the overseer, Fri 27 Nov. The owner's goal: use the weekend to polish the game and get as many parked ideas into it as possible. Main coordinates; Claude and Codex agents in T3 build. The overseer keeps this brief and the overall picture, and writes follow-up briefs when a package needs design work.

## Clock and rules

| Point | Time (CET) |
|---|---|
| Wave 0 done (Windows setup, clean tree) | Fri 27 Nov, evening |
| Package for the owner to play | each evening (Fri if anything landed, Sat, Sun) |
| Content freeze | Sun 29 Nov, 22:00 |
| Fixes only, final package, page, video | Mon 30 Nov |
| Game Off deadline | **Tue 1 Dec, 22:37** (13:37 PST; the jam page, read 27 Nov) |

Game Off, from the jam page: the source must be in a public GitHub repo, pushed before the deadline; the owner submits on itch. Participants vote until 1 Jan on overall, gameplay, graphics, audio, innovation and theme interpretation (SHIFT). The page says nothing on updating an entry during voting, so plan as if the 1 Dec build is final.

Rules that still hold: everything in `CLAUDE.md` (math only, nothing licensed, one writer for binary assets, the owner submits). The `megajam-submission` tag and the MegaJam itch page stay untouched. The repo is public now, so every push is published: no secrets, no email addresses, no perk codes in any file or commit message.

Two rules for the weekend:

1. **Every gameplay change gets an off switch** (a tuning flag and a `Leaf.` command), as on 14 and 15 Nov. The default flips on only after its acceptance test passes. The owner turns things off on Monday rather than reverting.
1a. **On by default, the owner vetoes** (the owner, 29 Nov: "either you gotta tell me *how* to actually do shit or just turn stuff on by default and i can veto it"). Anything that has passed its own tests goes on by default, look items included; nothing waits for the owner's yes any more. Every report that asks the owner to try or judge something gives, in that message, what it changes in plain words and the exact console command that turns it off in the packaged game (with how to open the console there).
2. **Main stays the integrator.** Agents work in their own worktrees on branches and touch only the files of their package. Main merges, builds materials and assets in the editor, runs the unattended days and packages. Do not build features in the main session while agents can.

## Wave 0: Windows (main, first)

The sessions now run natively on Windows through T3, not in WSL under herdr.

- [ ] Check what still works from Git Bash and what needs changing: `Scripts/unreal-lock.sh`, `Tools/release_build.sh`, `Tools/video_capture.sh`, `Tools/itch_shots.sh` and other `Tools/*.sh` (paths under `/mnt/d/`, `cmd.exe /c` calls, WSL-only programs). Fix the scripts so they run from Git Bash; keep them runnable from WSL only if that is free.
- [ ] Update `CLAUDE.md` (Environment, Building) and `docs/tools.md` to match: where agents run, how builds are called, how the editor is launched.
- [ ] MCP servers: `unreal-mcp` needs the editor up; `earshot` and `blender-mcp` failed to connect in the overseer's session. If they stay down after the editor and Blender are running, say so to the owner (they may be configured for WSL). No hand-made clients.
- [ ] The old session's memory lives in WSL (`\\wsl.localhost\Ubuntu\home\inventivetalent\.claude\projects\-mnt-d-UnrealProjects-AntTreeGame\memory\`). The overseer copies it to the Windows memory folder; read `MEMORY.md` there. The WSL-specific entries no longer apply.
- [ ] Agents: T3 delegation replaces the herdr tabs. One worktree per package beside the project (as before: `D:\UnrealProjects\leafline-<name>`). Models: Opus for gameplay C++ and anything touching movement; Sonnet for mechanical work (docs, text, scripts, shots, log checks); Codex for reviews of each merged package, for icons and page art, and for self-contained C++ on a branch. The owner's standing wishes from memory: use agents liberally, do not lower their effort.
- [ ] Clean the tree. Uncommitted since 15 Nov: `Tools/video_capture.sh`, `Tools/video_edit.py`, `docs/tools.md`, `Tools/video_music_gain.py` (the video session's final work; commit it), `Art/Concept/Codex/2026-11-15/` and `Art/UI/leaf-placeholder-v1/` (Codex; run the metadata stripper, then commit). Prune the two prunable worktrees. Decide on the unmerged `skirt-edge` branch (merge or note why not).
- [ ] Disk: D: has 29 GB free. Each worktree with its own `Intermediate` costs several GB. State the free space before every package and reclaim old `Saved/Release` and `Build` folders first.
- [ ] One full editor build and one twenty-day unattended run on today's `main`, as the baseline every package is compared with.

## Wave 1: play (Saturday)

Ordered by value. Packages marked ∥ touch different files and can run in parallel.

### P1 ∥ Shift to any ant (the Game Off theme, and the bird's missing counterplay)

The owner's note: "drop your piece to distract the bird" cannot happen, because the ant the bird hunts is walking home unattended. The design's stretch item "taking over an ant that is already returning" solves this and is the game's clearest SHIFT.

- Tab (left bumper) already cycles ants. Make every scout that is out controllable, including one walking home: shifting to it stops its automatic walk and hands you the controls; Q sends it on again from where it stands (the existing "start from the nearest trail point" rule).
- When the bird picks an unattended scout as its target, show a prompt in the existing hint style, with the key icon: "The bird is after Worker 2. Shift to it" and shift on that key. The camera move is the existing shift move. Then G drops the bait, or the player walks it under cover.
- Recruits stay uncontrollable.
- The ant you leave: an empty ant stands still (as now, if that is the current rule; say what the current rule is before changing it); a laden ant you leave without Q stands still too. Nothing new is automatic.
- Switch: `Leaf.Tune day bShiftToReturning`. Test: scripted day where the bird targets a returning scout; shift, drop, the bird takes the bait, the scout gets home empty; and the same without shifting.

### P2 ∥ Short routes for recruits

iCeeker: "exploring is punished: recruits follow the whole wandering path". The send-home walk already skips loops (where the trail comes back within 35 cm of itself).

- When a line is created, its route is the scout's path with the wandering removed: loops, and side trips (out along a limb and back) that do not lead to the patch. Use the same rule the send-home walk uses, extended to side trips; the shortcut must stay on bark the scout walked or cross only where the straight step stays on the bark.
- **Do not** re-plan which side of the trunk or bough the route takes. The side is the player's direction (shelter from the wind); only the detours go.
- The visible trail for that line follows the shortened route once the line starts; the wandering part fades to the faint "no line" look.
- Switch: `Leaf.Tune day bShortLines`. Test: a scripted scout that wanders 100 m to a patch 45 m from the nest; log the line's length before and after; twenty unattended days, no rescues, haul beside the baseline. If the haul rises more than about 10%, report it before touching milestones.

### P3 ∥ Wind you can feel without a piece, and a warning at the screen's edge

iCeeker: wind should affect an ant without a leaf; unclear whether wind direction matters. Owner: a vignette that warns about wind and the bird.

- An empty ant in a gust on an exposed spot is slowed when walking into the wind and pushed sideways along the bark, in proportion to gust force times exposure; gripping stops the push. It is never blown off with the shipped tuning (keep that rule; the first-day player must not lose an ant before they understand wind). The grip prompt returns for an empty ant only while it is being pushed.
- Vignette: during the gust warning, a soft streaked darkening on the side of the screen the wind comes from (so its direction is read without the HUD), building to the gust and gone in the calm. For the bird: a soft dark wing-shadow sweep at the screen's top edge when the bird commits to a dive on the controlled ant. Both are drawn in code or a math-only post material; both scale down to nothing in shelter. Strength in the Options screen if that is cheap; otherwise a tuning value.
- Switches: `Leaf.Tune wind bEmptyPush`, `Leaf.Vignette 0|1`. Test: `Leaf.InputViz` log of an empty ant's speed into and across a gust on a red, amber and green spot; screenshots of both vignettes with `HighResShot`.

### P4 ∥ The bird hunts where the colony worked

Owner's note: make the bird target yesterday's branches, as a reason to move on and up. iCeeker: unclear how to avoid the bird.

- Each bird day the bird circles over the boughs of yesterday's lines (and of earlier trips today, once those lines exist) rather than over the whole crown. Ants on other boughs, and above or below that band, are picked only if nobody laden is in its area.
- Say it in the world and once in text: the bird's circle is visibly centred on that part of the tree, and the day-2 hint gains one sentence ("It watches where the colony cut yesterday").
- The underside of a bough and the sheltered side of the trunk are already safe from a dive if the dive line is blocked; check that this is true and that the hint says how to hide. If cover does not protect today, make it protect.
- Switch: `Leaf.Tune bird bHuntOldLines`. Test: twenty unattended days beside the baseline (pieces lost to the bird, haul); AutoPlay does not know to avoid the area, so expect more losses there and report the number.

### P5 ∥ Cutting that asks for something

iCeeker: cutting is unchallenging and the Mandibles upgrade pointless.

- The tear line already grows along the leaf while you hold. Mark the leaf's side veins on the cut arc (two to four ticks, from the leaf's own vein positions). Releasing on a tick is a **clean cut**: the piece is worth 15% more and comes off with its own sound and a short flash on the tear line. Releasing between ticks is as today.
- Mandibles keeps its speed-up and also widens the ticks, so at high levels a clean cut is easy at speed. Recruits get a clean cut with a chance that rises with Mandibles (deterministic per leaf and trip, from the seed).
- Text: one prompt the first two cuts ("Let go on a vein for a clean cut"), and "clean cuts" as a line in the recap.
- Switch: `Leaf.Tune cut bCleanCut`. Economy: re-run `Tools/econ_sim.py` with an assumed 50% clean rate; adjust milestones only if the end card leaves the 15 to 20 minute window.

### P6 ∥ The way up, third time round

iCeeker: the way up gets boring by the third time.

- Riding a trail (hold F) is 600 cm/s against a 400 sprint. Riding speeds up the longer you hold: 600 at the start, up to about 1,100 after three seconds, easing back before a junction or the trail's end. The camera pulls back a little at speed.
- The first time a second scout stands at the nest with a trail in reach, the ride prompt shows large, once per save.
- Riding a trail keeps laying this scout's own trail, as now.
- Test: time from nest to a 45 m patch walking, sprinting, riding before and after. The owner judges the feel.

### P7 ∥ Idle ant

The ant needs an idle animation: after two seconds standing, the antennae sweep and tap the bark, and now and then (every 8 to 14 s) it grooms an antenna with a foreleg or turns its head toward the nearest leaf or trail. Material-driven like the legs, from the data the Blender script already writes; if the antennae need their own mask, regenerate the ant as `SM_Ant3` (never rebuild under the same name). Recruits waiting at the nest use it too.

### P8 Controls where trunk meets branch

iCeeker: "forced along ways the player doesn't want; controls feel terrible at trunk-to-branch transitions". Their run was before the exact screen-direction mapping went on by default (affbf91, 15 Nov 21:20), so first find out what is left.

- One agent, measuring before changing: with `Leaf.InputViz` and `Leaf.ScreenDirLog`, walk scripted approaches onto and off limbs of 30, 60, 120 and 200 cm from the trunk at four camera angles each, holding one stick direction. Log every moment the ant's movement is more than 45 degrees off the stick's screen direction, and for how long.
- Report the cases with screenshots, then fix the worst ones. No change to the feel on open bark, which the owner approved on 13 and 15 Nov. This package does not merge without the owner playing it.

## Wave 2: look (Sunday; ∥ with Wave 1 where the files allow)

- **L1 Treetop and shadows.** iCeeker: "the treetop looks weird; tree shadows make no sense". Start with shots: from the nest looking up, from 40 m, from the top, at morning, noon and evening sun. Name what is wrong before fixing (likely candidates: the crown ends in bare tube ends; leaf cards read as flat from above; distant-shadow cut-off; the grove's shadows fall the wrong way against the sun step). Codex reviews the shots against the target image `Art/Concept/Codex/2026-11-12/initial/01-tree-ascent.png`.
- **L2 Parked look switches** (since 29 Nov: on by default once their tests pass; the owner vetoes). `Leaf.Relief 1` (hills beyond 90 m) and the trunk-to-ground fillet. Take before and after shots from the nest and from 40 m; fix what the shots show; propose a default.
- **L3 Contact shadow** under the ant (a soft dark disc on the bark, carried by the ant, from `docs/briefs/ant-and-ground.md`), for scouts and recruits.
- **L4 Floor.** Paths worn through the litter radiating from the nest toward the trunk and roots (math in the floor's scatter and `M_Ground2`), and low shrubs between the grass and the understory. From `docs/briefs/floor-from-above.md`.
- **L5 Leftovers from the plan.** Dark cutaway views near junctions while walking; leaf tone variation across the crown; the fillet items still open under M5e.
- **L6 The colony grows.** The nest mound shows the colony's progress: a little larger at each milestone, with more dug soil, more leaf scraps at the entrance and more ants idling there (Brood level). `SM_Nest3` variants from `Tools/blender/make_nest.py`, or scale and scatter in code if that reads as well. The nest screen gets a simple drawn cross-section behind the list: a fungus garden chamber that fills with pale fungus as total haul rises toward the next milestone. Drawn in code, no textures.

## Wave 3: ship (starts Saturday, finishes Monday)

- [ ] **Icon and name** (plan, "After the MegaJam"): `Build/Windows/Application.ico` from the key art; a friendlier exe or launcher name without renaming the project.
- [ ] **First five minutes.** Voters are other entrants who play for a few minutes. A Sonnet agent plays a fresh save from the log and screenshots and lists every moment in the first five minutes where nothing tells the player what to do next; fix the text and prompts in the existing hint style. Title screen: say "SHIFT" in the game's own terms in one line (you shift from ant to ant).
- [ ] **Docs**: `design.md`, `tech.md` (command table), `ui-text.md`, `economy.md`, `plan.md` (a new "M8: Game Off" section with these packages as tick boxes), `devlog.md` (entries for 27 to 30 Nov), `playtest-notes.md` (tick each v2 item with what was done).
- [ ] **Game Off page**: update `docs/ship/itch-gameoff.md` and `.html` for the new features; screenshots with `Tools/itch_shots.sh` from the final package; `README.md`.
- [ ] **Video**: a new cut from the final build only if the shift-to-any-ant and vignette features made it; the MegaJam video stays as it is on the MegaJam page.
- [ ] **PS5 pad audio check** stays with the owner (`au.DisableDeviceSwap=1`, untested).
- [ ] **Final package** Mon 30 Nov with `Tools/release_build.sh` (all checks), a twenty-day unattended run twice, a fresh-save play to the end card by the owner. Tag `gameoff-submission`. Zip named for Game Off; the MegaJam zip is not overwritten. The owner submits.

## For the owner to decide (not started without a yes)

These came from the playtest and the original notes. Each needs a design brief from the overseer first.

| Idea | Overseer's view |
|---|---|
| Shelter spots: knot holes in the trunk where an ant is safe from gusts and the bird | Worth doing if Wave 1 lands on Saturday: gives the wind and bird a visible answer. Procedural geometry in the tree and the walking field, so it is the riskiest look-and-movement change on this list. |
| A second opponent (the parasitic flies real leafcutters guard against, with tiny guard ants riding the piece as the answer) | Good fit and true to the animal; a full feature like the bird. Second choice after shelter spots. |
| Skill tree in place of the upgrade list; the original "rocket launcher" endgame | A tree screen is a UI rebuild for the same five upgrades; low value now. A harmless late-game tool against the bird (for example a puffball the ant bursts to scare it off for the day) keeps the joke without harming an animal. |
| Nightfall as a time limit | Not recommended: the design has no clock on purpose, and it would punish the exploring iCeeker wants rewarded. |
| Several trees at once | Not for this deadline: it changes the save, the economy and the frame budget together. |

## Reporting

- Main updates `docs/plan.md` as packages land and tells the overseer (a message to the overseer thread) at each merge: what merged, the switch and its default, the test numbers beside the baseline, and anything the owner must judge by playing.
- A package that fails its test stays off by default and is reported with its numbers; do not retune the economy quietly to make it pass.
- Anything that needs a design decision goes to the overseer, not to a guess.

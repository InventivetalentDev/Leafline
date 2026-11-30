# tools

## Running the tools (Git Bash)

Since 27 Nov the sessions run on Windows, not in WSL. The `.sh` scripts run in Git Bash (in PowerShell, plain `bash` is
WSL's launcher: use `& 'C:\Program Files\Git\bin\bash.exe' Tools/<script>.sh`).

- **Which checkout.** Each script works on the checkout it lives in: `ROOT` defaults to the script's own tree (as
  `C:/...` or `D:/...`, which Git Bash and Windows programs both read) and `ROOT=<path>` picks another. The Unreal lock
  is one machine-wide place for every checkout. Packages land in the main checkout only (`Scripts/package_win64.bat`
  names it), so the packaged-build tools need `ROOT=D:/UnrealProjects/AntTreeGame` when run from a worktree, and
  `Tools/release_build.sh` builds from the main checkout only.
- **Windows arguments.** Git Bash rewrites arguments that look like paths when it starts a Windows program (`/c`
  becomes `C:/`, `/FI` a path). The scripts run `cmd.exe /c` with `MSYS_NO_PATHCONV=1`, which passes every argument as
  written; at the prompt `cmd //c ...` works too, but not with that variable set. `cygpath -w` and `cygpath -m`
  replace `wslpath`.
- **RunGame.bat and `=`.** A `.bat` splits an unquoted argument at `=`, so `-LeafSlot=RefShot` alone reaches the game
  as `-LeafSlot` and the run uses the owner's slot. Give the extra-arguments string a space (`"-LeafSlot=RefShot "`),
  which makes the shell quote it, as the scripts do.
- **Python.** `python3` is the Microsoft Store stub. Run the standard-library tools with `py -3`, and the ones that need
  a package with `uv run --with <package> python` (numpy for the audio tools, Pillow for the itch contact sheet).
  Windows Python takes about 0.2 s to start, so the shell scripts do plain arithmetic in awk.
- **ffmpeg** is the Windows build on PATH. Inside a filter (drawtext's `fontfile`, `textfile`) a path's drive colon
  is escaped: `C\:/Program Files/...`.

## strip_image_metadata.py

`Tools/strip_image_metadata.py` removes metadata (GPS location, camera model, timestamps, XMP, C2PA credentials and so on) from reference images. Run it on new photos before you commit or share them.

```
py -3 Tools/strip_image_metadata.py              # everything under Art/Reference (subfolders too)
py -3 Tools/strip_image_metadata.py PATH ...     # specific files or folders
py -3 Tools/strip_image_metadata.py --check      # list what would be removed, change nothing
```

- It needs only Python 3, with no extra libraries.
- It handles JPEG, PNG and WebP.
- It reports HEIC, TIFF, AVIF and GIF files as "not stripped". Convert those first, or turn off HEIC in the phone's camera settings.
- It doesn't re-compress anything, so the pixels stay identical. It keeps the colour profile, plus the rotation setting if a photo has one, so the image still displays correctly.
- On Pixel photos it also removes the Ultra HDR gain map, so those photos show as normal SDR images afterwards.
- It doesn't touch files that are already clean, so it's safe to re-run.
- It doesn't rename files. Pixel filenames like `PXL_20261112_081150350.jpg` still show the date and time each photo was taken.
- Exit codes: 0 = OK, 1 = `--check` found metadata, 2 = error or unsupported file.

## o7_frames.sh and cut_presses.sh

`Tools/o7_frames.sh [laps]` (O7, the P2/R1 frame test): a fresh colony, `Leaf.FrameLog 1`, and three long wandering walks (`Leaf.TestWander 130|60|100 0.5 7 <laps> hold`), each held as a real cut to size 0.5; prints each cut's `Cut frames:` line (the median of the ten frames before the cut and the cut's first 40 frames) and the arc's route line (the search's frames and times). `SLICED=0` runs it with `bRouteSearchSliced` off. Log copied to `Saved/Logs/O7Frames-l<laps>-s<0|1>.log`. `Tools/cut_presses.sh [log ...]` (default: the packaged build's log, `D:/UnrealProjects/AntTreeGame/Build/Windows/AntTreeGame/Saved/Logs/AntTreeGame.log`) prints a plain summary of the cut button (presses, cuts started at once and when held into reach, presses that started nothing and the commonest reason, missed releases caught), then the refusals and the cut endings by reason. `Tools/o7b_test.sh` (`WALK=<cm>`) runs the O7 follow-up tests: held into reach, the refused press's shake and tick, the target outline in and out of reach (shots in `Saved/RefShots/o7b/`).

## d_first5_test.sh and d_timeline.sh (D: the first five minutes)

`Tools/d_first5_test.sh` plays a fresh save the way a first-time player might, through day 1 and into day 2, in a new save slot each run (the title screen shows first; the slot is deleted afterwards): worker 1 climbs the trunk with forward input, is put beside a leaf (`Leaf.GoLeaf` stands in for finding one), holds cut 3 s and is sent home; workers 2 and 3 ride the trail out, cut and are sent home; The harvest runs 30 s, then the recap and the nest are confirmed and day 2 plays the same way. `Q=0|1` sets `Leaf.Tune day bHintQueue` (default: as built), `TAG` names the output: `Saved/Logs/D-first5-<tag>.log` and 45 shots in `Saved/RefShots/d-first5-<tag>/`. Timings are fixed, so a run that drifts (an ant blown off, a shift that lands on another ant) loses the rest of its script: read the timeline, not just the shots. `Tools/d_timeline.sh <log>` prints every `HUD on:` / `HUD off:` line (the HUD log, `UI/HudTimeline.*`), the queue's lines, the day and worker starts and the scripted input, with seconds since day 1 started; `ALL=1` keeps the bottom prompt line, the cut label and the patch read-out too.

## line_test.sh

`Tools/line_test.sh <scenario>` runs one unattended day (or twenty) of the line from the editor binaries, in its own save slot (`-LeafSlot=LineTest`), and prints the day summaries from the log. The editor must be closed (runs go through the Unreal lock). Scenarios: `smoke`, `watch` / `skip` and `windwatch` / `windskip` (a watched versus a skipped harvest of the same day; use `DAYN=2` for losses), `lines1` / `lines3`, `exposed` / `sheltered` / `small`, `dry` (a patch runs dry while scouts wait), `shots` (HUD screenshots into `Saved/RefShots/line-shots-*.png`), `perfbase` / `perfpool` / `perfharvest` (frame times with the CSV profiler), `migrate` (loads `Saved/SaveGames/LineTestV1.sav`), `auto` (twenty days with `Leaf.AutoPlay`). Environment: `SEED`, `POOL`, `DAYN`. Logs: `Saved/Logs/LineTest-<scenario>.log`.

Since one tree per stage (13 Nov) is on by default, the recorded line numbers (seed 517192, the old tree) need `Leaf.OneTree 0` before `Leaf.StartDay`; without it the same commands run on that seed's sparse one-tree version.

## tree_test.sh

`Tools/tree_test.sh <scenario>` runs the one-tree acceptance tests (`docs/briefs/one-tree.md`) from the editor binaries in the save slot `TreeTest` (the editor must be closed; offscreen and muted, `-nosound` since 30 Nov). Scenarios: `flagoff` (one tree off, days 1 and 2, compare leaf counts with `pre-one-tree`), `fresh` (tree report and patch survey of a fresh first tree), `play2` then `relaunch` (two days, then load the slot), `midquit` then `relaunch` (cut mid-day, quit, reload: the day restarts with nothing from it), `strip` (`Leaf.Strip`, `Leaf.Move`), `moves` (seven days with 100 haul given each morning: both moves and the end card), `auto20` (twenty days, save reloaded and tree regrown every morning, tree report each morning), `auto20safe` (the same, the scouts cutting the largest safe piece: AutoPlay's `safecut`), `recoff`, `offauto`, `offrecoff`, `combo` (with `OT=0|1 RC=0|1`: each flag combination to the end card), `v2` (a copy of a real version-2 save, `Saved/SaveGames/TreeTestV2.sav.orig`), `shots`, `custom` (the commands in `$TCMDS`). Logs: `Saved/Logs/TreeTest-<scenario>.log`. `Tools/tree_bands_measured.txt` holds the measured supply per stage that `Tools/econ_sim.py` reads.

`SEED=<n>` runs a fresh colony on that base seed (`Leaf.Tune day BaseSeed <n>` before `Leaf.ResetSave`; 1112, the shipped default, reproduces the plain run): every stage's tree, and with it the wind, the bird and AutoPlay's lines, come from it. The slot becomes `TreeTestS<n>` and the log `TreeTest-<scenario>-s<n>.log`, so seeds can run side by side in one checkout. Meant for `auto20` and `auto20hold`; scenarios that pass a tree seed (`flagoff`) are unaffected.

## afford_days.py (when could AutoPlay's colony afford a price)

`py -3 Tools/afford_days.py <AutoPlay logs>` rebuilds the nest balance before buying from each day's `Recap, day N: hauled X` and AutoPlay's `bought <row> level L` lines (the costs of `Game/Upgrades.cpp`) and prints, per log, the first nest where Puffballs (80) and, from day 4, Guards 1 (32) are affordable, the day Guards 1 was bought and the end-card day (Sunday combined run, 28 Nov).

## auto20_seeds.sh (multi-seed auto20)

One `auto20` run is noise: a gust that meets the recruits on a different day moves the twenty-day haul by hundreds (two builds of the same feature differed by 470). `Tools/auto20_seeds.sh` runs `tree_test.sh` on a set of base seeds and summarises them, so a build is judged by the mean and range across seeds, and two builds by the paired difference on the same seeds.

The economy measure is `auto20safe` (overseer, 27 Nov): AutoPlay cuts the largest piece the arc calls safe, so no piece is lost to the wind. Plain `auto20` (random sizes from 0.3 to 0.95) is the stress run, for rescues and Fatal lines; its haul is reported split by how the arc labels each day's size, because every wind loss falls on a "too big" day (`docs/reviews/wipeouts.md`).

```
Tools/auto20_seeds.sh <label> [scenario...]          # run on every seed (default auto20), then summarise
Tools/auto20_seeds.sh summary <label>                  # summarise again from the saved logs
Tools/auto20_seeds.sh compare <labelA> <labelB>        # B minus A, seed by seed
```

- `ROOT` picks the build (default this checkout; a worktree, or `ROOT=D:/UnrealProjects/AntTreeGame` from a worktree). The editor of that checkout must be closed. `SEEDS` (default `1112 1 2 3 4 5`), `JOBS` runs at a time (default 2, the lock's slots), `HOLD`, `HOLDGRIP` and `PRE` as for `tree_test.sh`, `HOLDER` the lock name, `CFLOOR` the GB of free space on C: under which no new run starts (default 8, the overseer's floor).
- Output, in the checkout the script runs from: `Saved/RefShots/seeds/<label>/summary.md`, per scenario: one row per seed (haul days 1-8, 1-15 and 1-20, end card, milestone and move days, rescues, Fatal lines, recruit pieces lost to the wind, scouts blown off, wipe-out days, the bird's swoops and knock-offs), the mean and range, and a per-day table (haul, recruit pieces lost to the wind, `b` knocked off by the bird). `runs.tsv` and `days.tsv` hold the same numbers for `compare`; the logs and `tree_test.sh`'s output are kept beside them.
- Scenarios: any `auto20*` scenario `tree_test.sh` defines (`auto20safe`, `auto20`, `auto20hold`, and later ones): a new scenario needs only its line in `tree_test.sh`. The summary lists them in the order `auto20safe`, `auto20`, `auto20hold`, then the rest.
- `auto20safe` is `auto20` with AutoPlay's `safecut`: every day the scouts, and so the recruits, cut the largest piece the cut arc calls safe, as a careful player does, instead of a random size (`docs/tech.md`, `Leaf.AutoPlay`). The per-day table then also gives the day's safe size.
- By label: every run's row gives the days the arc labels safe, risky and too big (R under 0.6, to 1, from 1, for the day's size at a full gust on fully exposed bark with the colony's Grip) and the haul on those days; the per-day table gives R. The label comes from AutoPlay's line `AutoPlay: day N cut size S, arc R (label)` (e4b3848 on); older logs get it from the HUD's formula with the tuning of 26c67cc to 35201ea and the size as logged (to 0.01), which put one of the 120 baseline days on the other side of R = 1 (the review's 58 / 56 / 6 too big / risky / safe days came out 57 / 57 / 6).
- `compare` gives, for haul days 1-8, 1-15, 1-20 and days 1-20 not too big, each seed's difference, the mean difference, the range and spread (standard deviation) of the differences, the mean over its standard error (spread / square root of the number of seeds) and how many seeds went up. Judge a package by those, not by the range across seeds of one build: the base seed changes the trees, so that range is wider than any package's effect (M8).
- The seeds must match between the builds compared.

## cues_shots.sh

`Tools/cues_shots.sh <exposed|sheltered|both|grip> [label]` takes screenshots of the in-world wind cues (`docs/briefs/in-world-cues.md`) from this tree's editor binaries in the save slot `CuesTest` (the editor must be closed; runs go through the Unreal lock). One forced gust per pass, every 14 s; each pass is a spot and `Leaf.Cues` 0 or 1, shot at fixed times after the gust starts (warning 3 s, rising 1.2 s). Spots: `exposed` / `sheltered` (`Leaf.FaceWind`), `grip` (windward, `Leaf.Hold grip` as the gust rises), `limb` (`LIMB`, default `Leaf.Teleport 21 0.4`), `leaf` / `leafgrip` (`Leaf.GoLeaf`, the usual play view). The spot is placed and aimed only when it changes, so the off and on passes of one spot see the same bark. Environment: `PASSES` (`spot:cues[:Field=Value/...]`, the fields set with `Leaf.Tune wind` before that pass, `AIM=<deg>` aims that pass), `AT` (seconds after the gust; negative values shoot the calm before it; keep shots at least 0.25 s apart or the engine drops one), `AIM` / `PITCH` (camera relative to the wind, default 90 / -12), `TUNE` (commands at the start), `OFFSET` (start every pass later, e.g. to reach shift 3 first), `SEED`, `ROOT`. Output: `Saved/RefShots/cues-<label>-<spot>-<off|on>[-p<pass>]-<seconds>.png` and the cue lines of the log (`Saved/Logs/CuesTest-<mode>.log`, the lock's own output in `.lock.log`).

## md_to_itch_html.py

`py -3 Tools/md_to_itch_html.py docs/ship/itch-megajam.md > docs/ship/itch-megajam.html` turns an itch page draft into basic HTML for the itch.io description editor, which takes simple HTML but no Markdown: headings, paragraphs, bold, links, lists and inline code. The header lines before the first `---` (title, tags, download, video) and HTML comments are left out, since they go into itch's own fields; tables become bullet lists. A second `---` line ends the page text: notes after it (the Game Off page's screenshot list and update draft) are left out too. Regenerate the `.html` after editing the `.md`.

## econ_sim.py

`py -3 Tools/econ_sim.py [--check-cpp]` (Codex) models a fresh save to the end card with the line on and off, and prints a per-day table and the recommended upgrade costs and milestones; `--check-cpp` checks `Game/Upgrades.cpp` against them. `--one-tree` runs the default game (one tree per stage), `--milestones a,b,c` evaluates a milestone set, and `--richness height` with `--height-scale m` takes leaf value from the cut height like the game's climb curve; with `--milestones`, `--puffball [prices]` reports when the one-level Puffballs row is first affordable (Game Off N2) and checks `PuffballCosts` in `Upgrades.cpp`. Assumptions are named constants at the top; details in `docs/economy.md`.

## guard_shots.sh

`Tools/guard_shots.sh <label> <poses|ride> [size]` shoots the guard on the controlled ant's carried piece (Guards 3 bought before day 1 in the slot `GuardShots`, calm air, `Leaf.Cinematic 1`, HighResShot 1920x1080). `poses`: on the ground beside the nest (`Leaf.NestFoot 90 150 3`, boom 220; `SPOT` and `BOOM` override), sizes 0.05, 0.5 and 1 standing, walking and gripping, then a size-1 prize piece standing and gripping through a full gust. `ride`: a scout cuts `size` (default 1) on the windward side and rides home laden (`Leaf.PrizeTest ride`). `LOCKSLOT=<n>` takes that one lock slot. Output `Saved/RefShots/guard/<label>-<mode>-<view>.png`; the log's `Guard:` lines are printed.

## pkg_shots.sh and shadow_pairs.py

`EXE=<package>/AntTreeGame.exe Tools/pkg_shots.sh <label> <plan>` runs a screenshot plan (the `floorfar_shots.sh` format: `<seconds>|<command>` or `<seconds>|SHOT <name>`) against a packaged build: offscreen, through the Unreal lock (`LOCKSLOT=<n>` for one slot), in the save slot `SLOT` (default `cstest`), so the package's own save is untouched. The packaged run ignores `-ResX` (its window came out 888x500), so each SHOT is `HighResShot 1920x1080`. Shots and the game's log land in `Saved/RefShots/pkg/<label>-*` of this checkout (`OUT` overrides); its screenshots, logs and the slot's save stay in the package's own `Saved` folder until deleted. `uv run --with numpy --with pillow python Tools/shadow_pairs.py <sheet.png> <prefix>...` takes off/on pairs (`<prefix>-off.png`, `-on.png`), finds the L3 disc from the darkening between them (in the middle of the frame, or `WIN="x0,y0,x1,y1"`), prints how dark it is and stacks 2x crops into a sheet. It needs a still camera: pairs of a moving recruit view differ everywhere.

## n2_puffball_test.sh

`Tools/n2_puffball_test.sh <bird|flies|shots|ring|megajam> [label]` runs the puffball's acceptance tests (Game Off N2) from this tree's editor binaries through the Unreal lock, in the save slot `N2Test-<mode>` (`N2Megajam` for `megajam`, a copy of main's `Saved/SaveGames/Megajam-day3.sav.orig`), and prints the puffball, bird and fly lines of the log. `bird`: none on day 1, two or three on day 3; a burst while the bird circles (the cut button), dives (`Leaf.PuffballBurst`) and is away after a pass (walking into one) each ends its day; recruits pass a puffball on their route. `flies`: a burst scatters a test swarm 4 m away. `shots`: HighResShot 1920x1080 of a puffball from 2 m and from the nest, the burst, the HUD line, recruits passing one, the recap and the nest screen (`Saved/RefShots/n2/n2-<label>-<name>.png`). `ring`: the wind map's cream rings, the camera held 2.6 m off each puffball. `megajam`: the MegaJam save loads with Puffballs at 0 and plays its next day. `PRE` (shots) runs commands before the day starts (a size override). `EXTRA` adds commands at the start.

## Audio (`Tools/audio`)

Both scripts need numpy only and use fixed seeds, so a rerun gives the same files.

- `uv run --with numpy python Tools/audio/make_audio.py` synthesises every sound effect and loop into `Art/Audio/` (48 kHz, 16-bit). `Art/Audio/README.md` lists each file with its earshot reading. Copy the files to `Content/Leafline/AudioRaw/` as `.wavraw` afterwards (`docs/tech.md`, Audio).
- `uv run --with numpy python Tools/audio/hum_mix.py Art/Audio <out.wav> <kind> [args]` renders one source of the in-game mix at its code volume, offline (no game capture): `hum D VOL REF MAX P` (the fly hum at D m with the `bHumCarries` curve; `OFFSET=<s>` starts the loop later, for two swarms out of phase), `calm` (calm bed with music), `gust` (the gust loop at full strength), `gustbed`, `gustwarn`, `steps` (footsteps at walking speed), `add <wav>...` (a sum). Measure the results with earshot. `hum_bands.py <bed.wav> <hum.wav>...` prints how far each hum stands over the bed per third-octave band (F1, `docs/tech.md`, flies).
- `uv run --with numpy python Tools/audio/make_music.py <outdir>` renders the background music options A to C (golden pads, kalimba drift, music-box arpeggio) as seamless stereo loops at about -20 LUFS, each with a 20 s preview mixed with the wind at the in-game volumes. The default folder is `Saved/MusicOptions`. `make_music.py Art/Audio --game` writes only the three in-game files, `music_a/b/c.wav`; copy them to `Content/Leafline/AudioRaw/` as `.wavraw`. The game plays one per day in turn (`FWindTuning::MusicSounds`, `bMusic` on by default).

## zip_build.py

`Tools/zip_build.py` zips the packaged build (`Build/Windows`) for sharing, into `Build/inventivetalent_Leafline.zip` with everything under one `Leafline/` folder. Run it after `Scripts/package_win64.bat`.

```
py -3 Tools/zip_build.py                       # default paths
py -3 Tools/zip_build.py --out PATH.zip        # another name or place
py -3 Tools/zip_build.py --keep-pdb            # include debug symbols (about 360 MB more)
```

- The launcher at the top, `AntTreeGame.exe` (named after the project), goes into the zip as `Leafline.exe` (`--exe-name` changes it). It is UAT's bootstrap stub, which starts `AntTreeGame/Binaries/Win64/AntTreeGame.exe` through a path stored inside it, so its own name is free; the packaged folder `Build/Windows` keeps the original name. Players run `Leafline/Leafline.exe`.
- It leaves out `AntTreeGame/Saved/` and `Engine/Saved/` (logs with local paths, and the save game and config from test runs), `*.pdb` debug symbols and the packager's `Manifest_*.txt` files.
- It needs only Python 3 and takes about 40 s. The zip is about 0.44 GB (every package of 15 Nov).
- It writes to a `.part` file first, so an interrupted run never leaves a broken zip under the real name.
- Exit codes: 0 = OK, 1 = the zip is 1 GB or larger (over the MegaJam limit), 2 = no packaged build found.
- The build has not been tested on another PC yet. Players may need the Visual C++ Redistributable 2015–2022 x64, and Windows SmartScreen may warn about the unsigned exe.

## make_app_icon.py

`uv run --with pillow python Tools/make_app_icon.py [--preview sheet.png]` makes the game's icon, `Build/Windows/Application.ico` (16 to 256 px), from the key art (`Art/Concept/Codex/2026-11-14/key-art-v3/01-cover-copper-lead-master.png`): the ant's head and the upright leaf, a tighter crop at 16 to 32 px. UnrealBuildTool bakes that file into the game exe and UAT puts it on the launcher; it is the one tracked file under `Build/` (`.gitignore`). Pillow writes the image data fresh, so the icon carries no metadata (`strip_image_metadata.py` does not read `.ico`). The window title is `ProjectDisplayedTitle` in `Config/DefaultGame.ini` ("Leafline"; `ProjectDebugTitleInfo` blank drops the Development build's "(64-bit Development ...)" suffix).

## release_build.sh

`Tools/release_build.sh` packages the submission build from the main checkout and checks it in one run of about an hour. Run it in Git Bash from the main checkout (from any other checkout it stops at once; `--check` runs anywhere), with the editor closed and nobody playing.

```
Tools/release_build.sh                  # the submission build
DEV=1 Tools/release_build.sh            # a trial: allows uncommitted changes and the build line
Tools/release_build.sh --check [zip]    # only the fresh-folder test, e.g. on the zip downloaded back from itch
DAYS=2 Tools/release_build.sh --check   # a short trial of the fresh-folder test
```

1. **Preflight.** It refuses uncommitted or untracked files under `Source/`, `Config/`, `Content/`, `Plugins/` or the `.uproject` (other uncommitted files, such as docs or another session's tools, are only listed, and make the build line say `+dirty`), `bShowBuildLine` not `False` in `Config/DefaultGame.ini` (the F3 input view, `bInputVizKey`, stays in by the owner's decision of 15 Nov; the report notes its value), an editor open on this project, and less than 8 GB free on D:. It waits while someone plays: a packaged or `-game` run without `-RenderOffscreen`.
2. **Build.** It runs the editor build and `Scripts/package_win64.bat` through the Unreal lock, retrying while Live Coding or another run holds them. Before packaging it waits until no run is using `Build/Windows`.
3. **Zip.** It moves the previous zip to `Build/archive/` and runs `Tools/zip_build.py`. It stops with exit code 3 at 1 GB or more and records the zip's SHA-256.
4. **Frame rates.** It runs `Tools/perf_packaged.sh` and records the lock holders, because a concurrent run lowers the figures.
5. **Fresh folder.** It unzips into `D:\UnrealProjects\Leafline release test` (a path with spaces) and plays twenty unattended days from no save with the shipped defaults (`Leaf.AutoPlay 20 3 skip buy reload report quit`). It counts crash lines, rescues, missing or fallback materials and "Failed to load" lines (profiler DLLs aside), and checks that the end card is reached.
6. **Guard.** If the commit or a build file changes while it runs (a merge mid-build), the run fails: the package would be a mix.

The report and the logs land in `Saved/Release/<commit>-<time>/` (`report.md`, `build.log`, `package.log`, `perf.log`, `fresh.log`). Exit codes: 0 = all checks passed, 1 = preflight refused, 2 = build or package failed, 3 = zip too big, 4 = a test found a problem.

## perf_packaged.sh and csv_fps.py

`Tools/perf_packaged.sh` measures the packaged build at 1920x1080 in five runs:

- on the trunk with hardware ray tracing;
- in the canopy with hardware ray tracing;
- both again with `-noraytracing`, which makes the D3D12 adapter report no ray tracing, like a GPU without it;
- a short DX11 run that checks the game starts at all on DX11.

Each run walks the ant with `Leaf.AutoMove` and a wandering camera, captures frames with the CSV profiler (`CsvProfile FRAMES=N` and `EXITONCOMPLETION`), then quits by itself. `Tools/csv_fps.py` turns each capture into average, median and 1%-low fps, skipping the first 8 s.

```
Tools/perf_packaged.sh                 # Git Bash, editor closed, nobody playing the packaged build
FRAMES=3600 Tools/perf_packaged.sh     # longer captures
py -3 Tools/csv_fps.py FILE.csv        # summarise one capture
```

- Runs go through `Scripts/unreal-lock.sh`, so the editor must be closed.
- It measures `ROOT`'s `Build/Windows` (default this checkout); from a worktree pass `ROOT=D:/UnrealProjects/AntTreeGame`.
- The packaged game's `Saved/SaveGames` and `Saved/Config` are backed up to `Build/perf-backup-*` before the runs and restored after, so a playthrough in that build is not disturbed.
- Captures land in `Build/Windows/AntTreeGame/Saved/Profiling/CSV/`; `Tools/zip_build.py` leaves them out with the rest of `Saved`.

## unreal-lock.sh

`Scripts/unreal-lock.sh` runs one command while holding one of this PC's Unreal lock slots, and always releases it, also when the command fails or is stopped. At most two Unreal processes (build, cook, standalone game, editor) run on this machine at a time (`UNREAL_LOCK_SLOTS`, default 2 since 14 Nov at the owner's say; it was 1); an editor takes about 12 GB idle and 20 GB in Play, and three at once crashed with "The paging file is too small". Slot 1 is shared with other Unreal projects on this machine, whose copies of the script take only slot 1.

```
Scripts/unreal-lock.sh <holder> -- <command...>   # wait for the lock, run, release
Scripts/unreal-lock.sh --status                   # free, held (by whom, how long) or stale
Scripts/unreal-lock.sh --no-wait|--timeout <min>|--break-stale ...
```

- Slot 1 is the directory `D:/UnrealProjects/wt/locks/unreal` (`/mnt/d/...` from WSL), slot 2 `.../unreal-2`, the same for every checkout and worktree; each one's `owner` file says who holds it. `--status` lists every slot (exit 0 when one is free). `FOREST_LOCK_DIR` overrides the location (the variable names come from the project the script was written for).
- Exit code: the command's own; 75 when held and not waiting; 76 when stale; `--status` gives 0 free, 1 held, 2 stale.
- Never take or release the lock by hand. A lock taken by hand is waited on, never broken.
- It runs in Git Bash and in WSL, which share the slots. The owner file records the holder's PID with its environment: in Git Bash `pidns: msys:<Git root>` (Git Bash PIDs are not Windows PIDs) plus `winpid`, the Windows PID; in WSL the PID namespace and `boot`. A holder is stale when its process is gone; from Git Bash that is checked in its own process table and confirmed with Windows (`tasklist.exe`), a holder from another environment is judged by its Windows PID (a running `bash.exe` counts as alive), and anything taken before Windows last started is stale. A holder releasing removes its owner file before it exits, so a stale verdict stands only if the same owner file is still there after the process was found gone; a slot released (and perhaps taken again) while it was being checked is waited on, never called stale (until 27 Nov it was: waiters exited 76 and `--status` said STALE while the holder had just released). A WSL holder from since Windows started can't be checked from Git Bash: it is waited on, never broken. Git Bash owner files have no `boot` line, so older WSL copies of the script wait on them too.
- In Git Bash, stopping the wrapper (a signal, `timeout`) ends the command's whole Windows process tree: Git for Windows' `kill` stops cmd.exe together with the game or build it started. A program started detached (`start ""`, or whose parent already exited) keeps running, and the wrapper then holds the lock until the watched Unreal processes started under it have exited (from WSL that is every Windows process the command started).
- Wrapped Windows commands: `MSYS_NO_PATHCONV=1 Scripts/unreal-lock.sh <holder> -- cmd.exe /c ...` (as the scripts do), or `cmd //c ...` without that variable.
- For the editor, the wrapped command must keep running until the editor exits, or the lock is released while it still runs. `cmd //c start ""` returns as soon as the editor has started, so the lock would be released at once; `start "" /wait` should hold it, but that is untested with the editor.
- `Scripts/unreal-lock-test.sh` tests the script (about 70 s on a quiet machine, 4 min while Unreal runs; 77 checks in Git Bash, 27 Nov), with a lock under `Saved/locktest` (`LOCKTEST_DIR` picks another directory), never the real one.

## RunGame.bat

`Scripts/RunGame.bat <logname> "<execcmds>" ["<extra args>"]` starts the game standalone from the editor binaries, without packaging. Run it through `unreal-lock.sh`, e.g. `MSYS_NO_PATHCONV=1 Scripts/unreal-lock.sh run -- cmd.exe /c 'D:\UnrealProjects\AntTreeGame\Scripts\RunGame.bat' Standalone.log "Leaf.AutoMove 1" "-LeafSlot=Test "` (the space after the slot name matters, see the top of this file).

## Reference screenshots (`Tools/ref_shots.sh`)

`Tools/ref_shots.sh <label>` takes five fixed views on seed 517192 (day 1, morning shift) from the editor binaries, without packaging. Each view runs with hardware ray tracing and with `-noraytracing`. Files land in `Saved/RefShots/<label>-<view>-<rt|nort>.png`. The views:

- `trunk`: up the trunk into the crown, framed like concept image 01.
- `canopy`: on a twig in the canopy.
- `base`: from the nest at the trunk base.
- `junction`: limb 21 where it leaves the trunk, looking down at −80°. This was the black wedge of the look pass.
- `sunward`: the trunk's lee side, looking along the bark toward the low sun. This was the amber wash of the owner's shot 1.
- `bough` (sweeps only, not in the default set): bough 55, 30 cm radius.

Every run uses the save slot `RefShot` (`-LeafSlot=RefShot`), never the owner's colony. The script stops with exit code 3 if `Saved/SaveGames/Leafline.sav` changes while it runs. The editor must be closed: runs go through the Unreal lock. About 30 s per shot.

Options (environment variables):

- `ONLY="junction sunward"` takes those views only. `NO_NORT=1` skips the runs without ray tracing.
- `LOOK="Leaf.Bark 0,Leaf.Tune look SkyLightIntensity 3"` runs any console commands before the view is placed. Write colours with semicolons, e.g. `(R=0.75;G=0.85;B=1.15;A=1)`.
- `PITCHES="-80 -45 -10 25 60"` sweeps the camera pitch at each view. Files are named `<label>-<view>-p<pitch>-<mode>.png`.
- `SHIFT=2` takes the views at noon by sending the first worker home with a fragment first. `SHIFT=3` (evening) is in the script but unverified.
- `TRUNK_T`, `TRUNK_PITCH`, `CANOPY_BRANCH`, `CANOPY_HEADING`, `BASE_HEADING`, `BASE_PITCH`, `JUNCTION_BRANCH`, `JUNCTION_T`, `JUNCTION_HEADING`, `JUNCTION_PITCH`, `SUN_HEADING`, `SUN_PITCH`, `BOUGH_BRANCH`, `BOUGH_T`, `BOUGH_HEADING` and `BOUGH_PITCH` move the views.

`Tools/ref_shots.sh --probe "<commands>" [seconds]` runs the game once with those commands and no screenshot, then prints the `LogLeafline` lines. Examples: a teleport's branch radius, or `Leaf.LightInfo`. After a teleport, `Leaf.LightInfo` logs the camera position and yaw, which gives the branch heading.

Parallel use:

- All runs share `Saved/Logs/RefShot.log`.
- All runs share `Saved/RefShots/.marker`, which a run uses to pick out its own screenshot. A concurrent run can therefore lose its screenshot ("no screenshot").
- Bash reads the script while it runs, so don't edit it in place while a run may be executing. Write a new file and move it into place.

Findings and values from the look pass: `docs/reviews/look-shots.md`.

## idle_shots.sh

`ROOT=<tree> Tools/idle_shots.sh <label> [nest|close]` shoots the idle ant (P7) in one standalone run, save slot `IdleShots`, seed 517192, calm wind, no bird, cues off, boom 60: the scout standing at the nest with two unpossessed ants waiting beside the entrance (`Leaf.AntIdle spawn 2`), one `HighResShot` a second from 3 to 28 s, the idle off and on, then the scout on the trunk with a piece. The tree needs binaries with the P7 code and `M_Ant3` (and `SM_Ant3`) in its content, so it is run on main after the merge (`ROOT=D:/UnrealProjects/AntTreeGame`). Output: `Saved/RefShots/<label>/NN-<what>.png`, the idle events and the number of `AntIdle trace` lines of `Saved/Logs/IdleShots.log`. `close`: boom 30, camera aimed down toward the trunk, a groom and a head turn forced at known times with `Leaf.Tune idle` (frames inside both, times measured on 27 Nov), a 5 s grip (no idle), then the scout on the trunk with a piece during `Leaf.Shot orbit` (head level, antennae working); 14 shots. Without assets, `Leaf.AntIdle log` in any run gives the values alone.

## Material code (`Tools/materials`)

The look-pass bark `M_TreeBark2` is three Custom HLSL nodes; their code is kept here, not only in the asset:
`bark2_bark.hlsl` (colour, roughness, world-space normal, AO), `bark2_cut.hlsl` (camera cutaway and buried bark,
the opacity mask outside the shadow pass) and `bark2_keep.hlsl` (the shadow pass: buried bark only). Edit the files,
then have the main session push them into the material over unreal-mcp (`ProgrammaticToolset.execute_tool_script`;
the script environment can read files but has no `exec`, so the script body is pasted). `build_bark2_mcp.py` builds
the material from scratch (`MODE='build'`, only under a new name) or replaces the three nodes' code (`MODE='code'`);
`mpc_view_params_mcp.py` adds the cutaway scalars to `MPC_View`. Lessons from 13 Nov: a new Custom node already has
one unnamed input, and its `Inputs` and `AdditionalOutputs` arrays only take when the existing elements are sent back
exactly as read and one element is added per call; the vertex colour node's main output is RGB only (alpha is the `A`
output); and setting only a node's `Code` did not always mark the package dirty, so nudge a material property before
`save_assets`.

## Build info (`Tools/write_buildinfo.sh`)

Writes `Content/Leafline/UIRaw/buildinfo.txt` (short commit, `+dirty` if tracked files have uncommitted changes, and the time). The HUD's faint bottom-left line starts with it; without the file it says "dev build". The file is staged with the UIRaw folder and ignored by git. Run it right before `Scripts/package_win64.bat`; `Tools/release_build.sh` does. The line is off in the submission build (`bShowBuildLine=False`); `Leaf.BuildLine 1` shows it while playing.

## L1 treetop and shadow shots (`Tools/l1_shots.sh`)

`Tools/l1_shots.sh <label> ["<commands, ';' separated>"] [views] [suns]` takes the L1 views on the old giant (a fresh colony's first tree, slot `RefShot`), wind calm, no bird, no HUD, at morning, noon and evening sun (`Leaf.Tune look SunTimeOverride 0 / 0.5 / 1`), at 1920x1080 (`SHOTCMD`, below). Views: `nestup` (the nest, looking up the trunk), `floor` (40 m up the trunk, meant to look down at the floor; it lands on bark, kept for comparison), `40up` (40 m up, into the crown), `topdown` and `topacross` (the top of the tree, `Leaf.Goto 0 0 40000`, looking down over the crown and level across it), `reveal` (`Leaf.Shot reveal` at 6 s: the whole tree from outside). Output `Saved/RefShots/l1-<label>-<view>-<m|n|e>.png` and the plan beside them; `uv run --with pillow python Tools/l1_sheet.py <label> [views]` makes a contact sheet (rows views, columns morning, noon, evening). Examples: `Tools/l1_shots.sh crown "Leaf.Delay 1 Leaf.CrownTop 1"`, `Tools/l1_shots.sh grove "Leaf.Tune look bGroveShadows True" "nestup topdown reveal"`.

`Tools/l1_perf.sh <label> [extra game args] ["<commands>"]` measures a look switch's cost: CSV profiler captures (`SECS`, default 6 s) with `TUNE_OFF` and `TUNE_ON` (default `Leaf.Tune look bGroveShadows False|True`) alternated twice at each spot (`SPOTS` nest, 40, top) and sun (`SUNS` 0 1), then the median frame and GPU ms per capture and per spot, the Unreal processes running and the GPU's use (nvidia-smi) over the run. Output `Saved/RefShots/l1perf-<label>/`. On a loaded machine trust the GPU column.

`Tools/combined_checks.sh <perf|shots|clash|knots> [label]` runs the combined checks with every look item on (29 Nov): a fresh colony on base seed 1112, day 2, calm wind, no bird, slot 3 of the Unreal lock by default (`LOCKDIR`, `LOCKSLOTS`). `perf`: on the three trees (`Leaf.Move`), at the nest (`Leaf.NestFoot 0`), mid-trunk (`Leaf.Teleport 0 0.45`, looking up) and the crown (`Leaf.Teleport 0 0.97`, looking down), CSV captures with all off and all on alternated twice, the switches set and the ant placed again before each capture (the crown top regrows the tree), morning sun; median frame and GPU ms per capture and per spot. `shots`: all on, ground, mid-trunk, crown, top, nest and two nest growth views, noon and evening, on the three trees, 1920x1080. `clash`: pairs with one item off (the nest grown with `Leaf.Give 3000`, paths and shrubs off, growth off; crown top on/off; grove shadows on/off in the evening), HUD on. `knots`: `Leaf.KnotWalk` over knots 2, 5 and 4 of tree 1 (54 walks), all on (`CASE=off`: all off; `DENTS=1`: knot dents on as well, `Leaf.KnotDents 1` without `force`, and the summary keeps the dent lines). `PERFTREE=n` measures one tree per run: cmd refuses a command line over 8191 characters, and `exec <file>` does nothing in this build. The ON and OFF lists at the top of the script are the console commands for each item. Output `Saved/RefShots/combined-<mode>-<label>/`.

`Tools/knot_plans/` (knot dents check, 29 Nov) holds `floorfar_shots.sh` plans on tree 1 of base seed 1112 (day 2, calm wind, no bird; `setup.inc` is the shared start, pasted into each plan): `look_noon.txt` (the ant sitting in knots 1, 2, 3, 14 and 19 at noon, dents off then on: play camera, `Leaf.KnotView` from 2 m and from 64 cm), `look_grazing.txt` (knots 14 in sun and 2 in shade from 12 degrees below and above along the trunk, very low and side on), `bark_pair.txt` (dents off, the same trunk spots: run once per material to compare the bark) and `shadow_diag.txt` (knot 14 in sun with dents on, through the shadow paths: ray-traced shadows, virtual shadow maps off, short-range AO, contact shadows; turning ray-traced shadows on stalls the game about 8 s, so two shots can land in one frame and the names after them shift: check the log's `HighresScreenshot` numbers). Run with `SHOTCMD="HighResShot 1920x1080" Tools/floorfar_shots.sh <label> Tools/knot_plans/<plan>`.

`Tools/floorfar_shots.sh` takes `SHOTCMD` (default `HighResShot 1`) for each `SHOT` line: the game's window ignores `-ResX` passed in the extra arguments (RunGame.bat splits it at `=`), so `SHOTCMD="HighResShot 1920x1080"` fixes the size.

## f7_prompt_shots.sh (F7: one prompt size)

`Tools/f7_prompt_shots.sh <1080|1440|2000> [label]` (29 Nov) runs one standalone game from this tree's editor binaries in the save slot `F7Test` (a fresh colony, day 1 on the trunk, calm, no bird, keyboard icons, two test lines; through the lock, `LOCKDIR` / `LOCKSLOTS` for a named slot) and shoots each bottom prompt forced with `Leaf.PromptShot` (cut, gust grip, ride, fire on the usual line; shift and ride as the large prompt; the urgent "Grip!"), first with `bPromptSizeMatch` off, then on, at 1920x1080, 2560x1440 or 2000x1125 (`HighResShot WxH`; the offscreen window itself stays small). Prints the `PromptShot sizes at ...` lines. Output `Saved/Logs/F7Test-<label>.log`, shots `Saved/RefShots/f7/f7-<label>-<off|on>-<prompt>.png`.

## f6_knot_sight_test.sh (F6: meet a knot before being told to use one)

`Tools/f6_knot_sight_test.sh <walk|relaunch|gust> [label]` (29 Nov) runs one standalone game from this tree's editor binaries in the save slot `F6Test` (tree 1 of base seed 1112, day 2, calm held, no bird; through the lock, so set `UNREAL_LOCK_SLOTS` / `FOREST_LOCK_DIR` as told) and prints the knot lines of the log. `walk`: the ant 9 m below trunk knot 2 walks up past it (`Leaf.GoKnot 2 0 900`, `Leaf.AutoMove 1`), the first-sight hint shows once (three shots), a walk past limb knot 5, the day ends (saved), `Leaf.ReloadColony`, the same two walks: no hint. `relaunch`: no reset, a new game on the slot `walk` left: the walks again, no hint (the flag came from disk). `gust`: a gust warning with the ant on the far side of the trunk from the lowest trunk knot whose far side is within 5 m, 3 m down facing up (`Leaf.KnotSight behind trunk 300`: knot 39, 5.3 m, hidden by the wood): no knot hint; then a 6 s warning with the ant 3 m below knot 2 facing it: the knot hint shows (shots in the warning and the gust) and counts as the first sight, so a later calm walk past knot 5 shows nothing. `OFF=1` runs a plan with `Leaf.Tune day bKnotFirstSight False` (label `off`). Output `Saved/Logs/F6Test-<mode>-<label>.log`, shots `Saved/RefShots/f6/f6-<mode>-<label>-<name>.png`.

## Floor shots (`Tools/floorfar_shots.sh`)

`ROOT=<tree> Tools/floorfar_shots.sh <label> <plan> [extra game args]` runs one standalone game from that tree's editor binaries (slot `RefShot`, through the Unreal lock) and saves each `SHOT` of the plan as `Saved/RefShots/<label>-<name>.png`. A plan is a text file with one step per line, `<seconds>|<console command>` or `<seconds>|SHOT <name>`; several `0|` lines run in order before the first delay. Plans from the floor pass (`docs/briefs/floor-from-above.md`) are in `Tools/floorfar_plans/`: `final.txt` (the owner's pose, 22 and 120 m up, the nest, fog at five times the density), `accept.txt` (M_Ground2 against M_Ground), `perf.txt` (CSV frame-time captures; pass `-noraytracing` as the extra argument for the second set; summarise with `py -3 Tools/csv_fps.py --skip 1`), `ring.txt` (the near-to-far blend straight down), `shafts.txt` (fog start regression on the light-shaft views). Later plans: `haze.txt`, `haze2.txt`, `tune.txt` and `climb.txt` (haze and fog candidates), the `relief*.txt` plans (the relief pass; `relief_final.txt` checks the defaults against relief off), and `ui.txt`, `ui_extra.txt` and `ui_skin.txt` (the UI polish of 15 Nov: every menu and between-day screen at 1920x1080, 1280x720 and 2560x1440 with keyboard and pad prompts, the wind panel's bird line, and the placeholder skin from `Tools/ui_test_skin.py`). For look comparisons hold the wind calm first (`0|Leaf.Tune wind CalmMin 400`, `CalmMax 400`, `StreakCount 0`, `0|Leaf.Cues 0`): the gust's dust front otherwise drifts through every 15 s or so.

## Video shots (`Tools/video_capture.sh`)

`bash Tools/video_capture.sh <shot> [label]` films one shot of the MegaJam video (`docs/ship/video.md`). Each shot goes to its own clip, so takes can be judged one by one. Output goes to `Saved/VideoCap/shots/`:
- `<shot>-take<N>.mp4`: 1920x1080, 60 fps, H.264, no sound;
- a contact sheet (`.jpg`);
- the game's events with their game time (`.log`).

How it runs:
- Through the Unreal lock (the editor must be closed).
- From the editor binaries, offscreen. It never takes the screen.
- In the save slot `Video`, and it checks that `Leafline.sav` is unchanged.

The frame dump: Unreal's own (`-dumpmovie`, with a fixed 1/60 s step and `-ForceRes`). Every frame is exactly 1/60 s of game time however long it takes to render, so camera shots, `Leaf.Delay` and `Leaf.Slomo` keep their timing. It renders about 4.5 frames per real second, so an 8 s shot takes about 2 minutes plus startup. The PNGs, about 3 MB each, land in `Saved/Screenshots/WindowsEditor`; the engine ignores a configured folder. They are encoded and deleted straight after each run.

Commands:
- `bash Tools/video_capture.sh list` lists the shots: `ant tree climb cut wind ride harvest recap bird move spire end`.
- `all` films every shot once; the bird only with `BIRD=1`.
- `reel` joins every take into `Saved/VideoCap/reel.mp4`, each labelled with its name, for choosing.
- `--probe <shot>` runs the steps without filming and prints the events with their game time, to place the window of a shot that waits on an event (the recap).
- `--dry-run <shot>` prints the console commands.

Environment:
- `DUMP_AT` / `DUMP_LEN` override a shot's window (game seconds).
- `SEED` and `SPIRE_SEED` choose the trees.
- `EXTRA` adds console commands at the start.

The shots are defined in `shot_def` at the top of the script.

Later additions (14 Nov evening):
- Calm shots set long calm spells (`Leaf.Tune wind CalmMin/CalmMax 90` before the day starts), so no gust streaks cross them.
- Filming windows sit inside the camera moves, because the camera's return to the player's view at the end of a move jumps in a clip.
- `all` films `SHOTS_ALL` (default: spire ant tree climb cut wind recap end).
- **Sound (`AUDIO=1`, or `--sound <shot> <take>` for an existing take).** A second, real-time run plays the shot's sound while ffmpeg records the VB-Audio cable. Three `Leaf.Sound ui_confirm` clicks before the window line the recording up with the frames.
  - A `-game` run cannot be told its output device: the editor's audio-device setting is not loaded in `-game`, and there is no console variable.
  - So Windows must send `UnrealEditor.exe` to "CABLE In 16ch (VB-Audio Virtual Cable)": Settings > System > Sound > Volume mixer. That also silences PIE in the editor until it is reset there.
  - Without that routing, the sound plays on the default device and no clicks are found.

## Video edit (`Tools/video_edit.py`)

`py -3 Tools/video_edit.py` cuts the video together from the takes (the Windows ffmpeg and ffprobe on PATH, with drawtext). It reads the cut list `docs/ship/video_cut.txt`, one line per clip: `<take> <in> <out> | <caption>`, or `@title TEXT`, or `@end A / B / C` in place of the caption.

Output and speed:
- By default it writes a 720p, 30 fps draft to `Saved/VideoCap/draft_720p.mp4`, in about 15 s.
- `--final` writes 1920x1080 at 60 fps to `Build/Video/leafline_megajam.mp4`.

What it does:
- hard cuts, a fade from black at the start and to black at the end;
- captions in Roboto Medium (the HUD's font), lower left;
- the takes' own sound where present, silence otherwise, normalised to −14 LUFS;
- prints the duration and whether it is inside the jam's 30–60 s.

Cut-list options (14 Nov, late): after `<out>`, a clip may carry `zoom=1.45` (enlarge), `zoomto=1.6` (push in from `zoom` to that value over the clip), `cx=` / `cy=` (the zoom's centre as fractions of the frame) and `box=1` (a dark box behind the caption, for clips where it lies over HUD text).

More in `video_capture.sh` (14 Nov, late):
- `--stills <shot> "<t1 t2 ...>" [label]` takes one frame at each game time and tiles them into `Saved/VideoCap/stills/<shot>-<label>.jpg` with the events log beside it. It takes about a minute. Use it to find a shot's timing and framing before filming. `RUN_FOR=<seconds>` makes a probe or stills run last that long.
- Shot `colony`: recruits coming down a trail with their pieces. It lays two lines with `Leaf.TestLines 2 0.6 climb`; the scout rides 3 s up one and stops. Vary it with `LINES`, `COLONY_AT`, `COLONY_AIM`, `COLONY_BOOM`, `COLONY_RIDE` and `COLONY_STRAFE` (steps the scout off the trail so the recruits are seen apart; the take in the cut used 0.5 with aim `up 20`).
- Shot `recap2`: the recap earned from three real lines, then the nest and a Brood purchase from that haul. `RECAP_AT` is the recap's game time (10.5 s, from `--probe recap2`).
- `Leaf.TestLines` lays only one line with `any` or `sheltered` on day 1's sparse low boughs (a single candidate leaf); `climb` picks the lowest leaves on different boughs.

From a package (29 Nov): `GAME_DIR=<package folder> bash Tools/video_capture.sh ...` runs that package's `AntTreeGame.exe` instead of the editor binaries, and reads frames, logs and the save check from the package's own `AntTreeGame/Saved`. Film from a copy of the package (e.g. the video worktree's `Build/Pkg`), never from the folder the owner plays. The `puff` shot stages a puffball burst during a dive (`PUFF_*` variables in the script).
`Tools/itch_shots.sh` takes `PKG=<package folder>` the same way; `PKG_OWN=1` skips its wait for other running games (an agent's own copy shares no Saved folder with the owner). The Game Off page's plans are `Tools/itch_plans/gameoff_{play,tree,bird,puff}.txt`.

Sound, as it works since 15 Nov:
- `bash Tools/video_capture.sh --sound <shot> <take>` adds sound to an existing take; `AUDIO=1` records it right after filming. Pass the same environment variables the take was filmed with (for example `WIND_AIM`, `COLONY_STRAFE`, `COLONY_AT`, and `DUMP_LEN_OVERRIDE` for a changed window length).
- The sound run puts its three marker clicks just after the window. Since 15 Nov (evening) its game time follows the real clock (`MaxDeltaTime` 0.25 s, frame rate uncapped), so it stays in step when the machine is busy; `SOUND_CLOCK=fixed` brings back the fixed 60 frames per second, which needs the game to hold that rate. The check after the pass compares the clock times of the scripted steps in the log with their game times.
- Since the music is in the game (15 Nov), film with `EXTRA="Leaf.Tune wind MusicVolume 0"`: each take would start its day's track anew and the music would jump at every cut. `video_edit.py --music Art/Audio/music_a.wav --music-db <dB>` lays one track under the whole film before the loudness gain (`--music-start` picks where in the track the film begins). `Tools/video_music_gain.py <recording> <track> [skip seconds]` (run with `uv run --with numpy python`) measures `<dB>` from a recording made with the music on.
- It prints the drift between game time and the clock. More than about 50 ms is flagged, and means the sounds may sit off the picture.
- `video_edit.py` cross-fades the takes' sounds at the cuts, can lower the constant beds (wind, rustle, pad) by `--bed` dB (off by default: the expander made the pad cut in and out), puts the loudest three seconds at `--loud` (default −10 LUFS short-term) with one gain, and limits the peaks at `--peak` (default −1.5 dBFS). `vol=<dB>` on a clip changes that clip's level.

## itch_shots.sh

`Tools/itch_shots.sh [label]` takes the itch page screenshots from the packaged build (`Build/Windows` in the main checkout), so the page shows exactly what players download. One run of `Tools/itch_plans/main.txt` gives 20 shots in about 3.5 minutes (2 min 45 s of game run), at 1920x1080 with the HUD as players see it: cutting (2), carrying (2, plus one on a scent trail), the wind map (2), a gust (2), the recap, the nest with Brood bought, hero shots on the tall spire in evening light (4, an orbit round the ant on limb 26), up the spire from its roots, the floor and grove from 60 m up the old giant, and the line (3, recruits passing the scout).

```
Tools/itch_shots.sh rc1                 # -> Saved/ItchShots/rc1/<nn>-<name>.png and sheet.jpg
BIRD=1 Tools/itch_shots.sh rc1          # also Tools/itch_plans/bird.txt (the bird shots)
PLAN=Tools/itch_plans/other.txt Tools/itch_shots.sh x   # any plan in the same format
```

- Plans use the format of `Tools/floorfar_shots.sh`: `<seconds>|<console command>` or `<seconds>|SHOT <name>`, game seconds from launch, `0|` lines run in order at launch.
- The game runs offscreen (`-RenderOffscreen`, never takes the focus) in the save slot `ItchShots`, through `Scripts/unreal-lock.sh`. It waits while any `AntTreeGame.exe` runs (the owner playing).
- The packaged game's `Saved/SaveGames` and `Saved/Config` are backed up to `Build/itchshots-backup-*` first and restored after, also on failure. During the run its `GameUserSettings.ini` is set to 1920x1080 windowed: with the owner's 1280x720 windowed-fullscreen settings `-ResX/-ResY` lost and the shots came out 888x500.
- Shots are stripped of metadata (`Tools/strip_image_metadata.py`); the contact sheet uses Pillow through `uv run --with pillow`. A shot that is not 1920x1080 is reported.
- Wind held calm (`Leaf.Tune wind CalmMin 400`, `CalmMax 400`, `StreakCount 0`) except the forced gust; `Leaf.BuildLine 0` hides the build line; `Leaf.PadIcons 0` shows keyboard prompts; `Leaf.Bird 0` for the whole run (the plan also plays later days, where the bird is out and its hint line covers the top of the frame; with recruits on it first comes on day 2; the bird shots are in the `BIRD=1` run).
- Timing: every tree regrow (`Leaf.ResetSave`, `Leaf.Move`, `Leaf.StartDay`) stalls the game about 1.5 s and `Leaf.Delay`'s clock jumps over the stall, so steps right after a regrow chain fire together; the plan keeps several seconds of buffer after each chain. `Leaf.NewDay <seed>` and `Leaf.StartDay <day> <seed>` keep the current stage's tree with one tree per stage on; after `Leaf.ResetSave` the day is on stage 1's tree, the old giant (seed 675856).
- It uses `ROOT`'s packaged build and writes to `ROOT`'s `Saved/ItchShots/<label>/`; `ROOT` defaults to the script's checkout, so from a worktree pass `ROOT=D:/UnrealProjects/AntTreeGame`. The hero and scale shots are taken without the HUD (`showhud` in the plan, owner 15 Nov). A `jpg/` folder next to the PNGs holds JPEG copies (quality 92, 0.3-0.6 MB) for the upload: itch.io takes screenshots up to 3 MB and the PNGs reach 3.1 MB.

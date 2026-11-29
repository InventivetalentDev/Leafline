# How agents work this weekend (Game Off, 27 Nov to 1 Dec)

For every agent the main session starts. Your package is one section of `docs/briefs/gameoff-weekend.md` (P1 to P8, L1 to L6); read that section, `CLAUDE.md`, and the parts of `docs/tech.md` and `docs/design.md` your package touches.

## Where you work

- You run natively on Windows, in your own git worktree on your own branch (T3 made it for you). Shells: Git Bash or PowerShell. Paths are `D:\...` / `/d/...`, never `/mnt/d/...`.
- The helper scripts are being ported from WSL to Git Bash (branch `t3/port-helper-scripts-git-bash`). Before your first test run, `git merge main` to pick the port up once main has it; if `Tools/tree_test.sh` still contains `wslpath`, the port is not on main yet: ask main instead of porting it yourself.
- Touch only the files your package needs. The main session merges every branch into `main`; conflicts in shared files (tuning structs, the HUD, `docs/tech.md`) are expected and main resolves them, so keep your changes in those files small and local.
- Never edit `.uasset` or `.umap` files and never open the Unreal editor: main is the one writer for binary assets and the only one who runs the editor. If you need a material, mesh or other asset change, write its source (HLSL under `Tools/materials/`, a Blender script under `Tools/blender/`) plus exact steps, and main builds it.

## Building and running in your worktree

`Scripts/build_editor.bat` and `Scripts/RunGame.bat` work from any worktree (RunGame uses its own folder; for the build, call the engine directly with your project path). Every build and every game run goes through the machine-wide lock, which allows two Unreal jobs at a time across all agents:

```
W=$(cygpath -w "$PWD")
Scripts/unreal-lock.sh <your-name>-build -- cmd //c "C:\\Program Files\\Epic Games\\UE_5.8\\Engine\\Build\\BatchFiles\\Build.bat" AntTreeGameEditor Win64 Development "-project=$W\\AntTreeGame.uproject" -waitmutex -NoHotReloadFromIDE
ROOT="$PWD" HOLDER=<your-name> Tools/tree_test.sh auto20
```

`-NoHotReloadFromIDE` lets a worktree build while the editor on main runs Live Coding (each worktree builds into its own Binaries). Do not set `MSYS_NO_PATHCONV` for the build: `cmd //c` then reaches cmd literally and only opens a prompt.

**Disk.** T3 makes worktrees on C:, which is nearly full. Before your first build, ask main to point your worktree's `Intermediate`, `Binaries` and `Saved` at `D:\UnrealProjects\wt\build\<worktree>\` with junctions (main does it in a minute), unless main already said it has. Check `df -h /c` before every build or run and stop if C: has under 8 GB free (the overseer's floor; 5 GB once your Intermediate, Binaries and Saved are all junctioned to D:, since your runs then barely write to C:).

(check the exact forms in `docs/tools.md` after the port; `Scripts/unreal-lock.sh --status` shows who holds the slots). The first build in a fresh worktree compiles the whole game module; later builds are incremental. Disk is short (C: and D: have about 30 GB each): do not package, and do not keep extra copies of builds.

## The weekend's rules for gameplay changes

1. **Every change gets an off switch**: a field in the system's tuning struct (`Leaf.Tune <system> bYourFlag`) and, where the brief names one, a `Leaf.` command. Add commands to the table in `docs/tech.md`. New console commands only before a full build, never via Live Coding.
2. **Default.** Implement with the switch, run the package's acceptance test from the brief with it on and off, and report the numbers. Set the default to on only if the test passes; main confirms at the merge. This holds for look items too (the owner, 29 Nov): a change that passes its tests goes on by default and the owner vetoes; nothing waits for the owner's yes. Whatever you ask the owner to try or judge, give the exact console command that turns it off in the packaged game.
3. **The baseline.** Main recorded a twenty-day unattended run (`Tools/tree_test.sh auto20`) on `main` of 27 Nov; the numbers are in `docs/plan.md` under M8. Compare yours with it, and report the haul two ways: all twenty days and days 1 to 15 (baseline auto20 1497.2 / 1091.0, auto20hold 1447.4 / 1051.4), because days 16 and 18 are gust wipe-outs that land differently whenever the colony's pace changes. A change that moves the haul by more than about 10 %, or adds rescues or Fatal lines, is reported, never quietly retuned.
4. Log gameplay events in `LogLeafline` so they can be checked from the log. All in-game text in plain English, the existing hint style.
5. No design guesses. If the brief leaves a design choice open, write the question with your recommendation in your report (or stop and ask main if you cannot go on), and main sends it to the overseer.

## Committing and reporting

- Small commits on your branch; messages end with the attribution line for your model (for example `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`). Do not push and do not merge into `main`. The repo is public: no email addresses, secrets or codes in files or messages.
- Update `docs/tech.md` (how it works, the switch, the command) in your branch.
- Your final report, in this order: branch and final commit; what changed (files, the switch, its default); the acceptance test with numbers, beside the baseline; what the owner must judge by playing; open questions. Screenshots and logs by absolute path.

**Stopping a job.** Stopping a background Bash task (TaskStop) does not kill its Windows `bash.exe` children, so a lock waiter or wrapper can live on and take a slot later. Let runs finish where you can; if you must stop one, check `Scripts/unreal-lock.sh --status` afterwards and stop the leftover waiter or game explicitly. Never swap `unreal-lock.sh` (for example by `git merge`) while a wrapper from that checkout is running.

**Lock slots.** Agents use the default two slots only. Slot 3 and up are main's (main packages there); never set `UNREAL_LOCK_SLOTS` above 2 unless main gives you a named slot for a named job (then use `FOREST_LOCK_DIR=D:/UnrealProjects/wt/locks/unreal-<n> UNREAL_LOCK_SLOTS=1`, exactly that slot). Merge main to get the current `unreal-lock.sh`; older copies report false STALE.

**Commit signing (28 Nov).** If `git commit` fails with "1Password: agent returned an error", do not bypass signing. Leave your work staged, save a patch copy in `D:\UnrealProjects\wt\patches\`, tell main, and carry on with what needs no commit (runs, shots, reviews) until the owner has fixed the agent.

**Noticed and found (overseer, 28 Nov).** When the owner says something is not noticed or not found, the fix is in the world first: where it is, how it looks, how it sounds, when it appears. A HUD marker is the last resort, not the first. (The fly pointer was removed for this reason; the puffball keeps only a short-range pointer while the bird is out.)

**Never touch the owner's desktop (owner, 29 Nov).** No test, capture or script may move the real cursor, send real mouse or keyboard input (`SendInput`, `mouse_event`, `keybd_event`, `SetCursorPos`, AutoHotkey, pyautogui and the like) or take window focus on the owner's desktop: the owner works on the same machine while agents run, and injected clicks land in their windows. Input tests go through the game's own injection (a `Leaf.*` console command or a test hook that feeds the input path inside the process) or through messages posted to the game's own window only. Start test games without taking focus where possible (`-RenderOffscreen`, or windowed and unfocused). Reading input state (`GetAsyncKeyState`) is fine; sending input is not. Anything that truly needs a real mouse or keyboard goes on a list for the owner to try by hand. The same goes for sound: test and capture runs play no sound on the owner's speakers (start them muted, e.g. `-nosound`, unless the test is about sound), and no agent changes or asks for a change to the owner's audio devices or Volume mixer without the owner's yes in that session (29 Nov: a capture run played the game's sound on the owner's speakers for about two minutes).

**Graphics come from Codex (owner, 29 Nov).** Not only icons: every drawn 2D picture (backdrop, panel art, emblem, illustration, screen background) is made by Codex, within the project rules (generated by script or as flat art, nothing licensed, listed in `docs/sourced-assets.md` where needed). A Claude agent may lay it out and wire it in, with a plain placeholder until Codex's art lands, but does not draw it, in code or by script. The 3D world (tree, bark, leaves, ground, sky, effects) stays procedural as before.

**Icons come from Codex (owner, 28 Nov).** Every new or changed HUD icon is made by Codex, in the style of its 15 Nov set (`Art/UI/codex-icons/`), not drawn by a Claude agent in code or by script. A Claude agent wires them in and may use a placeholder until Codex's icon lands. Set 2 (fly, fly clinging, knot, puffball, up/down arrows, ring, bird away, shift mark) replaces the script-drawn `Icon_Fly` and `Icon_Puffball`.

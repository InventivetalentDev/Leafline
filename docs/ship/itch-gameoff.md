# itch page text: Game Off 2026

<!-- Owner: fill the bracketed placeholders. This page can keep getting dated updates until Tue 1 Dec 2026, 22:37 CET; the MegaJam page stays frozen. Each [screenshot: ...] line says what that picture should show; replace it with the image. -->

**Title:** Leafline
**Short description:** You're a leafcutter ant on a giant tree. Send your loaded ant home and shift to the next worker.
**Tags (suggested):** Singleplayer, 3D, Procedural Generation, Ants, Unreal Engine
**Platform:** Windows
**Theme colours (owner, 15 Nov, "Evening bark"):** BG `#16110D`, BG 2 `#211A14`, Text `#EFE6D2`, Link `#9BD36A`
**Download:** `inventivetalent_Leafline.zip` (0.47 GB). Unzip it and run `Leafline/AntTreeGame.exe`.
**Video:** https://www.youtube.com/watch?v=lo9zXlSoQFE
**Source code:** [github.com/InventivetalentDev/Leafline](https://github.com/InventivetalentDev/Leafline)

---

## About

You're a leafcutter ant on an enormous tree. Climb, lay a scent trail and cut a piece from a leaf. A bigger piece is worth more, but it slows you down and catches the wind like a sail. Send your ant home, shift to another, and let your recruits follow your trails and harvest along them.

[screenshot: an ant carrying a leaf piece up the bark, its coloured scent trail behind it]

## The jam theme: SHIFT

Leafline is my entry for Game Off 2026, whose theme is "SHIFT":

- **You shift from ant to ant.** Tap Tab to shift to any of your workers out on the tree, even one walking home with its piece. In the harvest at the end of the day, Tab shifts you to a recruit's view as the recruits carry their pieces down your trails.
- **The colony shifts to a new tree as it grows.** Cut leaves don't grow back, so the colony climbs higher, into stronger wind. At its second and third milestones it moves to a new, taller tree.
- **A day is a set of shifts.** Three workers go out each day, and the light moves from morning to evening with each one.

[screenshot: the harvest from a recruit's view, a file of ants carrying pieces down the trunk]

## What's in the game

- **Shift to any ant.** Tab takes you to another worker out on the tree. Move to take over one that's walking home.
- **Trails by colour.** Each trail has its own colour (blue-green, pink, violet, blue, white), and the game names a trail by it: "Flies on the pink trail". Yesterday's trails stay for one more day as faint old trails you can still ride.
- **Short trails for recruits.** When you send a piece home, the loops and detours of your walk are cut out, so recruits take the short way.
- **Clean cuts.** Ticks on the cut arc mark the leaf's veins. Let go on a vein for a clean cut, worth 15% more.
- **The safe mark.** A white mark on the cut arc shows how big a piece can get before a gust takes it: green up to the mark, red beyond.
- **Shelter knots.** Hollows in the bark where a branch once was. Nothing reaches an ant inside one: no gust and no bird.
- **The bird.** From day 2 it rides the wind and swoops at ants carrying pieces on exposed bark. It never touches them; its wing gust knocks them off. Grip or get into shelter when it dives, or drop your piece in the open to draw it away.
- **Puffballs.** Buy them in the nest, and on bird days they grow on the branches near your trails. Burst one and the bird stays away for the rest of the day.
- **Flies, from day 4.** They wait on your trails where the air is still and pester ants until they drop their piece. A gust pins them to the bark: walk past them then, or walk your ant at them and they scatter. Guards, bought in the nest, ride the pieces and keep flies off.

[screenshot: the cut arc on a leaf, with the vein ticks and the white safe mark]

[screenshot: a puffball on a branch, or a fly swarm on a trail, with the HUD row that points to it]

## How to play

1. Climb from the nest to a leafy branch. Your ant leaves a scent trail as it walks.
2. Hold Cut at a leaf to choose the size of the piece, then let go. Stop at the safe mark, and on a vein if you can.
3. Send the ant home. It follows the trail by itself while you shift to the next worker.
4. When a gust comes, hold Grip or get into shelter. An ant that's blown off loses its piece and walks home.
5. At the end of the day, spend leaf on upgrades in the nest. Two recruits work your trails from day 1, and Brood adds more.

Hold Tab (LB on a pad) for the wind map: green bark is sheltered, red is exposed, and rings mark knots and puffballs.

[screenshot: the wind map, green and red bark with knot rings]

## Controls

| Action | Keyboard and mouse | Gamepad (Xbox names) |
|---|---|---|
| Move / look | WASD / mouse | left / right stick |
| Sprint (hold) | Left Shift | LT |
| Cut (hold); tap to burst a puffball | E or left mouse button | X |
| Send home | Q | Y |
| Ride a trail (hold) | F | RB |
| Grip in a gust or a bird dive (hold) | Space | A |
| Shift ants (tap) / wind map (hold) | Tab | LB |
| Drop your piece for the bird | G | B |
| Pause | Esc or P | Start |

The pause menu lists all controls and has options for sensitivity, volume and graphics.

## How it's made

The tree, bark, leaves, forest floor, sky, scent trails and wind are generated with code and shaders. The world has no textures and no hand-made tree models. The ant, the nest mound and the bird are meshes made by Blender Python scripts. The sounds are synthesised by scripts.

So is the music: three calm tracks, one per day in turn (warm pads, kalimba, a music box), each a seamless loop generated in Python and checked by ear with an AI listening tool.

One person directed AI agents to make the game. Most of the code is written by AI, and the concept and key art are AI-generated.

- Unreal Engine 5.8
- Claude (Anthropic): planning and most of the programming, including driving the Unreal editor through Epic's Model Context Protocol plugin
- Codex (OpenAI): concept and key art, the HUD icons, code reviews and some programming
- Blender 5.1 and Python: the scripted meshes and the sound synthesis

The full source code is on GitHub: [github.com/InventivetalentDev/Leafline](https://github.com/InventivetalentDev/Leafline).

## Sourced assets

Button prompt icons: ["Xelu's FREE Controller Prompts"](https://thoseawesomeguys.com/prompts/) by Nicolae (Xelu) Berbece, updated by Paul Paun, CC0 1.0. They're the only content in the game that wasn't made for it.

## Updates

This game is also my entry for the Epic AI MegaJam, whose page stays as it was submitted on 15 November. This page gets the updates. Since the MegaJam: shifting to any ant, trails named by colour, short trails, clean cuts, the safe mark, shelter knots, puffballs, and flies with Guards.

<!-- Owner: add dated update notes here after the jam, newest first. -->

## Credits and links

- Made by inventivetalent
- UI panel art, the frames and backgrounds of the menu screens and the HUD boxes: [Cookiehero](https://cookiehero.itch.io/). The rest of the interface (layout, text, icons, meters) was made with code and AI tools.
- Playtesting and design feedback: [iCeeker](https://iceeker.itch.io/)
- Dev log: [docs/devlog.md on GitHub](https://github.com/InventivetalentDev/Leafline/blob/main/docs/devlog.md)
- Epic AI MegaJam version: [inventivetalent.itch.io/leafline-megajam](https://inventivetalent.itch.io/leafline-megajam)
- Licence: MIT (source code and game files; the button prompt icons are CC0)

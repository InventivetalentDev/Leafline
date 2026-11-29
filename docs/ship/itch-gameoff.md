# itch page text: Game Off 2026

<!-- Owner: fill the bracketed placeholders. This page can keep getting dated updates until Tue 1 Dec 2026, 22:37 CET; the MegaJam page stays frozen. The page text is everything between the two --- lines (Tools/md_to_itch_html.py turns exactly that part into itch-gameoff.html); the notes after the second --- are not pasted. -->

**Title:** Leafline
**Short description:** You're a leafcutter ant on a giant tree. Send your loaded ant home and shift to the next worker.
**Tags (suggested):** Singleplayer, 3D, Procedural Generation, Ants, Unreal Engine
**Platform:** Windows
**Theme colours (owner, 15 Nov, "Evening bark"):** BG `#16110D`, BG 2 `#211A14`, Text `#EFE6D2`, Link `#9BD36A`
**Download:** `[ZIP NAME - final package Monday]` ([SIZE - final package Monday]). Unzip it and run `Leafline/Leafline.exe`.
**Video:** [VIDEO LINK - Monday]
**Source code:** [github.com/InventivetalentDev/Leafline](https://github.com/InventivetalentDev/Leafline)

---

## About

*This is the current version of Leafline, made for Game Off 2026, and it keeps getting updates. My Epic AI MegaJam entry stays as it was submitted on 15 November: [inventivetalent.itch.io/leafline-megajam](https://inventivetalent.itch.io/leafline-megajam).*

You're a leafcutter ant on an enormous tree. Climb, lay a scent trail and cut a piece from a leaf. A bigger piece is worth more, but it slows you down and catches the wind like a sail. Send your ant home, shift to another, and let your recruits follow your trails and harvest along them.

The colony keeps its tree from day to day. Cut leaves don't grow back, and leaves higher up are worth more, so you climb higher and into stronger wind until the colony moves to a new, taller tree at its second and third milestones. The nest grows with the colony, on the ground outside and in the fungus garden on the nest screen.

Made for Game Off 2026 (theme: SHIFT): you shift from ant to ant, and the colony shifts to a new tree as it grows.

<!-- Owner: add dated update notes here after the jam, newest first. -->

## How to play

1. Climb from the nest to a leafy branch. Your ant leaves a scent trail as it walks.
2. Hold Cut at a leaf to choose the size of the piece, then let go. Stop at the safe mark, and on a vein if you can.
3. Send the ant home. It follows the trail by itself while you shift to the next worker.
4. When a gust comes, hold Grip or get into shelter. An ant that's blown off loses its piece and walks home.
5. At the end of the day, spend leaf on upgrades in the nest. Two recruits work your trails from day 1, and Brood adds more.

Hold Tab (LB on a pad) for the wind map: green bark is sheltered, red is exposed, rings mark knots and puffballs, and striped patches mark where flies wait.

A white mark on the cut arc shows how big a piece can get before a gust on open bark can take it: the arc is green up to the mark ("Safe in any gust") and red beyond it ("Too big for a gust"). A piece cut past the mark is a prize, worth double at the nest, but a gust may take it on the way, so carry it home yourself and grip when the wind comes.

Ticks on the cut arc mark the leaf's veins. Let go on a vein for a clean cut, worth 15% more.

Knots are hollows in the bark where a branch once was. Nothing reaches an ant inside one: no gust and no bird.

From day 2, a bird rides the wind and swoops at ants carrying pieces on exposed bark. It never touches them, but its wing gust knocks them off: grip, get under a branch or into a knot when it dives, or drop your piece in the open (G, or B on a pad) to draw it away.

Buy Puffballs in the nest, and on bird days they grow near your trails. Pick one up with Cut, hold Cut to aim in slow motion and let go to fire: a hit scares the bird off for a while and scatters any flies nearby.

From day 4, flies wait on your trails where the air is still and pester ants carrying pieces home until they drop them. Walk your own ant at them and they scatter, a gust pins them to the bark, and Guards, bought in the nest, ride the pieces and keep flies off.

Tap Tab to shift to any worker out on the tree, even one walking home with its piece: it walks on until you move it. When the bird or the flies go after a worker you aren't playing, a prompt lets you shift straight to it.

Each trail has its own colour (blue-green, pink, violet, blue, white), and the game names trails by it: "Flies: pink trail". Yesterday's trails stay for one more day as faint old trails you can still ride, and recruits take the short way, without the loops of your walk.

## Controls

| Action | Keyboard and mouse | Gamepad (Xbox names) |
|---|---|---|
| Move / look | WASD / mouse | left / right stick |
| Sprint (hold) | Left Shift | LT |
| Cut (hold) | E or left mouse button | X |
| By a puffball: pick it up; then hold to aim, let go to fire | E or left mouse button | X |
| While aiming: keep the puffball | right mouse button | B |
| Send home | Q | Y |
| Ride a trail (hold) | F | RB |
| Grip in a gust or a bird dive (hold) | Space | A |
| Shift ants (tap) / wind map (hold) | Tab | LB |
| Drop your piece for the bird | G | B |
| Pause | Esc or P | Start |

The pause menu lists all controls and has options for sensitivity, volume and graphics.

## How it's made

The tree, bark, leaves, forest floor, sky, scent trails and wind are all generated with code and shaders: no textures, no hand-made tree models. The ant, the nest mound and the bird are meshes made by Blender 5.1 Python scripts.

Made with Unreal Engine 5.8 by one person directing AI agents, which wrote most of the code. Claude (Anthropic) did the planning and most of the programming, driving the Unreal editor through Epic's Model Context Protocol plugin; Codex (OpenAI) made the concept and key art, the HUD icons and the nest screen art, and did code reviews and programming. The UI panel art is hand-painted by Cookiehero.

The sounds and the three music tracks (one per day in turn: warm pads, kalimba, a music box) are synthesised by Python scripts too, and checked by ear with an AI listening tool.

Button prompt icons: ["Xelu's FREE Controller Prompts"](https://thoseawesomeguys.com/prompts/) by Nicolae (Xelu) Berbece, updated by Paul Paun, CC0 1.0. They're the only content in the game that wasn't made for it.

The full source code is on GitHub: [github.com/InventivetalentDev/Leafline](https://github.com/InventivetalentDev/Leafline).

## Credits and links

- Made by inventivetalent
- UI panel art, the panels of the menu screens (all but the nest screen), the HUD and hint boxes and the selected menu button: [Cookiehero](https://cookiehero.itch.io/). The nest screen art is by Codex, and the rest of the interface (layout, text, icons, meters) was made with code and AI tools.
- Playtesting and design feedback: [iCeeker](https://iceeker.itch.io/)
- Dev log: [docs/devlog.md on GitHub](https://github.com/InventivetalentDev/Leafline/blob/main/docs/devlog.md)
- Epic AI MegaJam version: [inventivetalent.itch.io/leafline-megajam](https://inventivetalent.itch.io/leafline-megajam)
- Licence: MIT (source code and game files; the button prompt icons are CC0)

---

## Screenshots for the itch sidebar

Not part of the page text: the shot list for the capture session on the final build, one line per shot.

1. An ant carrying a leaf piece up the bark, its coloured scent trail behind it.
2. The cut arc on a leaf: the vein ticks, the white safe mark, the arc green before it and red past it.
3. A prize piece (its pale rim) carried home by the player's ant, gripping on red bark in a gust.
4. The puff shot: aiming at the circling bird in slow motion, the dotted arc and the ring on it.
5. A fly swarm over a trail, or clinging to the bark in a gust.
6. The wind map: green and red bark, knot rings, a puffball's cream ring.
7. The harvest from a recruit's view: a file of ants carrying pieces down the trunk.
8. The nest screen: the upgrade card in the soil cutaway, the fungus garden filling.
9. The tree from a distance: the leafy treetop, the grove's shadows, worn paths and shrubs on the forest floor.

## Since the MegaJam (draft for the first dated update note)

Not part of the page text. Everything here is on in today's build (switch defaults in the code, 29 Nov).

- Shift to any ant: Tab takes you to any worker out on the tree, even one walking home; when the bird or flies go after a worker you aren't playing, a prompt takes you straight to it.
- Trails named by their colour, and yesterday's trails stay as faint old trails you can ride.
- Recruits take the short way home, without the loops of your walk; trail rides speed up the longer you hold.
- Clean cuts on the leaf's veins, worth 15% more.
- The safe mark on the cut arc, and the prize piece past it: worth double at the nest, yours to carry home.
- Shelter knots: hollows in the bark you can step into, safe from gusts and the bird.
- The bird hunts where the colony worked and dives from above, so getting under a branch helps.
- The puff shot: puffballs grow near your trails; pick one up, aim in slow motion and fire it to scare the bird off.
- Flies from day 4, and Guards in the nest to keep them off.
- Gusts push an empty ant along the bark, and the screen's edge darkens before a gust or a dive (Options: Edge warnings).
- An idle ant that taps the bark with its antennae and grooms.
- The nest grows with the colony, and a new nest screen with a fungus garden that fills toward the next milestone.
- A new look: the leaves, a leafy treetop, shadows from the trees around, worn paths and shrubs on the forest floor, and a soft shadow under every ant.
- A shorter top-right panel: one short line each for the wind, your spot, the bird and the flies.
- New prompts and hints: when Tab can shift ants, a knot the first time you see one, "Grip!" when a prize is in a gust.
- Easier steering where a branch meets the trunk.

# Brief: three new features for Game Off (shelter knots, the puffball, flies and guards)

For the main session. Written by the overseer, Fri 27 Nov, after the owner's answers to the table at the end of `gameoff-weekend.md`: **yes** to shelter spots, **yes** to a second opponent (flies, with guard ants), **yes** to a harmless late-game tool against the bird in place of the rocket launcher (no skill-tree screen). **No** to nightfall and to several trees at once.

Everything in `gameoff-weekend.md` still holds: an off switch per feature, the default goes on only after its test passes, agents in their own worktrees, main merges and builds assets. With a feature's switch off the game must be exactly the game without it.

## Order and overlaps

| Feature | Start | Touches | So it starts after |
|---|---|---|---|
| N1 Shelter knots | Saturday, beside Wave 1 | `TreeSkeleton`/`TreeField` or exposure, bark material, wind map | nothing; P3 (wind push) reads exposure the same way |
| N2 Puffball | Saturday, small | `BirdSystem`, upgrades, a little geometry | P4 (the bird hunts old lines) is merged |
| N3 Flies and guards | Saturday afternoon or Sunday; the largest | `LineSystem` step, upgrades, save, nest screen, recap | P2 (short routes) is merged |

If the weekend runs short, N3's tier 2 (the Guards upgrade) is the first thing to leave out; say so rather than shipping it half-tested.

All three are sim rules first. Each decides in `ALineSystem`'s fixed steps from seeded streams of its own, like the wind and the bird; the visible part only follows. No real-time clocks, and no draws from the wind's or the bird's stream, so a day's gusts and swoops are the same with each feature on and off.

## N1: Shelter knots

**Why.** iCeeker asked for somewhere to hide in gusts; the bird "can't be fought". Shelter today is a side of the tree. A knot is a place: you can see it from below and plan a climb from knot to knot.

**The rule.**
- A knot is a shallow hollow in the bark, about 35 cm across (tuning), where a branch once was. Inside it an ant's exposure is 0: no gust blows it off, the bird cannot target it, and (with P3) an empty ant is not pushed. No gripping needed.
- Every ant gets this, recruits and returning scouts too, simply because they ask the same exposure function. A trail laid through knots is a little safer for the line. That is intended: it is one more thing to direct.
- Knots are placed when the tree grows, from the tree seed, with their own random stream: on the trunk and on limbs thicker than about 60 cm radius, roughly one per 6 to 9 m of bark along the way up, on all sides, fewer high in the crown. None within 3 m of the nest or on roots. Nothing is saved. Leaf placement must not change (leaves are placed against `PlainField`; check the count on the three stage seeds).
- A laden ant standing in a knot shows the existing pressed-flat pose without the tremble.

**Showing it.**
- In the world: a dark oval hollow with a raised, paler callus rim, drawn by the bark material from the knot positions (a small array or a data texture built in code; no image files). It must read from 10 m below.
- On the wind map (hold Tab): knots within range show as a ring in the sheltered colour, brighter than the dots.
- The "Here: ..." line under the wind gauge says "Here: in a knot, safe" while inside.
- One hint, the first time a gust warning starts with a knot within 8 m: "A knot in the bark. Nothing can reach an ant in there."

**How to build it: rule first, shape second.**
1. Step 1 is the rule and the drawn look, with no change to the walking field: `AWindSystem::GetExposure` (and anything else that asks, the bird through it) returns 0 inside a knot's radius. This alone is shippable.
2. Step 2, only when step 1 is merged and tested: a real dent in the field (a smooth subtraction, at most about 12 cm deep, with the rim raised a few cm) and in the mesh, so the ant visibly sits in it. The pillar is movement; if ants snag, the camera clips or the follower stalls at a dent, step 2 stays off. Its own switch.

**Switches.** `FTreeParams::bKnots` with `Leaf.Knots 0|1` (regrows today's tree), `Leaf.KnotDents 0|1` for step 2, `Leaf.GoKnot [n]` to teleport to a knot for tests.

**Tests.**
1. Log, on a windy day: a laden ant standing in a knot through three full gusts on the windward side stays on; the same ant 1 m beside it is blown off.
2. `Leaf.BirdNow` with a laden scout in a knot: no target. One step outside: targeted.
3. Twenty unattended days beside the baseline: no rescues; the haul within a few percent (AutoPlay does not seek knots).
4. Shots: a knot from 2 m, from 10 m below, and on the wind map. Codex compares them with the bark in the target image.
5. Step 2 only: scripted walks straight across, along the rim and round a knot at walk, sprint and trail-ride speed, laden and empty; no stall, no camera inside wood.

## N2: The puffball

**Why.** The owner's first notes had an upgrade hub ending in "rocket launchers to take out the birds". That was dropped: nothing in this game harms an animal. This keeps the idea (a late, expensive answer to the bird) in a form that fits.

**The rule.**
- A sixth row at the nest, one level, expensive (price it with `Tools/econ_sim.py` so it is first affordable around the second milestone): **Puffballs**. "Puffball fungus takes root on the tree. Burst one and the bird stays away all day."
- Once bought, each bird day two or three puffballs grow on the tree: pale round fungi, 10 to 15 cm, on the upper side of boughs the colony has not cut on yet, seeded from the tree seed and the day. They are procedural geometry (a slightly squashed sphere with a pore at the top and a short foot), one draw call.
- The controlled ant walks into one, or presses the cut button beside it: it bursts. A cloud of spores drifts off downwind for a few seconds, a soft "pof" sounds, and the bird, wherever it is, breaks off and leaves for the rest of the day. With N3 on, flies within 6 m scatter too.
- Recruits and returning scouts walk round them and never burst them. One burst is enough; the others stay until the day ends.
- The bird is not hit by anything. The cloud is dust on the wind and the bird simply leaves.

**Telling the player.** The upgrade's own line; a prompt beside a puffball ("Burst it", with the cut button's icon); the recap line "The bird stayed away after the puffball" on such a day. The bird's HUD line reads "gone for the day".

**Sound.** `puffball_pop`, synthesised by script like the others, checked with earshot when it connects (quote its reading in the commit); if earshot stays down, say so and ship the sound unchecked rather than describing it.

**Save.** One more upgrade level. If the upgrade levels are saved as a fixed-size array, this needs a save version step with a migration test (an existing save loads with the row at level 0); say which it is before building.

**Switch.** `Leaf.Tune bird bPuffball` (off: the row is hidden and nothing grows).

**Tests.** With the level given by a debug command: puffballs appear on a bird day and not on day 1; bursting during `Circling`, during a dive and during `Away` each ends the bird's day (log line with the bird's state); a save from the `megajam-submission` build loads; twenty unattended days with the level at 0 match the baseline exactly.

## N3: Flies and guards

**Why.** iCeeker: "new opponents each day". Real leafcutters are harried by tiny parasitic flies, and their answer is real too: the smallest workers ride on the carried leaf pieces as guards. For the game the flies do one more job: they gather **out of the wind**, so the sheltered side of the tree stops being free. Wind pushes your trail to the lee; the flies wait there.

**The three rules the player learns.**
1. **Flies hang in still air.** A swarm hovers over a stretch of trail on sheltered bark. On exposed bark, and anywhere during a gust, there are none.
2. **They go for carried pieces.** A laden ant that walks through a swarm is pestered until it lets its piece go and walks home empty. No ant is hurt and nothing is laid or shown; the ant shakes its head, drops the piece and moves on.
3. **Walk your own ant at them and they scatter.** The controlled ant, with or without a piece of its own, breaks a swarm up by walking into it; it stays gone for a while.

**Tier 1: the swarm.**
- **When.** From the colony's first day on its second tree (the move at the second milestone), so each stage brings something new: wind on tree 1 (and the bird from day 2), flies on tree 2. With `Leaf.OneTree 0`: from day 6. The first fly day has one swarm and the hint.
- **Where.** At the start of a shift the schedule looks at the live lines and picks, for each swarm (one at first, two on tree 3; tuning), the stretch of about 3 m of line route with the lowest exposure that lies at least 8 m of route from the nest and from the patch. It moves only when scattered or when its line runs dry. A line that runs wholly over exposed bark gets no swarm.
- **Gusts.** From the gust warning to the end of the fade the swarm is gone (it sinks out of sight toward the bark's lee); ants pass freely. It returns a few seconds into the calm.
- **Effect.** A laden ant inside the swarm for more than `PesterSeconds` (start with 2; walking through 3 m takes longer than that, sprinting or riding through does not) drops its piece. Deterministic, so the player can learn it. For recruits this costs the piece and that trip, through the same path as a blow-off with a new cause (`Flies`), so the roster, the callbacks and `HasWork` stay as they are; the recap gets "Pieces lost to flies: N".
- **Scatter.** The controlled ant entering the swarm's radius scatters it for `ScatterSeconds` (start with 60 sim seconds); then it re-forms on the least exposed stretch of the busiest live line, which may be the same one. Scattering takes no button.
- **Active in** `Shift` and `Harvest` (recruits work in both), in sim steps, so the unattended test runs show its cost.
- **The look.** Six to ten specks per swarm, each a tiny dark body with two pale wing quads, generated in code (no mesh file), circling slowly in a loose ball about 1.5 m across, 30 to 60 cm above the bark; they drift toward a laden ant that enters. They must be visible from 10 m: a faint shimmer on the swarm (wing glints) is allowed, a glow is not. A thin, high hum placed in the world at the swarm (`flies_hum`, synthesised; earshot as for the puffball).
- **Telling the player.** The hint on the first fly day, in the existing style: "Flies wait where the air is still. They pester ants until they drop their piece. Walk your ant at them and they scatter." A row in the wind panel while a swarm exists ("Flies on Trail 2", in that trail's colour). On the wind map the swarm's stretch shows as a hatched patch.

**Tier 2: guards (the first thing to cut).**
- A new row at the nest, **Guards**, three levels: "Tiny guard ants ride the pieces and keep flies off." Level 1 guards every third recruit trip, level 2 every second, level 3 all of them (fixed order by trip count, not chance). A guarded piece shows a small ant standing on it (the ant mesh at about a third size, no new asset) and passes through a swarm untouched. Scouts' pieces are guarded from level 1.
- The row appears only once the flies have (hidden on tree 1). Price it with the economy script so level 1 is worth buying on the first fly day.
- It is a save change (see the puffball's note; do both in one version step).

**Balance.** The flies must cost about what the bird costs, not more: aim for 5 to 10% of a day's haul with no answer from the player, and close to nothing with Guards at level 3 or a player who scatters. Run the unattended days (AutoPlay never scatters, so this is the worst case) on trees 2 and 3 beside the baseline. Milestone 3 moves only if the end card leaves the 15 to 20 minute window; report the numbers first.

**Switches.** `Leaf.Tune flies bFlies`, `bGuards`; `Leaf.FliesNow` to place a swarm on the controlled ant's line for tests; a `FFliesTuning` struct for every number above.

**Tests.**
1. Scripted: a laden recruit walks through a swarm and drops its piece (log with cause); the same in a gust: passes; the same guarded: passes.
2. The controlled ant scatters the swarm; it re-forms after `ScatterSeconds`.
3. A line laid wholly on red bark gets no swarm.
4. Day 1 on tree 1 has no flies; the first day on tree 2 has one swarm and the hint.
5. Twenty unattended days twice with flies on, beside the baseline: every day ends, no rescues, the fly losses per day in the summary.
6. A `megajam-submission` save loads and plays its next day.
7. Shots of the swarm from 2 m and 10 m, on dark and on sunlit bark.

## Text and docs

All new player-facing text goes into `docs/ui-text.md` in the plain style of the pass of 14 Nov (no internal terms). Add the new commands to the table in `tech.md`, the features to `design.md` (the "Out of the MegaJam build" table: other predators, in; rocket launchers, replaced by the puffball; skill tree, several trees, not planned for Game Off), and tick boxes under the new plan section. New sounds are synthesised, so `docs/sourced-assets.md` needs no row.

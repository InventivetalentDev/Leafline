# Player-facing text pass (14 Nov)

The owner asked on 14 Nov at 17:10 for a pass over every string a player can see, so that none of it reads like dev text. The trigger was the patch read-out "Line 2 here: about 9 pieces, rich ×1.2" and the cut label "This piece: …".

This file lists every player-facing string, grouped by screen, with the old text, the new text and the reason. "Keep" means the string was checked and already reads well. Most strings are in `Source/AntTreeGame/UI/LeaflineHUD.cpp`; other files are named in their sections.

The Game Off rows (27 Nov on) carry a status: **Approved** when the owner or the overseer accepted the text, or a brief (written by the overseer with the owner's yes) set it; **Open** when it is an agent's wording that nobody has accepted yet (none left: the overseer approved the open rows as a batch on 28 Nov). Rows from the 14 to 15 Nov pass are in the game as listed.

## One word per idea

| Idea | Word on screen | Replaces | Notes |
|---|---|---|---|
| What you cut and carry | **piece** | "fragment" (falling prompt, recap) | "Piece" was already used in most places. |
| The amount hauled or spent | **leaf** ("leaf hauled", "leaf to spend") | | Unchanged. |
| The ant you play (three a day) | **worker** | | Unchanged ("Worker 2 of 3 sets out"). |
| The automatic helpers (Brood) | **recruits** | "workers" in the idle row | The idle row counted recruits but called them workers. |
| Your scent trail | **trail** | | Unchanged. |
| A trail's colour, in order per day (trail 1 first, repeating; `FLineTuning::LineColors`) | **blue-green**, **pink**, **violet**, **blue**, **white** | "cyan", "magenta-pink", "ice white" (code comments) | **Approved** (overseer, 28 Nov). 28 Nov, overseer: the plain names for any text that names a trail's colour (the flies row, hints). Each trail row starts with a filled swatch of its colour, so the row matches the ribbon on the bark. |
| A trail that recruits work (internal: *line*) | **trail**, named by its colour: "the pink trail" (swatch first where the HUD draws the line) | "Line 2", then "Trail 2" | **Approved** (overseer, 28 Nov). The player sees a coloured trail on the bark. The game never explains "line". 28 Nov, overseer (the owner: "how do I know which trail is 1?"): every sentence names a trail by its colour, never its number. Only the day panel's rows keep "Trail 2", after the swatch, so the number sits beside its colour. See [Trails by colour](#trails-by-colour-28-nov). |
| The leaves around a cut (internal: *patch*) | **"these leaves"** (they are outlined on screen) | "patch", "Line 2 here" | The game never teaches "patch". |
| A leaf's value multiplier (internal: *richness*) | **"each worth more"**, **"each worth much more"**, or nothing | "rich ×1.2" | See [Leaf value](#leaf-value). |
| Any part of the tree an ant walks on but the trunk and the twigs (internal: *limb*, *bough*) | **branch** | "bough" (bird hints, wind panel, puffball hint) | **Approved** (owner, 28 Nov). 28 Nov, owner's playtest: "nothing wrong with just calling it a branch." *Limb* and *bough* stay in code, logs and docs; never on screen, on the itch page or in the video. |
| Riding a trail (F / RB) | **ride** | "follow" in two places | The goal text and the riding prompt already said "ride". |
| Everything hauled since the start | **hauled in all** | "Colony" | The ui agent's word. The owner read "Colony 1,234" as leaf in storage. |
| How windy your spot is | **sheltered**, **partly exposed**, **exposed** (green, amber, red) | | Unchanged words and colours. |

## Trails by colour (28 Nov)

The owner asked "how do I know which trail is 1?". The overseer: every sentence that names a trail uses its colour name, never its number, with the trail's swatch before it where the HUD draws the line. The day panel's rows keep their number after the swatch. Lines that name no trail ("recruits waiting for a new trail") stay. Code names and log lines stay. Colour names: [One word per idea](#one-word-per-idea). The swatch is the day panel's (`ALeaflineHUD::DrawTrailSwatch`); `DrawTextPanel` takes it as an optional colour and keeps a column for it left of the text.

| Where | Old | New | Status |
|---|---|---|---|
| Send-home line, red (`DrawShiftBanner`) | "Trail 2: too big for this trail after all" | swatch, "Too big for the pink trail after all" | approved (the overseer's rule, 28 Nov) |
| Harvest bottom line, a recruit's view (`ADayDirector::GetHarvestViewLabel`) | "A recruit on Trail 1      {Grip}: skip ..." | swatch, "A recruit on the blue-green trail      {Grip}: skip ..." | approved (the overseer's rule, 28 Nov) |
| Harvest bottom line, a trail's view | "Trail 2      {Grip}: skip ..." | swatch, "The pink trail      {Grip}: skip ..." | approved (the overseer's rule, 28 Nov) |
| Recap, a row per trail (`DrawRecap`) | "Trail 1   Home 3   Lost 0   Left 4   Hauled 6.2" | swatch, "Blue-green trail   Home 3   Lost 0   Left 4   Hauled 6.2" (columns moved right) | approved (the overseer's rule, 28 Nov) |
| Wind panel, the bird circling over old lines (both versions) | "watching the branches below you" / "... around you" / "... above you" (short form only where the panel was too narrow) | "watching below you" / "watching around you" / "watching above you" at every resolution; "watching this branch" unchanged | approved (the overseer's rule, 28 Nov) **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: no words; an up or down arrow beside the bird, none for "around", a ring for "this branch" (text HUD: "Bird ↑", "Bird ↓", "Bird", "Bird: this branch"). |
| (not shown anywhere: unused, removed) `AFlySystem::GetSwarmRowText` | "Flies on Trail 2", "Flies on Trail 2: down in the gust" | removed; the flies rows (O2) already say "Flies on the pink trail, above you" | approved (removed) |
| Day panel rows | swatch, "Trail 1" | keep (the number beside its colour) | approved (the overseer's rule, 28 Nov) |
| Day panel idle row | "2 recruits waiting for a new trail" | keep (names no trail) | approved (the overseer's rule, 28 Nov) |
| Flies rows, prompts and hints (O2) | "Flies on the pink trail, ...", "Flies ahead on this trail", "... on the blue-green trail to ride it up" | keep (already by colour or "this trail") | approved (the overseer's rule, 28 Nov) |
| Cut arc, leaf read-out, nest, move card | no trail named by number | keep | approved (the overseer's rule, 28 Nov) |

## Leaf value

Each leaf is worth 1× to 3× from its height and how far out it sits, times the tree's multiplier (×1.3 on tree 2, ×1.6 on tree 3). The old read-out printed the patch's average multiplier ("rich ×1.2"). The new one gives a word in three steps, from the patch's average divided by the tree's multiplier:

| Text | Climb curve on (default since 15 Nov) | Linear curve (`RichnessHeightScale` 0) |
|---|---|---|
| (no word) | below 1.4 | below 1.25 |
| ", each worth more" | 1.4 to 2.0 | 1.25 to 1.6 |
| ", each worth much more" | 2.0 and up | 1.6 and up |

With the climb curve (`RichnessHeightScale` 40) value rises fast above the lowest leaves, so the words start higher and the lowest layers stay plain (`ValueWords` in `LeaflineHUD.cpp`).

- **Why divide by the tree's multiplier.** The leaf colour does the same (paler is richer, `LeafSet.h`), so the word matches what the player sees. Every leaf on a later tree would otherwise read "worth more". The move card already says the new tree's leaves are worth more.
- **Why these steps.** On the linear curve of 14 Nov, from the formula in `LeafSet.cpp`, a leaf at 70 m on tree 1 is worth about 1.1–1.3×, at 120 m 1.3–1.7× and at 200 m 1.5–2.3×. The test runs logged all three steps on tree 1: the lowest-band patch at ×1.00 (no word), patches at random leaves (`Leaf.GoLeaf`) at ×1.30 and ×1.36 ("each worth more"), and a cut leaf at ×1.67 ("each worth much more").
- The trail rows no longer show value. By then the trail is laid, and the value doesn't help any decision. The rows say how many pieces are left.

## HUD during a shift

### Colony counter, top centre

| Where | Old | New | Why |
|---|---|---|---|
| `DrawColonyIcons` (icons on, default) | "125 hauled in all" | keep | The ui agent's wording; it answers the owner's "leaves in storage" confusion. |
| `DrawColonyIcons` | "+3.0 today" | keep | |
| `DrawColonyIcons` | "next milestone at 200" | keep | **Removed (U1 round 2, 28 Nov, `bLeanPanels` on)**: the bar under the total says how far the next milestone is. "new tree at 400" stays (the bar does not say that). |
| `DrawColonyIcons` | "new tree at 400" | keep | |
| `DrawColonyCounter` (`Leaf.HudIcons 0`) | "Colony  1,234" | "1,234 hauled in all" | Same words as the icon version. |
| `DrawColonyCounter` | "Today  +3.4" | "+3.4 today" | Same words as the icon version. |

### Day panel, top left

| Where | Old | New | Why |
|---|---|---|---|
| `DrawDayInfo`, `DrawDayPanelIcons` | "Day 3: the old giant" | keep | |
| same | worker states "1 Ready", "Out", "Returning", "Home", "Blown off" | keep | **Removed (U1 round 2, 28 Nov, `bLeanPanels` on)**: icon HUD: the number and the ant icon (its pose and colour say the state). The text HUD keeps the words. |
| `DrawShiftTag` (new, O4, 28 Nov) | | the cycle key's icon (Tab / LB) and "shift", in a small tag right of the day panel, while a tap would switch ants (another scout out or walking home, or a prompt names one) | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. Owner's playtest: nothing showed that Tab shifts ants. Shown only when it does something. `Leaf.Tune day bShiftHints 0` hides it and the large prompt. **Removed (U1 round 2, 28 Nov, `bLeanPanels` on)**: nothing removed; Codex's shift mark (`Icon_Shift`, `Icon_Shift_Small` under 24 px) now sits between the key and "shift". |
| same | "Hauled 3.0" | **removed** | It is `Stats.MassHauled`: everything hauled today, by workers and recruits. That is the same number as "+3.0 today" in the colony counter beside it. Two labels for one number read as two different things. |
| `DrawCarry` (`Leaf.HudIcons 0`) | "Carrying 3.0" | "Carrying 3.0 ×1.6" (the multiplier smaller, pale yellow, only above ×1.0) | The owner's decision (14 Nov): weight as the large number, the leaf's value multiplier beside it, so "+4.8" on arrival is visibly 3.0 × 1.6. Beside rather than under the number, because the size bar sits right under it. |
| `DrawCarry` | "Carrying: empty" | "Carrying nothing" | Plain sentence instead of `label: value`. |
| `DrawCarryIcons` | "3.0" beside the leaf icon | "3.0 ×1.6" (as in the text version) | Same decision. |
| `DrawCarryIcons` | "empty", "gripping" | keep | Short words beside icons. **Removed (U1 round 2, 28 Nov, `bLeanPanels` on)**: "empty" only (the faint leaf says it); "gripping" stays. |
| `DrawStamina` | "Stamina", "Stamina: recovering" | keep | |

### Wind panel, top right

The text version (`DrawDayInfo`, `Leaf.HudIcons 0`) and the icon version (`DrawWindIcons`) share the legend.

| Old | New | Why |
|---|---|---|
| "Wind: calm", "Wind: gust coming", "Wind: easing", "Wind: GUST" | keep | **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: Kept in the text HUD only. |
| icons: "calm", "gust coming", "easing", "GUST!" | keep | **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: Removed with the icons on: the gauge's colour (amber pulsing, then red) and the shaking arrow say it. |
| "Here: sheltered" / "Here: partly exposed" / "Here: exposed" (text version) | "You're sheltered" / "You're partly exposed" / "You're exposed" | Names who is sheltered. The icon version keeps its single words. **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: Text HUD: one word, "Sheltered" / "Partly exposed" / "Exposed". Icons: the icon and colour only. **F4 (29 Nov, `bPanelShortLines` on)**: "Sheltered" / "Partly exposed" / "Exposed" in both HUDs, beside the icon; no "Here:" or "You're" (the owner: "we don't need a 'here' prefix for sheltered"). **Approved** (owner, 29 Nov). |
| "Wind map:" | "Wind map" | Heading, not a label. |
| "green sheltered" | "Green: sheltered" | The colon makes it read as a key. |
| "amber partly exposed" | "Amber: partly exposed" | |
| "red exposed" | "Red: exposed" | |
| "Hold {Cycle}: wind map" | keep | **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: Removed in both versions: the reminder line. Tab is in the title screen's and the controls' lists. Back in the short lines since 30 Nov (`bPanelMapHint`, F4 table below). |
| "Bird diving!", "Bird circling"; icons: "diving!", "circling" | keep | **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: Icons: the bird icon only (gliding, or stooping and blinking); "Bird diving!" moves to the one urgent line. Text HUD: "Bird", and "Bird diving!" on the urgent line. |
| (new, 27 Nov, shelter knots) in a knot | icons: "in a knot, safe"; text version: "You're in a knot, safe" | **Approved** (N1 brief). The brief's "Here: in a knot, safe", in the style the exposure line has had since 14 Nov ("Here:" became "You're"). Sheltered colour and icon. **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: Icons: the knot icon (Icon_Knot) in the sheltered colour. Text HUD: "In a knot". **F4 (29 Nov, `bPanelShortLines` on)**: "In a knot, safe" in both HUDs, beside the knot icon. **Approved** (owner, 29 Nov). |
| (Game Off N3) a row per swarm while it is on a trail, in that trail's colour, both versions | "Flies on Trail 2" -> (O2, 28 Nov) see the next rows | Replaced by the O2 rows below. The owner: "how do I know which trail is 1?" The player knows a trail by its colour and where it is, not a number. |
| (O2) the controlled ant on that swarm's trail | "Flies ahead on this trail, 12 m" / "Flies behind you on this trail" / "Flies right here on this trail" | **Approved** (the overseer's "Flies ahead on this trail", kept under the trails-by-colour rule, 28 Nov). Ahead is the way the ant last moved along the trail. "Right here": the ant is on the swarm's stretch. Whole metres, at least 1. **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: Icons: a fly icon with the trail's swatch and an up or down arrow (none at your height). Text HUD: "Flies ↑ pink" / "Flies ↓ old" / "Flies blue-green". The prompt line keeps "Flies ahead on this trail"; the urgent line says "Flies ahead". |
| (O2) the swarm on another trail, after a swatch in the trail's colour | "Flies on the pink trail, above you" / "..., below you" / "..., at your height" | **Approved** (kept under the overseer's trails-by-colour rule, 28 Nov). Colour names, in trail order: "blue-green" (not "cyan"), "pink", "violet", "blue", "white". Height as the bird's row (6 m band). Wraps at the comma. **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: As the row above. |
| (O2b, settled by the overseer 28 Nov) the swarm on one of the faint trails, after a grey swatch | "Flies on an old trail, above you" / "..., below you" / "..., at your height"; on it: "Flies ahead on this old trail, 6 m" / "Flies behind you on this old trail" / "Flies right here on this old trail" | "Old" is the word for the faint trails everywhere ("yesterday's" is longer, and wrong once a trail has stayed two days). No other player-facing line names them (checked 28 Nov; the bird's "It watches where the colony cut yesterday." is about the cuts, not the trails). **Approved** (overseer, 28 Nov). **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: As the row above: a grey swatch (icons), "old" (text HUD). |
| (O2) any fly row while a gust pins the swarm | the row + ", down in the gust" | **Approved** (kept under the overseer's trails-by-colour rule, 28 Nov). They stay in sight in a gust and do nothing; this says when to pass. **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: Icons: the clinging fly icon (Icon_FlyCling), dimmed. Text HUD: the row dimmed. |
| (O2) the fly pointer: an icon at the screen edge toward the nearest swarm, or on it | "24 m" | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. Distance only; the icon says what it is. |
| (new, 28 Nov, O3) the bird's row while it circles, with the Puffballs level bought and a whole puffball left (`bPuffballPointer`) | icons: "circling  -  Puffball 14 m" (or "watching around you  -  Puffball 14 m"; the short watching words when the long ones would not fit); text version (`Leaf.HudIcons 0`): "Bird circling  -  Puffball 14 m" (or "Bird watching around you  -  Puffball 14 m") | **Approved** (the overseer's wording). The overseer's wording, beside the watching line: the straight distance to the nearest whole puffball. Both versions; not while it dives or after a burst. **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: Removed in both versions: the puffball pointer (unchanged) gives the distance. |
| (new, 28 Nov, O3) the puffball pointer while the bird is out (`bPuffballPointer`) | a cream puffball icon at the screen edge with an arrowhead and "14 m"; just under the puffball with "14 m" beside it when it is on screen | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. No words, only the distance, in the HUD icons' style. Kept below the top-centre hints. |
| (new, Game Off N2) the bird's row after a puffball burst, for the rest of the shift | icons: "gone for the day" (the gliding bird, still and faint); text version: "Bird gone for the day" | **Approved** (N2 brief). The brief's wording. The row stays so the player sees the puffball worked. |
| (new, N2b, 28 Nov) the bird's row with the puff shot on (`bPuffShot`) | no "Puffball 14 m" (the proximity pointer covers it; the wind panel is being slimmed by U1) and no "gone for the day" (the old rule) | **Approved** (overseer, 28 Nov). |
| (new, N2b) the puffball pointer with the puff shot on | only while the bird circles or dives and the nearest whole puffball is within 30 m of the controlled ant (`PuffPointerRange`); never while it holds one | **Approved** (overseer's spec). The motes are the far cue. |


**U1, the wind panel says less (28 Nov, overseer's spec; `FDayTuning::bLeanWindPanel`, on).** The owner: "The top-right info box is getting way too crowded with text too. nobody's gonna read that." The panel is icons and at most one short line: the wind gauge and its arrow; one icon row (kept through the shift, so the panel does not jump): the exposure icon in its colour (the knot icon when in a knot), the bird (gliding, stooping and blinking, or greyed when away) with a small up or down arrow for where it watches and a ring when it watches the ant's branch, and a fly icon per swarm (two at most) with its trail's swatch and an up or down arrow, dimmed while they cling. The legend while Tab is held, as before. With the switch off, every row above shows as before.

| Where | Text | Status |
|---|---|---|
| (U1) the one urgent line, under the icons, both versions | "Bird diving!" while the bird dives; else "Flies ahead" while the player's own laden ant has a swarm ahead on its way home | **Approved** (overseer's spec, 28 Nov). Nothing else; no line when nothing is urgent. **Removed (U1 round 2, 28 Nov, `bLeanPanels` on)**: shown only while the prompt line says something else: not beside a bird prompt ("Bird diving! Hold ..."), not beside "Flies ahead on this trail". |
| (U1) text HUD rows (`Leaf.HudIcons 0`), one per row | "Wind: calm" (as before) over the gauge; "Sheltered" / "Partly exposed" / "Exposed" / "In a knot"; "Bird ↑" / "Bird ↓" / "Bird" / "Bird: this branch" / "Bird away"; "Flies ↑ pink" / "Flies ↓ old" / "Flies blue-green" | **Approved** (overseer's spec: "Bird ↑", "Flies ↓ pink"); "Bird: this branch" and "Bird away" (U1's words for the ring and the greyed icon) **Approved** (overseer, 28 Nov). |
| (U1) the nest pointer (`FDayTuning::bNestPointer`) | a nest icon (Icon_Nest) at the screen edge toward the nest, no text; over the entrance for 2 s when it comes into view, then fading | **Approved** (overseer, 28 Nov). Only while the controlled ant carries a leaf piece or walks home after a fall, within 40 m of the nest or on the ground or a root. |

**F4, the short lines back (29 Nov; `FDayTuning::bPanelShortLines`, on; `Leaf.Tune day bPanelShortLines False` is the U1 panel above).** The owner's playtest: "the top-right info thing is cut down too much now ... the short text we had before was fine, like the bird circling, being sheltered etc.; we just can't put paragraphs of text in there". The overseer's rule for the panel: one line per topic, at most about five words, a state and not an explanation; no line wraps; anything that explains belongs in the one-time hints. Each line keeps the lean panel's icon in front of it (icon HUD); both HUDs show the same words. Nothing about puffballs or guards in the panel (owner, 29 Nov, final). No urgent line (the bird's line says it dives, the prompt line says flies are ahead). The wind map's legend while Tab is held stays; "Hold {Cycle}: wind map" came back on 30 Nov (`bPanelMapHint`, the last row below).

| Line | Text | Status |
|---|---|---|
| (F4) the wind, over the gauge | "Wind: calm" / "Wind: gust coming" / "Wind: easing" / "Wind: GUST" (plain, amber, then red; the gauge pulses before a gust) | The text HUD's words since 14 Nov ("keep" above), now in both HUDs. **Approved** (overseer, 29 Nov); the owner may veto. |
| (F4) the ant's spot | "Sheltered" / "Partly exposed" / "Exposed" (green, amber, red) / "In a knot, safe" (green, the knot icon) | The approved words after the old "Here:" / "You're", capitalised, no prefix. **Approved** (owner, 29 Nov). |
| (F4) the bird, on bird days | "Bird: circling" (an up or down arrow after it for where it watches, a ring round the bird icon when it watches this branch) / "Bird: diving!" (the icon blinks) / "Bird: away" (greyed, between swoops or after a puffball hit) / "Bird: gone for the day" (only with the puff shot off). Text HUD: "Bird: circling ↑" / "Bird: circling ↓", and "Bird: this branch" for the ring | "Circling", "diving!" and "gone for the day" from 14 Nov and N2; "away" and "this branch" are U1's approved words. **Approved** (overseer, 29 Nov); the owner may veto. |
| (F4) the flies, while a swarm is out (`FDayTuning::bPanelFlyLine`, on; `Leaf.Tune day bPanelFlyLine False` drops it) | "Flies: pink trail" (the colour word in the trail's colour; the swarm's up or down arrow after it, as on the lean panel; "↑" / "↓" in the text HUD) / "Flies: old trail" (a faint trail) / two swarms: "Flies: pink, violet trails" (nearest first, no arrows; if that would be wider than the panel, the nearest only). Dimmed, with the clinging fly icon, while a gust holds them down | The owner (29 Nov): one short line, the trail named by its colour. Colour names as in [One word per idea](#one-word-per-idea). **Approved** (owner, 29 Nov). |
| (30 Nov) the wind map's reminder, the last line, in play while the map is not held (`FDayTuning::bPanelMapHint`, on; `Leaf.Tune day bPanelMapHint False` drops it) | "Hold {Cycle}: wind map" (muted, the Tab / LB prompt icon in the words, the short lines' text size); while Tab is held the legend takes its place | **Approved** (overseer, 30 Nov; restored from the pre-U1 panel). The owner: "put the hold tab back". |

### Cut arc, centre

| Old | New | Why |
|---|---|---|
| number in the arc, "3.0" | "3.0" with "×1.6" smaller underneath, in one panel (only above ×1.0) | The owner's decision (14 Nov): the large number stays the piece's weight, and the multiplier under it is the leaf's value, the one the haul uses (`AAntPawn::GetCarriedValue`). So "+4.8" on arrival is visibly 3.0 × 1.6. Both show one decimal, so the product can be 0.1 off the "+N". |
| "This piece: safe in a gust" | "Good size: safe in gusts" | The owner found the label switching from "safe" to a wind warning confusing (playtest 1), and still found "This piece: …" odd. As the arc grows the label now judges the **size**: good size, getting big, too big. The colours stay green, amber, red. |
| "This piece: risky in a gust" | "Getting big: risky in gusts" | |
| "This piece: too big for a gust" | "Too big: gusts blow it off exposed bark" | Says what happens, and where: the prediction assumes a full gust on exposed bark without gripping, so sheltered bark or gripping can keep the piece (night review, 14 Nov). |

#### Cut arc judged on the trail (R1, 27 Nov): approved as starting wording

On by default since 27 Nov (`Leaf.Tune cut bRouteRisk 0` brings back the three lines above exactly as they were). The arc then weighs the piece against the worst exposure on the scout's own trail home and on the recruits' walks to the leaves its line would work (`World/RouteRisk.h`, `docs/tech.md`). The amber band "Getting big: risky in gusts" and the word "risky" go: nothing in the wind can take a piece below 1 (docs/reviews/wipeouts.md).

| Today (switch off) | Proposed (switch on) | Colour | When |
|---|---|---|---|
| "Good size: safe in gusts" / "Getting big: risky in gusts" | "Safe in any gust" | green | **Approved** (owner, 27 Nov, starting wording). No full gust can take it anywhere (ratio under 1 on fully exposed bark). |
| "Too big: gusts blow it off exposed bark" (part of it) | "Safe on this trail" | amber | **Approved** (owner, 27 Nov), parked with amber since 28 Nov. Too big for open bark, but every stretch of this trail and the leaves' walks faces far enough from the wind, whichever way the day's wind turns (since the fix round, 28 Nov, the tree's shelter is not counted). The trail's side of the tree is doing the work: leave the trail and it may be lost. |
| "Too big: gusts blow it off exposed bark" (the rest) | "Too big for this trail: the gust takes it on the trunk" | red | **Approved** (owner, 27 Nov), then replaced by "Too big for a gust" with no place (overseer, closing R1, 28 Nov). A full gust takes it somewhere on this trail. The end names where the worst exposure is: "on the trunk", "on a branch" (limbs and boughs; the game never names those to the player), "on a twig", "on the ground", "at the leaves" (a recruit's walk to a leaf of the line, or the cut spot's leaves). Without a place (no trail known) it reads "Too big for this trail". While the arc is up, the stretches of the scout's own trail where a gust takes it show in the wind map's exposed red. |
| (new, fix round 28 Nov) | "Too big for a gust" | red | **Approved** (overseer, 28 Nov). Too big for open bark, and the game cannot yet name a place: for the first fraction of a second of a cut, while the trail home is still being judged (within 4 ms a frame; a 200 m wandering walk takes about a quarter of a second), and for every piece that would read amber when amber is switched off (`Leaf.Tune cut bRouteRiskAmber 0`, the overseer's fallback). No place, no tint. |
| (new, fix round 28 Nov) send-home line, instead of "heads home" | "Trail 2: too big for this trail after all", then (28 Nov) the trail's swatch and "Too big for the pink trail after all" | red | **Approved** (overseer, 28 Nov), parked with amber. The trail the recruits will walk turned out worse than the arc showed while cutting. Since fix round 2 the arc and the line are built from the same spot on the same walk, so this is a guard that should never show (none in the round's runs); if it does, it shows for six seconds after the send-home whichever ant the player has (the camera hands over to the next worker within seconds), and whenever the player watches that worker walk home. |
| (new proposal, fix round 2, the overseer's) a hint, top centre, the first time a cut reads amber (once per save; `Leaf.Tune cut bRouteAmberHint 0` turns it off) | "Your trail keeps out of the wind, so this bigger piece gets home." | the usual hint style | **Approved** (the overseer's wording), parked with amber (off). Says why amber is safe: the trail, not luck. The owner judges it by playing. With the junction rule (round 2) amber is rare, so many players may never see it. |

**Fallback (a), the default since 28 Nov (overseer; R1 closed).** Amber is parked until after the jam (`Leaf.Tune cut bRouteRiskAmber 0`, `bRouteAmberHint 0`): "Safe on this trail", the amber hint and "too big for this trail after all" never show. The label is strict and names no place; the tint shows where:

| Text | Colour | When |
|---|---|---|
| "Safe in any gust" | green | Ratio under 1 on fully exposed bark (unchanged). **Approved** (owner, 27 Nov). |
| "Too big for a gust" | red | Ratio 1 or more. While the arc is up, every stretch of the scout's own trail where the estimate (the worst bark facing over the day's wind band, 3 cm round where a follower walks) is at or over the limit shows in the wind map's exposed red. No place in the text: the best place rule named the place of the first wind loss on 54 lines in 100 (`docs/tech.md`, R1), so the overseer dropped it. **Approved** (overseer, closing R1, 28 Nov). |
| (new proposal, the overseer's) a hint, top centre, the first two times a red cut shows a tint (counted per save; `Leaf.Tune cut bRouteTintHint 0` turns it off) | "The red stretches of your trail are where you'll need to grip." (until 29 Nov: "...where a gust would take it.") | the usual hint style, 7 s | **Approved** (the overseer's wording, on); the owner judges it by playing. Ties the red ribbon to the label. Reworded for W1 (overseer, 29 Nov; the owner may change it): with a prize, the red stretches are where the carrier grips. Plain text, not under any switch. Shot: `Saved/RefShots/r1b-hint-1.png` in R1b's worktree (old wording). |

**The safe mark (O5, Game Off, 28 Nov; `Leaf.Tune cut bCutSafeMark 0` turns it off).** The cut arc shows the limit from the cut's first frame: a white bar across the arc at the size where the piece stops being safe in any gust, the arc's track green before it and red beyond it. While the piece is under the mark the label reads:

| Text | Colour | When |
|---|---|---|
| "Safe in any gust up to the mark" | green | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. The piece is still under the limit and the arc shows a mark (the leaf allows a piece bigger than the limit). Past the mark the label is "Too big for a gust" as before; where the whole leaf is under the limit there is no mark and the label stays "Safe in any gust". |

The labels speak for the recruits and for the scout sent home straight from the cut and left to walk. A scout the player takes over again, rides or walks off the trail is the player's to steer; no label can promise that, and the wording does not try.

The owner approved the three labels as starting wording (27 Nov) and judges them by playing. Settled 28 Nov: "branch" for limbs and boughs (the glossary), and no place in the line: the overseer closed R1 with red always "Too big for a gust" and the tint showing where (it would have made the red line 54 characters, against 39). The place is the part that teaches: AutoPlay's test walks touch nearly fully exposed bark somewhere on almost every trail, so most big pieces read red and the line says where.

Dropped (overseer, 28 Nov; not to be built): a line saying "A piece that was safe yesterday may be too big today". The safe mark on the arc already shows each day's limit from the cut's first frame.

#### The big one is yours to carry (W1, 28 Nov; `Leaf.Tune cut bHandCarry 0` turns it off)

Past the mark the piece is a prize: worth `PrizeMultiplier` (2) times its value at the nest, however it gets there; the line's recruits cut the mark's size, not the scout's. The words, as the overseer approved them for the owner to judge by playing; all in the existing places, none in the wind panel:

| Where | Text | Colour | When |
|---|---|---|---|
| Under the arc, past the mark | "Too big for a gust. Carry it home yourself: worth double." | red | Replaces "Too big for a gust" (O5's mark and R1's label stay as they were under the mark). With `PrizeMultiplier` other than 2 it reads "worth ×1.5". With amber on (parked), an amber label keeps its own words. |
| Carry read-out (both the text and the icon HUD) | the weight, the leaf's own multiplier as before, then "×2" in the prize's pale cream; a pale rim round the size bar (and round the leaf icon) | cream | While carrying a prize. The piece itself has the same pale rim in the world. |
| Prompt, carrying a prize | "{Send}: send home (a gust may take it)   Hold {Follow}: ride the trail yourself" while a trail toward the nest is in reach to ride; "{Send}: send home (a gust may take it)" without one (and while riding). "{Drop}: drop your piece for the bird" goes after either while the bird is out. | | **Approved** (overseer, 29 Nov; `Leaf.Tune cut bPrizeCarryPrompts 0` brings back W1's "{Send} Send home: a gust may take it"). Replaces "{Send}: send it home, or carry it to the nest yourself" for a prize only; a piece under the mark keeps that prompt exactly. Tells the player the laden ride goes home. No ride part at the nest itself (no ride home starts there). |
| Hint (top centre, the hint queue's first danger line), a prize carrier in a gust | "Grip! {Grip}" (Space on keyboard, A on a pad) | danger red, hero size, opaque panel (F7, `bPromptSizeMatch`: 1.3 times the prompt size, about the day title) | **Approved** (overseer, 29 Nov; `bPrizeCarryPrompts`). While a gust warning or the gust is on and the player's own prize carrier walks or rides on red bark (exposure in the HUD's exposed band, 0.6 and up; not in a knot). Every gust, not once per save or day; gone while the ant grips and back if it lets go too soon. The prompt line's gust prompt shows below it as before. A piece under the mark never gets it. |
| Delivery pop at the nest | "+12.4 A prize piece, home!" | delivery | A prize reaching the nest (sent home or carried). |
| If lost | the existing fall message | | Unchanged. |
| Recap row | "Prize pieces home: N of M" | detail | On a day a scout cut at least one prize. |
| Hint (a tip in the hint queue; once per save, the first time the arc passes the mark) | "Past the mark the piece is a prize: worth double, but a gust will take it unless you carry it and grip." | accent | Marked seen when it shows (`bPrizeHintSeen` in the save). |

The leaf read-out (the patch) counts and values pieces of the recruits' size: the cut's size or the mark, whichever is smaller.

R1's tint hint now reads "The red stretches of your trail are where you'll need to grip." (overseer, 29 Nov; it was "...where a gust would take it."). The owner may change it after playing.

Unchanged for a prize carrier who does not grip in time: the screen-edge wind warning (P3) and the prompt line's "Gust coming: hold {Grip} to grip, or move to the sheltered side" / "Gust! Hold {Grip} to grip", then "Blown off! The piece is lost".

### Leaf read-out, above the prompt (`DrawPatchPreview`)

| Old | New | Why |
|---|---|---|
| "Line 2 here: about 9 pieces, rich ×1.2" | "About 9 pieces on these leaves, each worth more" | No internal terms ("line", "here" for the patch, "rich ×"). "These leaves" points at the faint outlines drawn on the patch. The value word follows [Leaf value](#leaf-value). The text keeps the next trail's colour. It promises nothing about recruits, because they may be busy on other trails (and with recruits off there are none), and the read-out shows anyway. |
| (one leaf in the patch) | "About 3 pieces on this leaf" | Singular when the patch is a single leaf. |
| (one piece) | "1 piece left on these leaves" | No "about 1 pieces". |
| "Stripped. Fresh leaves are higher up." | "No leaf left here. Climb higher for fresh leaves." | "Stripped." alone read like a status code. Now it says what to do. |

### Trail rows, left (`DrawLineRows`)

| Old | New | Why |
|---|---|---|
| "Line 1" | "Trail 1" | See the glossary. **Removed (U1 round 2, 28 Nov, `bLeanPanels` on)**: the swatch in the trail's colour names it. |
| a thin bar in the trail's colour left of the row, and the name tinted | a filled square in the trail's colour (edged in faint text colour) before "Trail 1" | 28 Nov, owner: "how do I know which trail is 1?" The tint alone was hard to match to the ribbon on the bark. Numbers unchanged. |
| "Home 3   Lost 0" | keep | |
| "5 left   rich ×1.2" | "5 pieces left" ("1 piece left", "Used up") | Counted as the bar is: pieces still on the leaves, including those recruits are on their way to cut. The old number left those out, so a trail could read "0 left" beside a half-full bar. Value is dropped here (see [Leaf value](#leaf-value)). **Removed (U1 round 2, 28 Nov, `bLeanPanels` on)**: "N pieces left" / "Used up": the bar says it. The row is now the swatch, the bar and "Home 3   Lost 0" on one line. |
| "2 workers idle: lay a new line" | "2 recruits waiting for a new trail" ("1 recruit waiting…") | These are recruits, not workers. "Lay a new line" is jargon. |

### Prompts, bottom centre (`DrawPrompt`)

| Old | New | Why |
|---|---|---|
| "Blown off! The fragment is lost" | "Blown off! The piece is lost" | One word per idea. The next prompt says the worker walks home. |
| "Gripping. Hold on until the bird has passed" | keep | |
| "Bird diving! Hold {Grip} to grip      {Drop}: drop your piece" | keep | |
| "Walking home empty-handed.   {Cycle}: switch ant" | "Walking home empty-handed.   {Cycle}: shift to another ant" | **Approved** (the owner's word "shift", 28 Nov). O4, 28 Nov: the owner's word for it is "shift"; one verb for Tab everywhere. |
| "Gripping. Release {Grip} when the gust passes" | keep | |
| "{Send}: send it home, or carry it to the nest yourself" (carrying a prize, W1) | "{Send} Send home: a gust may take it" | **Approved** (overseer, 28 Nov); the owner judges it by playing. Only for a piece over the mark. |
| "{Send} Send home: a gust may take it" (carrying a prize, W1 follow-up, `bPrizeCarryPrompts`) | "{Send}: send home (a gust may take it)   Hold {Follow}: ride the trail yourself" with a trail toward the nest in reach; "{Send}: send home (a gust may take it)" without | **Approved** (overseer, 29 Nov); the owner may change it. Says that the laden ride goes home. |
| "Gust! You are sheltered here" (also shown while the gust is still coming) | "Gust coming: you're sheltered here" before the gust, "Gust! You're sheltered here" during it | It said "Gust!" before the gust arrived (seen in the 720p shots). The contraction matches the wind panel. |
| "Gust coming: hold {Grip} to grip, or get to the side away from the wind arrow" | "Gust coming: hold {Grip} to grip, or move to the sheltered side" | Shorter. Uses the wind panel's word instead of describing the arrow. |
| "Gust! Hold {Grip} to grip" | keep | |
| The four gust prompts above, shown to any ant in a gust | shown only while the controlled ant carries a piece or is cutting one | Playtest (15 Nov): "Gust popup comes even though I don't carry a leaf = no reason to grip". Without a piece the wind panel's warning stays; "Gripping. Release {Grip} when the gust passes" still shows if you grip anyway. |
| (new, 27 Nov, P3) | "The gust is pushing you: hold {Grip} to grip" | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. An empty ant on exposed bark is now pushed along the bark in a gust (`FWindTuning::bEmptyPush`), so gripping helps again; shown only while the push is noticeable (over 20 cm/s), never for a merely forecast gust. |
| "Worker 1 is walking home. Move to take over." (a scout walking home that the player looks at, `bShiftWalksOn`) | "Worker 1 is walking home. Move to take over.   {Cycle}: next ant" (the last part only while a tap would switch ants) | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. After one tap of shift a passive player could stay on that ant (the scripted run did for 100 s). |
| "Heading home on the trail.   {Cycle}: switch ant" | "Heading home on the trail.   {Cycle}: shift to another ant" | **Approved** (the owner's word "shift", 28 Nov). O4: one verb. |
| (new, O4, 28 Nov) once per save, the first time the cycle key would switch ants while the ant walks or rides away from the nest | "{Cycle}: shift to another ant", the large prompt (hero size, accent colour, like the ride prompt; since F7, 29 Nov, `bPromptSizeMatch`: the usual prompt size, in the accent colour), 7 s or until the player shifts | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. Owner's playtest: "There's no UI to indicate Tab = shift ants." Not at the nest, where the large ride prompt has its moment. Below the urgent prompts (falls, the bird, flies, gusts, gripping, cutting). |
| "Release to finish the cut" | keep | |
| "{Send}: send home      {Drop}: drop your piece for the bird" | keep | |
| "{Send}: send home      or carry it to the nest yourself" | "{Send}: send it home, or carry it to the nest yourself" | The old gap made "or carry it…" look like a second, keyless prompt. |
| "Hold {Cut}: cut" | "Hold {Cut}: cut a piece" | Says what you get. |
| (new, Game Off N2) a puffball within reach (70 cm), carrying or not | "{Cut}: burst it" | **Approved** (N2 brief). The brief's "Burst it" with the cut button's icon, in the prompts' "{Key}: verb" form. A tap, not a hold. Shown before the cut prompt when a leaf is also in reach (the press bursts the puffball). |
| (new, N2b) a whole puffball within reach, no piece, nobody holding one (`bPuffShot`) | "{Cut}: pick up the puffball" | **Approved** (overseer, 28 Nov). |
| (new, N2b) beside a whole puffball while another ant holds one | "One puffball at a time" | **Approved** (overseer, 28 Nov). |
| (new, N2b) the controlled ant holds a puffball | "Puffball ready. Hold {Cut} to aim, let go to fire" | **Approved** (overseer's spec). |
| (new, N2b) while aiming | "Let go of {Cut} to fire" | **Approved** (overseer, 28 Nov). Shown only with `bPuffAimCancel` off since F2. |
| (new, F2) while aiming, with the cancel (`bPuffAimCancel`, on) | "Release {Cut}: fire   {Cancel}: keep it" | The brief's wording (F2, owner 29 Nov: "should also have a way to cancel throw"). {Cancel} is right mouse ("RMB" as text until the set has a right-mouse icon) or the pad's B. Shown before "The bird is after Worker 2 ..." while aiming. |
| (new, F2) Controls page, with the cancel on | "{Cancel}  while aiming: keep the puffball" | Under the puff shot's row. |
| (new, N2b) the bird dives at an unattended scout and the controlled ant holds a puffball with a clear arc to it | "The bird is after Worker 2.   Hold {Cut} to fire at it   {Cycle}: shift to it" | Spec: "The bird is after Worker 2. Fire at it" beside "Shift to it"; "Hold {Cut} to" added since the shot is aimed while held (N2b agent). |
| (new, N2b) after a puff shot scares the bird off (3.5 s, the prompt area) | "The bird is scared off" | **Approved** (overseer's spec). |
| (new, N2b) the same in the dive's last second | "Scared off at the last second!" | **Approved** (overseer's spec). A miss shows nothing. |
| "{Send}: end this worker's trip" | keep | |
| "Riding the trail.   Move to step off" | keep | |
| "Hold {Follow}: follow the trail" | "Hold {Follow}: ride the trail" | One verb: the goal text and the riding prompt say "ride". |
| (D, 28 Nov) the ride prompt at the nest, large or usual size: worker 2 with only the first worker's trail out | "Hold {Follow}: ride your first worker's trail" | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. With the queue the ride goal no longer shows beside the large prompt, so the prompt says whose trail. Elsewhere on the tree "Hold {Follow}: ride the trail" as before. |
| (D, 28 Nov) the ride prompt at the nest, worker 3 (or later) with two or more trails out | "Hold {Follow} to ride a trail: the nearest one takes you" | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. The overseer's "ride a trail: the nearest one takes you" in the "Hold {Grip} to grip" form, so the sentence keeps its one colon. Worker 3 normally sees it in the usual size: the large ride prompt shows once per save, for worker 2. |
| "Everyone is home" | keep when nobody was blown off that day; otherwise "The day is over. Everyone is home: 1 worker was blown off and walked back empty-handed" ("2 workers were blown off…") | Playtest (15 Nov): "One ant died but at the end it says all got home". Blown-off workers do walk home, but the plain line read as if nobody fell. The recap's "Workers blown off" row gives the same count. |

### Goals and hints, top centre

| Old | New | Why |
|---|---|---|
| "Climb the trunk: the leaves start about 26 m up" | keep; (D, 28 Nov) shown until the ant is level with the lowest leafy branch (was: until 6 m below it) | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. |
| (new, D, 28 Nov) the first worker of a tree's first day, from the lowest leafy branch's height until its first cut | "Walk out along a branch. A leaf you can cut gets an outline." | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. Between the climb goal and the first leaf in reach nothing was on screen (27.6 s to 46 s in the scripted run, longer for a voter). It takes the climb goal's place in the queue, so it follows without a gap. |
| "Your first worker walks home on its own. Hold {Follow} on the cyan trail to ride it up" | "... on the blue-green trail to ride it up" (both versions of the hint) | **Approved** (overseer's colour names, 28 Nov). 28 Nov: the trail colours' plain names (glossary); trail 1 is blue-green. |
| (D, 28 Nov) both ride goals: condition | shown only while worker 2 is near the nest (was: whenever it walked without a piece, also at the top of the trail) | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. At the top of the trail it told the ant to ride up a trail it had just ridden. With the queue on, the large ride prompt usually takes the slot at the nest, so the goal shows only if the prompt has shown or is switched off. |
| (new, 15 Nov) day 1, second worker, while recruits are out on the first trail | "Your first worker walks home on its own, and recruits follow its trail to fetch pieces. Hold {Follow} on the blue-green trail to ride it up" (until 28 Nov: "the cyan trail") | **Approved** (15 Nov; colour name by the overseer, 28 Nov). A new colony has two recruits from day 1. This is where the player first sees them, so it says what they do; without recruits (Leaf.Recruits 0) the line above shows instead. |
| "A bird hunts on the wind. Stay off the red, grip when it dives, or drop your piece in the open to draw it away." | "A bird is out today. It swoops at ants carrying pieces on exposed bark: stay off the red, grip when it dives, or drop your piece in the open to draw it away." | "Hunts" suggests the bird eats ants (teen rating, nothing that reads as cruelty). Now says who it goes for and why red matters. |
| (bait off) "A bird hunts on the wind. Stay off the red, or grip when it dives." | "A bird is out today. It swoops at ants carrying pieces on exposed bark: stay off the red, or grip when it dives." | Same. |
| (28 Nov, P4 round 2) the bird hint above, at four lines | three hints, each once a session at its moment (overseer): a, the first bird day when the bird first circles: "A bird is out today. It dives from above at ants carrying pieces in the open."; b, the first dive at the player's ant or the first "The bird is after Worker N" prompt: "{Grip} Grip, get under a branch, or {Drop} drop your piece to draw it away." (no bait: "{Grip} Grip, or get under a branch."; `bDiveFromAbove` off: "{Grip} Grip, or {Drop} drop your piece to draw it away."); c, the first later day it watches yesterday's lines, when it circles: "It watches where the colony cut yesterday." | **Approved** (overseer, 28 Nov). Four lines was too long. Each says one thing when it is true: that it is out, what to do as it dives, where it looks. At most two lines each at 1280x720. |
| (28 Nov, P4 round 2) wind panel, bird line while it circles over old lines | "watching this branch" (the ant is on the watched branches) / "watching below you" / "watching around you" / "watching above you" (text version "Bird watching ..."), at every resolution. Was "watching the branches below you" etc., with the short form only where the panel was too narrow (28 Nov, overseer: one form) | **Approved** (overseer, 28 Nov). Says where it watches from where the player is, so hint c can be used (overseer: relative to the controlled ant, not thirds of the tree, which read "low" all early game). "Around" is within 6 m in height. **Removed (U1, 28 Nov, `bLeanWindPanel` on)**: no words; an up or down arrow beside the bird, none for "around", a ring for "this branch" (text HUD: "Bird ↑", "Bird ↓", "Bird", "Bird: this branch"). |
| (new, 27 Nov, shelter knots) once a session, when a gust warning starts with a knot within 8 m (F6, 29 Nov, `bKnotFirstSight`: during a gust warning or gust while a knot is on screen; see "Knot words") | "A knot in the bark. Nothing can reach an ant in there.", then (D, 28 Nov) "Gust coming: step into a knot. Nothing can reach an ant in there." during the gust warning and "Gust: step into a knot. Nothing can reach an ant in there." once the gust is on (approved by the overseer, 28 Nov: the hint stays due through the gust and runs 9 s) | **Approved** (N1 brief); the new wording **Approved** (overseer, 28 Nov); the owner may change any of it after playing It shows as a gust warning starts, and an empty ant gets no gust prompt, so the hint is the only place that says what to do. "Nothing" covers both the gust and the bird. **Removed (U1 round 2, 28 Nov, `bLeanPanels` on)**: not while the ant is already inside the knot (the hint stays due and shows if it steps out while it lasts). |
| (O2) prompt line, the player's own laden ant with a swarm ahead on its way home (bird, flies and gust prompts win) | "Flies ahead on this trail.   Walk at them and they scatter"; in a gust "Flies ahead on this trail, down in the gust.   Walk past them now" | **Approved** (the overseer's wording). The overseer's "Flies ahead on this trail" plus the answer, in the prompt style. |
| (new, N3 follow-up) prompt line, while a laden scout walking home on its own nears a swarm (the bird's prompt wins) | "Flies wait on Worker 1's way home.   {Cycle}: shift to it and walk through them" | **Approved** (the overseer's wording). The overseer's wording, in the form of the bird's shift prompt ("The bird is after Worker 1.   {Cycle}: shift to it"). After a fall: "Blown off! The piece is lost.   Flies wait on Worker 1's way home.   {Cycle}: shift to it". |
| (new, Game Off N2, the overseer's wording) a puffball day, once at the day's start, below the bird's and the flies' hints when they show | "Puffballs are out on the uncut branches. Burst one to send the bird away." | **Approved** (the overseer's wording). Says where to look (branches nobody has cut on) and why. The wind map rings them in cream; no text there. |
| (new, 28 Nov, O3) the same hint with `Leaf.Tune bird bPuffballNearWork` on (default) | "Puffballs grew on the branches near your trails. Burst one to send the bird away." | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. The old line ("uncut branches") no longer says where they are: they now grow by the trails and where branches leave the trunk or a bigger branch. With the switch off the old line shows. |
| (new, N2b) the same hint with the puff shot on | "Puffballs grow near your trails. Pick one and fire it at the bird." | **Approved** (overseer, 28 Nov: ends with what to do, one line at 720p). |
| (O2, the overseer's wording) the first fly day (day 4), while a swarm is on a trail, `bClingInGust` on | "Flies wait where the air is still. A gust pins them to the bark; walk past then, or walk your own ant at them." | **Approved** (the overseer's wording). Adds the gust as the moment to pass; drops the pestering sentence. |
| (new, Game Off N3) the first fly day, while a swarm is on a trail (`bClingInGust` off) | "Flies wait where the air is still. They pester ants until they drop their piece. Walk your ant at them and they scatter." | **Approved** (N3 brief). The brief's wording: the three rules (where they are, what they do, the answer). Nothing is hurt. |
| (O8, overseer 28 Nov, after the owner's "what do flies actually do?") the first fly day, while a swarm is on a trail (`Leaf.Tune flies bHarmHints`, on; replaces both rows above) | "Flies pester ants until they drop their piece. Walk your own ant at them and they scatter." | **Approved** (the overseer's wording). The harm first, then the answer, in the fewest words; the gust moves to its own hint (next row). |
| (O8, overseer 28 Nov) once a session, the first time a swarm is down on the bark in a gust with the controlled ant in sight of it (on screen within 30 m, or within 10 m), through the hint queue (a warning, `FliesHintSeconds`) while the gust holds | "A gust pins the flies to the bark. That is the moment to pass." | **Approved** (the overseer's wording). Said when it is true and can be seen. |

### Shift banner, centre (`DrawShiftBanner`)

| Old | New | Why |
|---|---|---|
| "Day 3: the old giant" | keep | |
| "Worker 2 of 3 sets out" | keep | |
| "Worker 2 heads home with its piece" | keep | |

## Harvest and fast-forward (`DrawHarvest`)

| Old | New | Why |
|---|---|---|
| "Harvest: the colony brings in the rest" | "Harvest: your recruits bring in the rest" | Names who is doing it. |
| "Fast-forward: the last workers head home" | keep | |
| "Skipping...", "Speed ×5   Recruits out: 3   Trips left: 7" | keep | Plain enough, and the numbers show what is left. |
| "{Grip}: skip      {Cycle}: next line" | "{Grip}: skip      {Cycle}: next trail" | Glossary. |
| (O6, 28 Nov) the same line with the cycle key on the ants (`bHarvestCycleAnts`) | what the camera shows, then the buttons: "Worker 2 walking home. Move to take over      {Grip}: skip      {Cycle}: next ant"; "Worker 2 walking home empty-handed ..." (blown off); "A recruit on the blue-green trail ..."; "The pink trail ..." (both after the trail's swatch; "A recruit on Trail 1" and "Trail 2" until 28 Nov); at the nest only the buttons. "{Cycle}: next ant" while the next view is an ant, else "next trail"; no cycle part when there is nothing else to show | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. Owner's playtest: Tab there should switch ants. The name says whose walk it is; "Move to take over" only where moving does (`bShiftToReturning`). |

## End-of-day recap (`DrawRecap`)

| Old | New | Why |
|---|---|---|
| "Day 3: today's cut from the old giant" | keep | The "Director's Cut" theme title. |
| "Tree 1: day 3 on this tree" | keep | |
| row: "Line 1" | "Trail 1", then (28 Nov) a swatch in the trail's colour and "Blue-green trail" (the other columns moved right to make room) | **Approved** (overseer, 28 Nov). Glossary. |
| row: "Home 3", "Lost 0", "Hauled 6.2" | keep | |
| row: "Patch left 5" | "Left 5" | "Patch" is never taught. It sits beside "Home" and "Lost". Counted as in the trail rows. |
| "and 2 more" | "and 2 more trails" | Says more of what. |
| "Leaf hauled: 12.3", "Best day yet!", "Best day so far: 15.0" | keep | |
| "Fragments brought home: 12" | "Pieces brought home: 12" | Glossary. This counts every piece, recruits' included. |
| "Recruits: 9 pieces home, 2 lost to the wind" | keep | |
| "Largest fragment: 3.1" | "Largest piece: 3.1" | Glossary. |
| "Workers blown off: 1", "Trail laid: 140 m", "Pieces lost to the bird: 2" | keep | |
| (new, Game Off N3) on fly days | "Pieces lost to flies: 3" | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. Same form as the bird's row. |
| (new, Game Off N2) on a day a puffball sent the bird away | "The bird stayed away after the puffball" | **Approved** (N2 brief). The brief's wording; below "Pieces lost to the bird". |
| (new, N2b) on a day a puff shot scared the bird off | "Bird scared off: 3 times" ("1 time") | **Approved** (overseer's spec). Shown when at least one. |
| (new, W1) on a day a scout cut a prize | "Prize pieces home: 1 of 2" | **Approved** (overseer, 28 Nov); the owner judges it by playing. After the clean cuts row. |
| "Tomorrow the colony moves to a new tree" | keep | Also on the nest screen. |
| "Press E or click to go into the nest" | keep | |

### Colony meter, recap and nest (`DrawColonyMeter`)

| Old | New | Why |
|---|---|---|
| "Colony: 125.4 hauled in all" | "Colony growth: 125.4 hauled in all" | Says what the bar is (the growth meter with the milestones), using the HUD's "hauled in all". |
| milestone numbers, "new tree" | keep | |

## Title (`DrawTitle`)

| Old | New | Why |
|---|---|---|
| "Leafline", "You are a leafcutter ant on an enormous tree.", "Cut a piece of leaf, send the worker home along your scent trail, and take over the next one." | keep | |
| "{Cut} cut (hold)      {Send} send home      {Follow} follow a trail (hold)" | "{Cut} cut (hold)      {Send} send home      {Follow} ride a trail (hold)" | One verb. |
| "{Grip} grip in a gust (hold)      {Cycle} switch ant (tap), wind map (hold)" | "... {Cycle} shift ants (tap), wind map (hold)" | **Approved** (the owner's word "shift", 28 Nov). O4: one verb for Tab. |
| other control lines | keep | |
| "Press E or click to continue: day 3" | "Press E or click to start day 3" | The colon read like a log line. A day quit midway restarts at dawn, so "start" is true. |
| "Press E or click to begin", "{Back}: credits" | keep | |
| (new, D, 28 Nov) | "SHIFT from ant to ant: tap {Cycle} to take over any worker out on the tree." (accent colour, under the intro) | Game Off: the theme word in the game's own terms, one line. **Approved** (overseer, 28 Nov); the owner may change any of it after playing. "SHIFT" in capitals here only; everywhere else "shift" (checked 28 Nov: no other player-facing line has it in capitals). |

## Nest (`DrawNest`, `Game/Upgrades.cpp`)

| Old | New | Why |
|---|---|---|
| "The nest", "Leaf to spend: 40.0" | "The nest", "Leaf to spend: 40" | Playtest (15 Nov): "7.6" beside whole-number costs read as decimal costs. Whole leaf, rounded down; the buy test (`ULeaflineGameInstance::GetSpendableLeaf`) uses the same number. |
| Mandibles: "Cut faster." | "Cut faster (recruits too)." | It affects recruits too (design.md). |
| Strength: "Reduce carry slowdown." | "Big pieces slow you down less." | Plain words instead of a stat name. |
| Grip: "Withstand stronger gusts." | "Hold on in stronger gusts (recruits too)." | Plainer. Affects recruits too. |
| Stamina: "Reduce sprint stamina drain." | "Sprint for longer." | |
| Brood: "More recruits to work your lines." | "More recruits to fetch pieces along your trails." | No "lines". A new colony already has two recruits (they are first met on day 1's first trail, see the day-1 goal); this line says what more of them do. |
| Brood row, beside the name: nothing | "2 -> 3 recruits" (the pool now and after buying; "12 recruits" once maxed) | Playtest (15 Nov): "The worker upgrade doesn't provide more workers?" Brood adds recruits, not workers; the count says so. |
| upgrade names, "Cost 40", "Max", "Start day 4", "Start day 4 on a new tree" | keep | |
| (new, Game Off N3, shown once the flies have come) Guards: | "Tiny guard ants ride the pieces and keep flies off." | **Approved** (N3 brief). The brief's wording. Three level pips instead of six. |
| (O8, overseer 28 Nov) the nest screen after the first fly day, above the Guards row (`Leaf.Tune flies bGuardsNote`, on) | "Pieces lost to flies: 3" | **Approved** (the overseer's wording: the recap's row). Checked: the Guards row says what it prevents ("keep flies off"); with what the flies cost today right above it, the purchase explains itself. |
| (new, Game Off N2) Puffballs: | "Puffball fungus takes root on the tree. Burst one and the bird stays away all day." | **Approved** (N2 brief); "grows on the tree" is open for the owner. The brief's wording. One level pip, pushed right of the line when the line is longer than the others. "Takes root" is loose for a fungus; "grows on the tree" would be exact if the owner prefers. |
| (new, N2b) Puffballs with the puff shot on: | "Puffballs grow near your trails. Pick one and fire it to scare the bird off." | **Approved** (overseer's spec). |
| (new, N2b) Controls page, with the puff shot on | "{Cut}  by a puffball: pick it up; then hold to aim, let go to fire" | **Approved** (overseer, 28 Nov). |
| "{Choose}: choose      {Confirm}{orclick}: buy or start      {Back}: start the next day" | keep | |

F5, the nest screen art "Chamber walls" (29 Nov, `Leaf.Tune nest bNestScreenArt2`): no text changes.

| Old | New | Why |
|---|---|---|
| Credits: "Codex (OpenAI): concept and key art, the HUD icons, code reviews and programming" | "Codex (OpenAI): concept and key art, the HUD icons, the nest screen art, code reviews and programming" | **Approved** (overseer, 29 Nov). Codex made the nest screen art (F5). `Content/Leafline/UIRaw/credits.txt`. |
| Credits: "The frames and backgrounds of the menu screens and the HUD boxes" (Cookiehero) | "The panels of the menu screens (all but the nest screen), the HUD and hint boxes and the selected menu button" | **Approved** (overseer, 29 Nov: make the credits agree with the build; the nest screen art is Codex's). Matches the Game Off page and the README. |
 The art (Codex's backdrop, card frame, garden and milestone chambers) is drawn behind the card; every row, price, prompt and the Start row keep their wording and their place.

## Move card (`DrawMoveCard`, `World/DayDirector.cpp`)

| Old | New | Why |
|---|---|---|
| "The colony moves to a tall spire" | keep | |
| tree names: "the old giant", "a spreading giant", "a tall spire", "a leaning elder" | keep | |
| "A new tree: taller, with richer leaves and stronger gusts." | "A new tree: taller and windier, and its leaves are worth more." | No "rich", the same idea as the leaf read-out. |
| "Press E or click to begin day 6" | "Press E or click to start day 6" | Same verb as the nest's "Start day 6". |

## End card (`DrawEndCard`)

All kept: "The colony thrives", "Enough leaf has come home to feed the fungus garden for a season.", "Thank you for playing Leafline. The trees keep growing, and so can the colony.", "Press E or click to keep playing".

## Pause, options, controls, credits

| Where | Old | New | Why |
|---|---|---|---|
| Pause | "Paused", "Resume", "Controls", "Options", "Credits", "Quit", the two prompt lines | keep | |
| Options | "Mouse sensitivity", "Invert look", "Volume", "Graphics", "Back", the prompt lines | keep | |
| Options (new, 27 Nov, P3) | "Edge warnings", values "Off", "25%" to "100%" | new | **Approved** (overseer, 28 Nov); the owner may change any of it after playing. The strength of the screen-edge darkening for gusts and the bird's dive. "Edge warnings" fits the value column; "Screen-edge warnings" is clearer if the row has room. |
| Options values (`LeaflinePlayerController.cpp`) | "0.50", "On"/"Off", "80%", "Low"/"Medium"/"High"/"Epic" | keep | "Epic" is the engine's name for the top level. "Ultra" is an option if the owner prefers. |
| Controls | "follow a trail (hold)" | "ride a trail (hold)" | One verb (the title screen has the same list). |
| Controls | "grip in a gust or a dive (hold)" | "grip in a gust or a bird dive (hold)" | "A dive" alone is unclear. |
| Controls | "Showing the pad. A key or the mouse shows the keyboard." | "Showing the controller. Press a key to show the keyboard." | "Controller" is the usual word. Instruction first. |
| Controls | "Showing keyboard and mouse. A pad button shows the pad." | "Showing keyboard and mouse. Press a controller button to show the controller." | |
| Controls | "switch ant (tap), wind map (hold)" | "shift ants (tap), wind map (hold)" | **Approved** (the owner's word "shift", 28 Nov). O4: one verb for Tab (the title screen's list too). |
| Controls | other rows | keep | |
| Credits page | "Credits", "Back", "{Choose}: scroll      {Back}: back" | keep | |

## The first five minutes (D, 28 Nov): approved and applied

Approved (overseer, 28 Nov); the owner may change any of it after playing. From the fresh-save timeline (`docs/reviews/first-five-minutes.md`, before and after tables there). Each line is also in its section above.

| Where | Was | Now |
|---|---|---|
| Climb goal | "Climb the trunk: the leaves start about 32 m up", gone 6 m below the leaves | the same words, kept until the ant is level with the lowest leafy branch |
| Branch goal (new) | nothing between the climb goal and the first leaf in reach | "Walk out along a branch. A leaf you can cut gets an outline.", from that height until the first worker's first cut |
| Ride goal | worker 2 walking without a piece, anywhere (also at the top of the trail) | only near the nest |
| Ride prompt at the nest (large or usual) | "Hold {Follow}: ride the trail" | worker 2, the first worker's trail only: "Hold {Follow}: ride your first worker's trail"; worker 3 or later, two or more trails: "Hold {Follow} to ride a trail: the nearest one takes you" |
| Knot hint | "A knot in the bark. Nothing can reach an ant in there." | "Gust coming: step into a knot. Nothing can reach an ant in there." during the warning; "Gust: step into a knot. Nothing can reach an ant in there." once the gust is on (approved by the overseer, 28 Nov) |
| Prompt on a scout walking home that the player looks at | "Worker 1 is walking home. Move to take over." | "Worker 1 is walking home. Move to take over.   {Cycle}: next ant" |
| Title line | "SHIFT from ant to ant: tap {Cycle} to take over any worker out on the tree." | unchanged; the only line with "SHIFT" in capitals |

## For the owner (not changed here)

- **Credits placeholders.** Done 15 Nov: the UI art credit is gone (no UI art in the MegaJam build), and the Friend A lines in `Content/Leafline/UIRaw/credits.txt` are commented out until their feedback comes in.
- **Build line.** The faint bottom-left line ("dev build | the old giant, seed …, day 3 | Leaf.Goto …") is debug text. Done 15 Nov: `bShowBuildLine=False` in `DefaultGame.ini`, so it is off in the submission build (`Leaf.BuildLine 1` shows it).
- **design.md** quoted the old read-out ("about 8 pieces, rich ×2.1"). Done 15 Nov: it quotes the new one.
- **Prompt fallbacks.** `UI/PromptIcons.cpp` has text fallbacks ("E / LMB", "left stick") that show only if a button image is missing. Left as they are.

## Checked: nothing a player sees

These files have no player-facing text, only log lines, debug commands, asset paths and sound names: `World/BirdSystem.cpp`, `Game/LeaflinePlayerController.cpp` (apart from the option values above), `Colony/LineSystem.cpp`, `Colony/NestActor.cpp`, `Ant/AntPawn.cpp`, `Tree/TreeActor.cpp`, `World/WindSystem.cpp`, `UI/Skin.cpp`, `Game/LeaflineShots.cpp` and `Debug/*`.

## Knot words (29 Nov)

Every player-facing line that names a shelter knot lives in `Source/AntTreeGame/UI/KnotWords.h`, so a rename of the word is one file. The owner (29 Nov): "a knot", never "the knot" for a knot in general.

| Where | Line, as shown | Status |
|---|---|---|
| (F6) First sight (hint queue, in reach, 9 s): once per save, the first time a knot is clearly on screen in calm weather (within 6 m of the ant, facing the camera, no wood between, for 1 s); never in a gust warning, a gust or a bird dive | "A knot in the bark. An ant inside is safe from wind and the bird." | **Approved** (overseer, 29 Nov; the owner may veto). `Leaf.Tune day bKnotFirstSight False` turns it off |
| Knot hint, gust warning (hint queue, danger) | "Gust coming: step into a knot. Nothing can reach an ant in there." | **Approved** (owner, 29 Nov: "a knot"); was "step into the knot". F6 (`bKnotFirstSight`): only while a knot is on screen by the first sight's test (not merely within 8 m); counts as the first sight |
| Knot hint, in a gust | "Gust: step into a knot. Nothing can reach an ant in there." | **Approved** (owner, 29 Nov); was "step into the knot". F6: as the warning's line |
| (F6) The controlled ant first stands in a knot | no new text: the panel's "In a knot, safe" | Approved (overseer, 29 Nov) |
| Wind panel, short lines (`bPanelShortLines`, default) and the text HUD | "In a knot, safe" | Approved (owner, 29 Nov) |
| Wind panel, lean icons (`bPanelShortLines` off) | "In a knot" | unchanged |
| Wind panel, old icon panel (`bLeanWindPanel` off) | "in a knot, safe" | unchanged |
| Text HUD, old panel | "You're in a knot, safe" | unchanged |


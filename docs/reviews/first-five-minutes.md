# Voters' first five minutes (D, 28 Nov)

A fresh save played from the log and screenshots by `Tools/d_first5_test.sh` (new save slot, title screen first, scripted input: worker 1 climbs the trunk, then is put beside a leaf; workers 2 and 3 ride the first trail; each cuts 3 s and is sent home; harvest, recap, nest, day 2). Timelines from `Tools/d_timeline.sh`; times are seconds since day 1 started (the title shows at 1.6 s and is confirmed at 8.7 s). Same tree every run (the old giant, seed 675856). The script's input is a stand-in for a player: its climb is straight up the trunk at walking speed and it is put beside leaves, so a real voter spends longer between the hints, which spreads them out rather than packing them closer.

Runs: `Saved/Logs/D-first5-before1.log` (build before the queue), `D-first5-q0.log` and `D-first5-r0.log` (queue built, switched off: the same timeline as before, day 1 matching to 0.1 s), `D-first5-q1.log`, `D-first5-r1.log` and `D-first5-r1b.log` (queue on; r1b after the last rule changes), `D-birdb3.log` (day 2, the bird dives at a scout walking home: `Leaf.ShiftTest look`). Shots in `Saved/RefShots/d-first5-<tag>/`.

## 1. Moments where nothing says what to do next

| When | What the player sees | Shot |
|---|---|---|
| Day 1, 27.6 s until a leaf is in reach (in the script 46 s; for a voter as long as it takes to find a leaf) | The climb goal goes off 6 m *below* the first leaves ("the leaves start about 32 m up" is gone by 26 m). Nothing then says to leave the trunk for a branch, or that a leaf gets an outline and "Hold {Cut}" once the ant is close. Only the wind panel is on screen. | `d-first5-before1/d-05.png` |
| Day 1, end of worker 2's ride (92.6 s) | The ride goal comes back at the *top* of the trail: "... Hold {Follow} on the blue-green trail to ride it up", while the ant is already up there. The useful step (a leaf near the trail's end, cut it) is not named; the small prompt says "Hold {Follow}: ride the trail" for a frame, then nothing until a leaf is in reach. Its condition is "worker 2, walking, no piece", anywhere on the tree. | log 92.6 s |
| Day 1, the knot hint (37.8 s, during the climb) | "A knot in the bark. Nothing can reach an ant in there." It names the knot but not the action: an empty ant gets no gust prompt (only a carrying one does), so nothing says to step into it now. | `d-first5-before1/d-06.png` |
| Day 1, worker 3 at the nest | Two trails at the nest; "Hold {Follow}: ride the trail" rides whichever is in reach. Not blocking (either trail works), but the player is not told which. | `d-first5-before1/d-20.png` |
| After a tap of shift onto a worker walking home | "Worker 1 is walking home. Move to take over." Nothing says another tap goes on to the next ant (the small "{Cycle} shift" tag by the worker pips does say it). The scripted run stayed on that ant for 100 s: a passive player can stall here. | log 119.6 s |
| Day 2 start | No goal (day 2 has none by design); the small prompt "Hold {Follow}: ride the trail" at the nest covers it. Fine. | |

Everything else in day 1 has a prompt: the title, the climb goal, the cut prompt with the patch read-out, the clean-cut prompt while cutting, the cut label and safe mark, "send it home", the ride prompts, riding, the harvest help line, the recap and the nest menu.

## 2. Day-1 hints and large prompts, before (queue off)

From `D-first5-q0.log` (identical to `before1` to 0.1 s for day 1). "Large" means top-centre hint, large bottom prompt or worker banner; the small bottom prompt line runs under all of it.

| On (s) | For (s) | Hint | On screen at the same time |
|---|---|---|---|
| 8.7 | 3.5 | Banner "Day 1: the old giant / Worker 1 of 3 sets out" | **climb goal** |
| 8.7 | 18.9 | Goal "Climb the trunk: the leaves start about 32 m up" | **banner** (first 3.5 s) |
| 37.7 | 9.0 | Knot hint (gust warning, knot 1.4 m away) | – |
| 51.0 | 7.0 | Tint hint "The red stretches of your trail are where a gust would take it." (first red cut) | cut label "Too big for a gust", patch read-out |
| 58.0 | 2.5 | Banner "Worker 2 of 3 sets out" | **ride goal, large ride prompt** |
| 58.0 | 9.6 | Ride goal "Your first worker walks home on its own, and recruits follow its trail to fetch pieces. Hold {Follow} on the blue-green trail to ride it up" | **banner, large ride prompt** (same instruction twice) |
| 58.0 | 9.6 | Large ride prompt "Hold {Follow}: ride the trail" | **banner, ride goal** |
| 68.0 | 7.0 | Large shift prompt "{Cycle}: shift to another ant" (0.4 s after the ride started) | – (0.4 s after the ride prompt went) |
| 92.6 | 4.0 | Ride goal again, at the top of the trail (see section 1) | patch read-out, cut prompt |
| 99.0 | 7.0 | Tint hint (second red cut) | cut label, then **banner** |
| 103.0 | 2.5 | Banner "Worker 3 of 3 sets out" | **tint hint** |

Day 2 (`D-first5-r0.log`, the first bird day): the banner "Day 2: the old giant / Worker 1 of 3 sets out" (3.5 s) and bird hint a "A bird is out today..." (9.1 s) come on in the same frame.

Not seen in these runs: bird hints b and c, the flies' hint (flies from day 4 on tree 1), the puffball hint (needs the Puffballs upgrade), the amber hint (needs a trail that keeps out of the wind). Their triggers are unchanged; the queue covers them the same way.

**Collisions against the rule (no two within about 8 s, never two at once):** day start (banner + climb goal, 3.5 s together); worker 2 at the nest (three at once: banner, ride goal and large ride prompt, the last two saying the same thing); ride prompt to shift prompt 0.4 s apart; tint hint under worker 3's banner; day 2 start (banner + bird hint a). Knot to tint was 4.3 s apart.

## 3. The queue (`FDayTuning::bHintQueue`, on)

How it works: `docs/tech.md`, UI, "One large prompt at a time". Kinds in order: danger, what to do now (bird b in a dive, the knot in a gust); warnings (bird a, flies); in reach (large ride, large shift); goals (climb, ride); tips (amber, tint, puffballs, bird c). Danger and warnings interrupt lower kinds (danger interrupts a warning). Nothing starts over a banner, and a banner pauses the hint on screen. Gaps after the last large prompt ended: danger and warnings 0, in reach 3 s, goals 5 s, tips 8 s. Once on screen the knot and bird hints run their full time, as before.

After (queue on, day 1; `D-first5-q1.log`, the knot row from `r1b`, which has the final rules):

| On (s) | For (s) | Hint | Waited | On screen at the same time |
|---|---|---|---|---|
| 8.7 | 3.5 | Banner "Day 1 ..." | – | – |
| 12.2 | 15.5 | Climb goal | 3.5 s (banner) | – |
| 38.0 | 9.0 | Knot hint | 0 | – |
| 54.2 | 3.9 | Tint hint (cut short: worker sent home) | 3.1 s (8 s tip gap after the knot) | cut label, patch read-out |
| 58.1 | 2.5 | Banner "Worker 2 of 3 sets out" | – | – |
| 61.1 | 6.6 | Large ride prompt | 3.0 s (banner, then 3 s after the tint) | – |
| – | – | Ride goal at the nest | never shown: the large ride prompt (in reach) wins, and both end when the ant rides | |
| 70.7 | 7.0 | Large shift prompt | 3.0 s (gap after the ride prompt) | – |
| 92.7 | 4.0 | Ride goal at the top of the trail (section 1; unchanged) | 0 | patch read-out, cut prompt |
| – | – | Second tint hint | due at 99.0, dropped unshown: the banner and the gap outlast the piece | |
| 103.1 | 2.5 | Banner "Worker 3 of 3 sets out" | – | – |

Nothing is ever on screen with another large prompt. Gaps between large prompts on day 1: 0 (banner to goal), 10.2 s, 8.0 s, 0 (tint to banner), 0.5 s (banner to ride prompt), 3.0 s, 14.9 s, 6.4 s.

Day 2 (queue on, `D-first5-r1.log` and `D-birdb3.log`, the first bird day):

| On (s) | For (s) | Hint | Waited | Notes |
|---|---|---|---|---|
| 3.0 | 2.8 | Banner "Day 2: the old giant / Worker 1 of 3 sets out" | – | bird hint a due at 2.9 s |
| 5.8 | 0.2 | Bird hint a | 2.9 s (banner) | paused by the next banner |
| 6.0 | 2.5 | Banner "Worker 2 of 3 sets out" | – | the bird dives at worker 1 (walking home) at 6.8 s; the small prompt says "Bird diving! Hold {Grip} to grip ..." |
| 8.5 | 7.0 | Bird hint b "{Grip} Grip, get under a branch, or {Drop} drop your piece ..." | 1.7 s (banner) | danger: ahead of hint a |
| 16.9 | 9.0 | Bird hint a again, its full time | 1.0 s | |

Before the last two rule changes (`r1`), hint b was dropped after 1.1 s when the bird flew off, and in the shift test it waited behind hint a until the dive was over. Hence the split between danger and warnings, and shown hints running their full time.

One frame of overlap remains when a banner appears over a hint: the queue decides a frame late, so the HUD log shows `also: banner` for one frame (16 ms) before the hint steps aside.

What the queue costs: the ride goal's sentence about recruits ("recruits follow its trail to fetch pieces") is no longer seen at the nest, since the large ride prompt takes the slot (proposal below). Tips that fall due late in a cut can be dropped (the second tint hint above); they come at a later cut while the per-save count allows (tint twice, amber once).

## 4. Questions for the overseer

1. **Kinds.** Bird hint b and the knot hint count as danger (they say what to do now); bird hint a and the flies' hint as warnings. Recommendation: keep.
2. **Gaps for the action in reach and the goals.** The rule says about 8 s; the queue uses 8 s for tips but 3 s for the large ride and shift prompts and 5 s for goals, so a tip cannot hold the action back while the player stands at the nest. Recommendation: keep 3 / 5 / 8. With 8 s everywhere (`Leaf.Tune day HintGapReach 8`, `HintGapGoal 8`) the large ride prompt would have come 8 s after the tint hint, by when a player who read the small prompt is already riding.
3. **Banners.** Banners are not queued themselves; hints wait for them, a banner pauses the hint on screen, and the next hint may follow 0.5 s after a banner. Recommendation: keep (the banner names the worker; the next instruction should follow at once).
4. **The flies' hint** showed all the while a swarm was out on its hint day; with the queue it shows 10 s (`FliesHintSeconds`), since a danger hint that never ends would block every other hint for the day. Recommendation: 10 s.

## 5. Wording and condition proposals (applied 28 Nov, section 6)

In `docs/ui-text.md`, "Proposals (D, 28 Nov)", now "The first five minutes (D, 28 Nov): approved and applied": the climb goal kept until the first leafy branch and then "Walk out along a branch. A leaf you can cut gets an outline"; the ride goal only near the nest; the large ride prompt naming the first worker's trail; the knot hint saying to step in; the walking-home prompt naming {Cycle} for the next ant.

## 6. After the wording round (28 Nov)

The overseer approved the proposals in section 5 (wording in `docs/ui-text.md`, "The first five minutes"). The ride goal at the top of the trail is gone rather than replaced: its condition is now near the nest only. Run: `Saved/Logs/D-first5-w1.log` (Q=1, fresh save, same script and tree), shots in `Saved/RefShots/d-first5-w1/`; the walking-home prompt from a short run, `Saved/Logs/D-wording-walk.log` (worker 1 sent home, then `Leaf.Cycle` onto it). The shots of each changed line, at 1280x720: `Saved/RefShots/d-wording/`.

Day 1, before (queue off, from section 2) and after (queue on, the new wording):

| Before: on (s) | For (s) | Hint | After: on (s) | For (s) | Hint |
|---|---|---|---|---|---|
| 8.7 | 3.5 | Banner "Day 1 ...", with the climb goal under it | 8.8 | 3.5 | Banner "Day 1 ..." alone |
| 8.7 | 18.9 | Climb goal, gone 6 m below the leaves | 12.3 | 18.5 | Climb goal, until level with the lowest leafy branch |
| – | – | nothing on screen for 10.1 s | 30.8 | 7.1 | **Branch goal** "Walk out along a branch. A leaf you can cut gets an outline." (same slot, no gap) |
| 37.7 | 9.0 | Knot hint "A knot in the bark. ..." | 37.8 | 9.0 | Knot hint "**Gust coming: step into the knot.** Nothing can reach an ant in there." (the branch goal steps aside) |
| 51.0 | 7.0 | Tint hint, under the cut label | 56.0 | 2.1 | Tint hint (8 s after the knot; cut short by the send-home) |
| 58.0 | 2.5 | Banner "Worker 2 of 3 sets out", with the ride goal and the large ride prompt | 58.2 | 2.5 | Banner alone |
| 58.0 | 9.6 | Ride goal (recruits sentence), the same instruction as the prompt | – | – | not shown: the large ride prompt has the slot |
| 58.0 | 9.6 | Large ride prompt "Hold {Follow}: ride the trail" | 61.2 | 6.6 | Large ride prompt "Hold {Follow}: **ride your first worker's trail**" |
| 68.0 | 7.0 | Large shift prompt, 0.4 s after the ride prompt | 70.8 | 7.0 | Large shift prompt, 3.0 s after |
| 92.6 | 4.0 | Ride goal again at the top of the trail ("... to ride it up") | – | – | gone (the goal shows only near the nest) |
| 99.0 | 7.0 | Second tint hint, then under worker 3's banner | 99.1 | 4.1 | Second tint hint (shown now that the top-of-trail goal no longer holds the slot; ends at the send-home, before the banner) |
| – | – | "Worker 2 is walking home. Move to take over." (small prompt) | 101.8 | 1.4 | small prompt "Worker 2 is walking home. Move to take over.   **{Cycle}: next ant**" |
| 103.0 | 2.5 | Banner "Worker 3 of 3 sets out" over the tint hint | 103.2 | 2.5 | Banner alone |
| 103.0 | – | small prompt "Hold {Follow}: ride the trail" (two trails) | 103.2 | – | small prompt "Hold {Follow} **to ride a trail: the nearest one takes you**" |

From the title to the first leaf in reach a large hint is on screen the whole time after the banner (12.3 to 48.0 s); before, nothing was for 10.1 s (27.6 to 37.7) and again from 46.7. Nothing large is ever on screen with another large prompt. No Fatal lines; day 2 as in section 3.

Not changed:
- **The one-frame overlap** (section 3, a banner over a hint for 16 ms). Not a one-line change: the hint drawn in a frame was chosen at the end of the frame before, and a banner starts inside `DrawShiftBanner`, after the hints are drawn. The fix is to move both `DrawShiftBanner` and the `LeafHintQueue::Arbitrate` block from the end of `DrawHUD` to before the goals (two statements and a block), so it is left as it is. It shows in the log as `also: banner` for one frame.
- **The knot hint during the gust itself.** The hint is due while the warning or the gust lasts. In the short run a worker's banner paused it and it came back once the gust had started, so it read "Gust coming: ..." while the wind panel said "GUST!" (`Saved/RefShots/d-wording/walk-1.png`). In the full run it showed as the warning began, as meant. Settled (overseer, 28 Nov): "Gust coming: ..." during the warning, "Gust: step into the knot. Nothing can reach an ant in there." once the gust is on and for the rest of its 9 s. Shots `Saved/RefShots/d-wording/knot-coming.png` and `knot-gust.png` (`Saved/Logs/D-wording-knot.log`: `Leaf.GoKnot 0 100`, `Leaf.Gust 1`; "Gust coming" 12.6 to 15.6 s, "Gust" 15.6 to 21.8 s).
- The large ride prompt still shows once per save (worker 2 on day 1); worker 3's "to ride a trail: the nearest one takes you" is in the usual size.

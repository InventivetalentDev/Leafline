- [x] I'm still climbing through the air at the trunk base
  - Fixed: the walking surface now matches the visible bark (mean gap 0.12 cm around the trunk base and roots, was 52 cm; worst 7.5 cm in the small blend where roots meet the trunk). In the editor build.
- [x] "safe" text when cutting leaves transitions to weird informational text about it being dangerous in wind which just seems confusing
  - Fixed: the label under the cut arc names what it is about: "This piece: safe in a gust", "This piece: risky in a gust" or "This piece: too big for a gust" (the wind risk of the piece being cut, with your Grip upgrade). In the editor build.
- [x] pretty blurry UI text
  - Fixed: all HUD text is rasterised at its on-screen size instead of being stretched. In the editor build.
- [x] tree texture has some UV issues; weird lines and stretched textures in places
  - Fixed: new bark material without UV seams; fissures run along each branch. The root flare reads more like plates than fissures, and some fissures are thin hairlines. The look needs your verdict. In the editor build.
- [x] stuck in pause screen, none of the supposed resume buttons did anything (neither did the quit buttons)
  - Fixed: the HUD now ticks while the game is paused, so the buttons respond. In the current packaged build.
- [x] potentially allow the camera to clip through the tree so moving around e.g. branches is less jarring, but make it seem a bit more intentional by dithering the material when the camera gets close
  - Done: the camera no longer pulls in for wood; bark between the camera and the ant (and right in front of the camera) dithers away. Leaves now fade the same way (since 12 Nov evening), except right beside the ant, where the leaf you are cutting usually is. Seen working only in still screenshots, and only clearly at a test radius; how it feels in motion needs your verdict. In the package of 13 Nov 09:16. The old behaviour is the camera setting `bAvoidThickOcclusion`. Only seen in still screenshots so far; how it feels in motion needs your verdict. In the editor build.
- [x] ant starts inside the nest mesh at the start (no colission?)
  - Fixed: the nest mound is part of the walking surface, so ants start on top of the entrance and walk over the mound. In the editor build.
- [x] can't walk around around branches anymore? all of WASD just seem to walk up and down the branch; also makes it hard to navigate to even smaller branches
  - Fixed: on thin branches, clearly sideways input (A/D, or the stick well off the branch) walks the ant round the branch again; small sideways parts are still ignored so walking along a twig doesn't spiral. At the silhouette edge, turn the camera to keep going round. In the package of 12 Nov 18:28.
- [x] aiming to pick leafes is a bit difficult
  - The leaf the ant would cut now has a pulsing outline, so you can see the target before pressing cut. Picking still takes the leaf nearest the ant's mouth; tell me if it should follow the camera instead. In the package of 12 Nov 18:28.
  - Owner (13 Nov): leave it as is (nearest to the mouth).
- [x] eventually make selection outlines for leaves etc, instead of just showing an UI overlay
  - Done: outline on the targeted leaf, and since 13 Nov a fainter outline on the other leaves of its patch. (Owner, 13 Nov: the note was about leaf outlines only.)
- [x] low priority: leaf cutting animation would be nice
  - First pass: while cutting the ant saws (quick nod, slow side-to-side sweep), and a pale line on the leaf shows where the piece will tear, growing with the cut. On release the piece tears out there and swings up onto the ant's back in about half a second; the tear and the landing each have their sound. Bites now start nearest the stalk, so the piece comes out about 90 cm from the ant instead of 180. Seen in still screenshots only; reopen if it needs more. In the package of 13 Nov 09:16.
- [x] low priority: if you're already halfway back down the tree and you engage the auto-return, ideally it should just follow the scent line if you're close to it from that location, instead of walking strictly back (and going back up the tree etc.)
  - Done: a worker sent home now starts from the scent line point within 1 m that is nearest the nest (its own line or another worker's), then follows it home and skips its loops (where the line comes back within 35 cm of itself it cuts across). It only cuts across where the straight line stays on the bark, never through the air to another branch. Test: an ant that wandered on the trunk for 45 s went home along 61 m instead of retracing 105 m (both include a 40 m jump from the test's teleport), and reached the nest. That test had only one worker's line, so joining another worker's line is not yet exercised. In the package of 12 Nov 18:28.
- [x] add key/controller icons (https://thoseawesomeguys.com/prompts/)
  - Owner (13 Nov): use the Xelu pack, but no PlayStation-specific icons for now; Xbox-style buttons for every pad.
  - Done: every prompt that named a key now shows its icon (title, prompts, gust warnings, harvest, nest, pause and options), for the device you used last: light keyboard keys and mouse buttons, or Xbox-style buttons on any pad. 26 icons from the pack (27 since the G key for the bird's drop, 14 Nov; CC0, listed in `docs/sourced-assets.md`), loaded at runtime. Checked in screenshots at 1280x720 in both modes (`Leaf.PadIcons 0|1` forces one). In the package of 13 Nov 13:10.
- [x] add controller support
  - Xbox pads worked already (XInput). PS5 and PS4 pads now work through Microsoft GameInput, mapped per SDL_GameControllerDB and checked with your DualSense. Right stick looks inverted, as you asked. In the package of 12 Nov 18:28.
- [x] mouse cursor controls in the UI would be nice
  - Done: in the title, recap, end card, nest and pause screens the cursor appears as soon as you move the mouse (W/S or the stick hide it again). In the nest, hovering picks a row and clicking buys or starts; a click beside the list does nothing. The pause screen has Resume and Quit buttons. Elsewhere a click continues. The camera no longer turns with the mouse behind a menu. I checked the pause screen layout in a screenshot. A simulated hover in Play In Editor did not bring up the cursor, but that test cannot tell: there the editor console holds focus and the game viewport does not capture the mouse, so no raw mouse movement reaches the game. Owner (12 Nov evening): mouse in menus works.
- [x] got stuck on the bottom of the tree on day 4
  - Fixed: the walking surface had a thin vertical strip (up to 20 cm tall) on the outer side of every slight bend in a branch, left over from my earlier fix; the ant bounced off it. Replayed day 4's tree (seed 208038): the climb from the nest now goes straight up. In the package of 12 Nov 18:28.
- [x] leaf animation seems to play without actually moving the leaf, only the shadow moves?
  - Real cause: every leaf was built twice (a front and a back face with opposite normals, on a two-sided material). The two copies z-fought, and the sway, which moves vertices along their normals, pushed them apart in opposite directions: two leaves cutting through each other, and doubled shadows. Leaves are one face now (half the leaf geometry). Sway is a little larger than before (about 2 cm calm, 20 cm at the tip in a full gust). In the package of 12 Nov 18:28.
- [x] glow around the ant looks weird
  - Toned down: that was a rim light I added so the ant reads in video. It was near-white at strength 2 over a wide edge; now a faint warm sheen right at the silhouette (strength 0.35, tighter falloff). The ant reads dark red-brown again. If it should go entirely, it is one number in `M_Ant` (`Multiply_11`). In the package of 13 Nov 09:16.
- [x] nanite warning text visible in packaged build
  - Fixed: that was the virtual shadow map warning "[VSM] Non-Nanite Marking Job Queue overflow", which shows whenever the canopy fills the view. It only costs a little speed; the on-screen text is now off (`r.Shadow.Virtual.AllowScreenOverflowMessages=0` in `DefaultEngine.ini`).
- [x] make it a bit clearer that an ant is returning to the nest
  - Done: after Q the camera stays with the worker for 1.4 s as it turns for home, with "Worker 1 heads home with its piece" on screen, then the next worker comes out. At the nest the ant now walks into the entrance and sinks out of sight while its piece drops in. In the package of 13 Nov 09:16.
- [x] walking around branches still doesn't seem to work quite right sometimes, still occasionally get stuck at the tangent point
  - Found with a new test (`Leaf.Orbit`: hold "right" on a limb of a chosen radius and log the way round). On a limb of about 140 cm the ant circled until the far side, then turned back along the limb to the trunk: the A/D steering wheel was only half on at that radius (full up to 90 cm, gone by 2 m), so half the input was camera-relative and pointed into the wood. The wheel now applies fully up to 2 m radius and fades out by 3.2 m; only the trunk (over 5 m radius where you play) stays camera-relative. Same limb now: 2.6 laps in 12 s, three runs out of three; thin boughs unchanged (9 laps on 40 cm, 4 on 90 cm); the trunk still walks at full speed. (`WheelFullRadius`, `WheelFadeRadius` in `Leaf.Tune move`.) In the package of 13 Nov 12:52.
  - Likely cause: the steering wheel (A/D round the branch) only applied on branches under about 70 cm radius. On mid-size limbs camera-relative "right" still decided, and at the silhouette it points into the wood, so the ant stalled at the tangent point. The wheel now applies fully up to 90 cm radius and fades out by 2 m, so only the trunk stays camera-relative (`WheelFullRadius`, `WheelFadeRadius` in `Leaf.Tune move`). Not yet tested on a limb by hand; please tell me where it still sticks. In the package of 13 Nov 09:16.
- [x] background tree leaves are way too big
  - Fixed: the distant crowns had leaves half to three quarters of their clump size (8 to 20 m). Now about a quarter (a few metres), almost four times as many, drawn with fewer segments so the triangle count stays about the same. In the package of 13 Nov 09:16.
- [x] gripping needs more of a visual indicator, like a new gripping pose on the model or some indicator color or something
  - Done: while gripping the ant presses flat to the bark (lower, wider, flatter) and trembles with the wind. In the package of 13 Nov 09:16.
- [ ] when plugging in a ps5 controller, sounds seems to cut off (getting routed to the controller speaker maybe?)
  - Probably yes: the DualSense is also an audio device, Windows often makes a newly plugged one the default, and the engine follows default-device changes. It now stays on the device it started with (`au.DisableDeviceSwap=1`). I could not test this without the pad; please check in the next package (plug the pad in while the game runs).
- [x] scent lines should maybe fade after a while? or at least be more faint for older ones so it doesn't get confusing
  - Done: each earlier worker's line is a step thinner and fainter (down to about half width and a third of the opacity); the newest line reads first. `M_Trail` now multiplies its opacity by the vertex alpha the lines carry.
  - Replaced on 13 Nov by the line brief: brightness now shows each line's patch (bright = full, faint = nearly stripped or no line yet), not age. In the package of 13 Nov 09:16.
- [x] wind could maybe wiggle the leaf you're carrying a bit more to make wind more obvious
  - Done: the carried piece shakes with the wind the ant feels on its spot (gust strength times exposure): barely in shelter, hard on an exposed face in a gust. In the package of 13 Nov 09:16.
- [x] can probably move the leaves start down to the lower branches
  - Done: on day 1 every bough and twig is leafy, so leaves start on the lowest limbs (about 26 m). Later days raise it 7 m a day (was 15: day 4 now starts at 41 m instead of 85). The first goal text says the real height. In the package of 13 Nov 09:16.
- [x] overall, try to move as much of what's currently UI text (like "gust, you're sheltered here") to have an in-world visual indicator (can still keep the UI text as well, but needs some proper in-world feedback imo)
  - Started: the carried piece shakes and the ant leans away from the wind and shivers in proportion to how exposed its spot is, so a sheltered spot is visibly calm; gripping has its own pose; at the nest the ant visibly goes in. More to do (for example the gust warning itself). In the package of 13 Nov 09:16.
  - Done 14 Nov (`cues`, `Leaf.Cues`): a dust wall blows in a couple of seconds ahead of each gust, the ant's own spot shows how exposed it is, gripping has its own cue, and leaves and grass sway harder in gusts. The HUD text stays alongside. In the packages from 13:30.
- [x] when the sprint expires, keep it expired until the next explicit press of the sprint button
  - Fixed: after the bar runs dry, sprint stays off (bar red) until you let go of the button and press it again. In the package of 13 Nov 09:16.
- [x] the see-through stem "hole" is often offset from where the ant would be
  - Fixed: the cutaway was aimed at the camera's look-at point, which sits above the ant and trails it on a spring. It now aims at the ant's body. In the package of 13 Nov 09:16.
- [x] the "ride the trail" option is way faster than walking yourself
  - Done: walking on another worker's scent trail is now 1.7 times as fast (your own trail under your feet does not count); it eases in and out. Riding with F is still there for now; say if it should go. In the package of 13 Nov 09:16.
- [x] the walking animation is basically invisible from behind, just looks static
  - Likely cause: the legs cycled once per 14 cm walked, which is 14 cycles a second at a walk and 28 sprinting: 2 to 4 frames per cycle at 60 fps, so the motion aliased and read as still. Now one cycle per 36 cm, at most 7 a second. The body also sways with the stride (rocks 4 degrees, wags 3, bobs half a centimetre), which reads from behind where the body hides the legs. The legs also step higher (lift 1.2 to 2.2 cm, swing 2.2 to 2.8 cm in `M_Ant`). Seen only in still screenshots; tune with `Leaf.Tune move GaitRollDeg / GaitWagDeg / GaitBobCm / GaitStrideCm` (all sway zero gives the old rigid body). In the package of 13 Nov 12:52.
- [x] the wind risk is really hard to judge from just the UI, maybe some kind of overlay vision while holding Tab that colors in green-red how exposed an area is?
  - Done: hold Tab (or LB) and the bark within 7 m of the ant is covered in coloured dots, green sheltered, amber partly exposed, red exposed. Each dot uses the same exposure test and bands as "Here: ..." under the wind gauge, so the two never disagree; it fills outward from the ant in about a second and follows the wind as it shifts. A tap of Tab still switches workers (on release); the legend shows under the wind gauge while the map is up. Leaves get no dots (ants walk on bark). The dots are soft and unlit in a vivid version of the HUD's three colours (`M_Exposure`). `Leaf.Exposure` shows it without the key. In the package of 13 Nov 12:52.
- [x] potentially get rid of the whole "new day new tree" thing and make gathering more tricky as time goes on that way; needing to go further up the tree each day
  - Done (brief `docs/briefs/one-tree.md`): the colony keeps one tree; cut leaves stay cut, across quitting too, and never grow back. The low boughs are sparse and run out in a few days, so you climb into more wind. The colony moves to a new, taller tree at the second and third milestones. Off switch: `Leaf.OneTree 0`. In the package of 13 Nov 11:28.
- [x] fast-forward for "worker x heads home" might be nice too
  - Done: when the last scout heads home and there are no recruit trips (day 1, recruits off, or stripped patches), its walk home now plays at the harvest's speed (×5) with the camera still on it, "Fast-forward: the last workers head home", and Space / A skips it. Before, you watched it walk the whole way at normal speed. Off switch: `Leaf.Tune day bFastForwardHome False`. In the package of 13 Nov 12:52.
- [x] polish: give the scent lines a visual overhaul so it's more like "3d smoke", and only faintly visible far away
  - First pass: new material `M_TrailSmoke` (the old `M_Trail` is kept). The flat ribbon is a soft haze broken up by slowly rising noise, and a second, upright ribbon 6 cm tall stands along the trail and fades upward. Beyond 5 m it fades, to a fifth of its strength by 30 m. Brightness still shows the line's patch. Compared side by side with the old ribbon (`Leaf.Smoke 0`), it reads as a soft bluish haze with a faint glow above the line instead of a crisp painted stripe; it is not yet a clear wall of smoke from the side. (The first version's upright ribbon was too faint to see at all; its strength was raised 2.5 times in the package of 13 Nov 13:33.) If it should read more like smoke, the next step is a wider, taller and slowly drifting haze. `Leaf.Smoke 0` brings back the old flat ribbon to compare. In the package of 13 Nov 12:52.
- [x] low-ish priority: tweak the camera clamp on the main trunk or let the camera get closer to the ant as you look "up" to tree and see the branches; currently impossible to look up to properly see where the branch is and how many leaves there are (or just undo the earlier clamp that prevented the camera going in the main trunk as a cheap alternative)
  - Done in steps (13 Nov evening): the camera keeps 30 cm from thick wood (was 60), the pitch range is -65 to 80 (was -80 to 60), and a look-up assist exists behind `Leaf.Tune cam bLookUpAssist True` (off until you try it). In the package of 13 Nov 22:28.
- [x] polish: smooth transitions/blending of branch intersections
  - Done: fillets where limbs, boughs and roots leave their parent, in the walking surface and on the mesh (`Leaf.Fillets 0` turns them off). Still open: a bark pattern line where the crease was, and the trunk-to-ground fillet (built, off: a lip where a root meets the trunk at the ground). In the package of 13 Nov 22:28.
  - Since 15 Nov the bark pattern line is gone by default: `M_TreeBark3` cross-fades the two barks across the crease (`Leaf.Bark 2`). The trunk-to-ground fillet stays off.
- [x] ant's head is floating
  - Fixed: the head was detached, a 1.5 cm air gap above the thorax; the generated ant now has a neck (SM_Ant2). The whole ant also hovered 1.5 cm above the bark; it is now drawn 1.2 cm lower. In the package of 13 Nov 22:28.
- [x] potentially make the cutaway only semi-transparent so you don't get the look of a floating ant when the wood is hidden
  - Done: where the cutaway opens, 35% of the bark stays as a fine dither (`CutawayFloor` in MPC_View). The cutaway itself now opens only when wood really hides the ant. In the package of 13 Nov 22:28.
- [x] all sounds play at once and over each other when fast-forwarding at the end (all playing at once might be fine, just need to decrease volume I think, and maybe play the end jingle separately still)
  - Fixed: during the fast-forward, effects play at about a third of their volume and each sound starts at most twice per quarter second; the end jingle plays afterwards at full volume. In the package of 13 Nov 22:28.

- [x] controls not intuitive: sometimes walks where I'm looking, sometimes in circles; input style switches on smaller branches; W flipped after circling a branch without moving the camera (13 Nov, with screenshots)
  - Cause, from the code: on all wood under 2 m (since this morning; under 90 cm before) A/D meant "go round the branch" whatever the branch looked like on screen, W's end was picked at press from the camera and fell back to the ant's facing when the camera looked along the branch (the flip), and the meaning changed at the trunk-limb junction.
  - Now, as agreed: the stick is a screen direction everywhere (up/away, right), read from the camera when you start pushing and kept while you hold it, carried along the bark, so the camera is free meanwhile; a pause of 0.15 s or a sudden stick change reads the camera again. On thin twigs (under 25 cm, fading by 60 cm) it snaps to along or around. Tests: D with the camera along a branch still circles (10 cm 5.5 laps in 6 s, 20 cm 5.9, 40 cm 4.1, 90 cm 2.0); with the branch across the screen D walks along it; a 40 s walk with the camera wandering went straight up the trunk. Old controls: `Leaf.Tune move ControlStyle 1`; free diagonals on twigs: `Leaf.Tune move bSnapOnBranches False`.
  - Input view: F3 (or `Leaf.InputViz`) shows where W/A/S/D would go, the actual movement and the rule in charge; the log records junction crossings and moments the ant goes against the stick. F3 stays in the submission build (owner, 15 Nov: obscure enough that players won't stumble on it, and useful for testing). In the package of 13 Nov 14:40.
  - Follow-ups the same afternoon (owner): diagonals did not work on branches (the twig snap): snap now off by default (`bSnapOnBranches`). On the side of a branch running away from the camera, W went over the top (screen-up on that patch of bark): on branches the stick is now read against how the whole branch lies on screen, with perspective, so W walks along a branch that runs up or away on screen and A/D along one that runs across it, wherever the ant is round it. Going round is limited to one lap a second (`MaxLapsPerSecond`), walking along is not. The input view draws its paths with depth, so a path that goes over an edge disappears there. In the package of 13 Nov 15:37.
  - Owner (13 Nov, after the 15:37 package): "that feels pretty good now".
- [x] new wind gust graphics look more like a snowstorm than wind
  - Done (cues agent): 60 specks in view instead of 280, small and warm (ochre pollen, tan dust, olive-brown leaf bits), each a short streak along its motion; long thin curved wind lines carry the gust; the dust wall fainter; calm shows nothing. In main since 14 Nov 15:40.
- [x] polish: add a simple controls overview to the pause menu
  - Done: Controls page in the pause menu (Resume, Controls, Options, Credits, Quit), icons for the last device used. In the package of 14 Nov 14:14.
  - Sent to the ui agent (14 Nov 14:00): a Controls page in the pause menu with the prompt icons, next to the new Credits page. For the 17:00 package.
- [x] small branches should have fillets too
  - Done: twigs from 3 cm base radius get fillets and skirts too; ants walk on them (fillets are walked again since fil-walk's fix); twenty unattended days: no rescues, the same haul; trees grow about 0.3 s slower. In main since 14 Nov 15:40.
  - Sent to lk-fillet (14 Nov 14:35): fillet zones and skirts on twigs too, within a triangle and build-time budget; looks only, like the rest since the lift. For the 17:00 package.
- [x] polish: make scent lines different colors per run so they're easier to tell apart
  - Done: line 1 cyan, 2 magenta-pink, 3 violet, 4 blue, 5 ice white, repeating; ribbon and HUD rows alike; a shared stretch shows the brightest line's colour. In main since 14 Nov 15:47.
  - Sent to bd-core (14 Nov 14:35): each line its own colour from a fixed palette (cyan first; no green, amber or red, which mean exposure), trail ribbon and HUD row alike. For the 17:00 package.
- [x] there's not much incentive to go further up the tree than like the 2 lowest layers of branches; look into that later
  - Noted for after the freeze (design: richer or bigger leaves higher up, the end card or milestones asking for height, wind risk as the price). Not started.
  - 14 Nov night (bd-core): measured why. On today's curve leaf value rises only ×1.0 to about ×1.3 over the first layers, so climbing loses per piece and per minute; AutoPlay only climbs as low leaves run out. New option `RichnessHeightScale` (in main, 0 = today): at 40 m one layer up is worth +23% per piece, two layers +46%. Alone it shortens the game (end card after day 12); with milestones 25 / 240 / 390 the days match today's (moves on days 13 and 17, end card after 16). Try in the package: `Leaf.Tune day RichnessHeightScale 40`, `Leaf.Milestones 25 240 390`, then `Leaf.ReloadColony`. Your call for the default.
  - Done 15 Nov (owner's choice): the climb curve is on by default (`RichnessHeightScale` 40), with one-tree milestones 25 / 190 / 335; the leaf read-out's value words follow it (`docs/economy.md`, variant B).
- [x] scent lines should be most visible in a short radius around the player so they don't clutter the screen; fade out with distance.
  - Done (bb587e0, in the c5d301b candidate): both trail materials are full strength within 5 m of your ant and fade to a faint trace by 18 m (`Leaf.Tune cam TrailFadeNear`/`TrailFadeFar`/`TrailFadeFloor`). The harvest views, the recap and `Leaf.Shot` camera moves show whole routes. Checked in real runs at 18:49: no hard edge, and the far trail keeps about a quarter of its strength.
- [x] UI polish: replace a bunch of text with icons and animations (e.g. bird status, wind, ant status)
  - Sent to the ui agent (14 Nov 16:15): icons for the wind group (direction arrow that pulses and shakes with gusts, exposure icon), the bird line (silhouette, diving and flashing in a dive) and the ant status (carrying, gripping), drawn procedurally or made by our own script; short words stay where needed; behind `Leaf.HudIcons`. For the 20:00 candidate.
  - Done: in the packages from 15:47 (`Leaf.HudIcons 0` gives the text-only HUD back).
- [x] bird is barely noticable, mostly affects recruits (maybe just keep it like this, doesn't really add much to the gameplay atm)
  - Bird agent is bringing its circle in (20-25 m instead of 30-40, about twice as large on screen) and checking its shadow. The decision (keep, make it about the player's ant, or ship it off) is yours at 20:00.
  - Since then: the circle is closer, the shadow shows on sunlit windward days, and the bird now prefers your laden ant over recruits when you're exposed (`Leaf.Tune bird PlayerPreference`, 1). Still your call at 20:00.
  - 14 Nov night: the night code review's two bird issues are fixed (bait dropped mid-dive no longer makes the bird jump; a drop in the last second leaves it on its pass and the piece stays as bait; no camera nudge after sending the targeted scout home). Go or no-go still open.
  - Decided 15 Nov: the bird and its bait ship, on by default (owner: "keep em on, haven't noticed the bird too much so it at least shouldn't be a bad thing to have"). With recruits from day 1 the bird first comes on day 2, with one gentle swoop and the hint.
- [x] the "Colony ..." number at the top could use an icon; it confused me from the start (I assumed it was leaves in storage)
  - It is the colony's total hauled ever (what the milestones count); the spendable leaf only shows at the nest. Sent to the ui agent (14 Nov 17:05): a leaf-pile icon, the word "hauled", today's +N, and progress toward the next milestone. Behind `Leaf.HudIcons`. For the 20:00 candidate.
  - Done: an icon with "hauled in all" and a bar to the next milestone, in the 18:25 candidate.
- [x] the 1/2/3 out/ready could use icons too
  - Sent to the ui agent with the note above: an ant icon per worker showing its state (out, carrying home, home, ready, blown off), numbers kept.
  - Done: in the 18:25 candidate.


## iCeeker's playtest (received 15 Nov, 19:50)

Their notes, triaged on ship day. Tonight = quick fixes for the submission build (bd-core, branch `fbfix`); v2 = the Game Off version.

- [x] Tonight: the gust prompt shows even without a piece ("no reason to grip"). Fixed: the grip and sheltered prompts show only while carrying or cutting a piece (an ant without a piece can't be blown off with the shipped tuning).
- [x] Tonight: one ant was blown off, but the end of the day said all got home. Fixed: "The day is over. Everyone is home: N workers were blown off and walked back empty-handed".
- [x] Tonight: "upgrade costs contain decimals" (the nest showed "Leaf to spend: 7.6" beside whole-number costs). Fixed: leaf to spend is shown and spent as a whole number.
- [x] Tonight: "the worker upgrade doesn't provide more workers?" Fixed: the Brood row shows "2 -> 3 recruits".
- [x] Tonight: camera look speed too slow by default. Fixed: mouse 0.35 (was 0.25), right stick 220 deg/s (was 160); a saved setting still wins.
- [x] Tonight: routes from the previous day show up the next day. Intended (design.md): yesterday's trails stay one more day, faint and ridable; no change.
- [x] v2: the ant needs an idle animation.
- [x] v2: wind should affect the ant even without a leaf.
- [ ] v2: no point going past the first layer of branches; make the upper tree relevant (the climb curve of 15 Nov helps; not judged by them yet).
- [ ] v2: on branches the ant gets forced along ways the player doesn't want; controls feel terrible at trunk-to-branch transitions.
  - P8 (28 Nov, `docs/reviews/junction-controls.md`): junction steer `Leaf.Tune move bJunctionSteer True` (off until the owner plays it) cuts wrong-way time at junctions by about 37 %. Known, not fixed for the jam: with the camera very low behind the ant (a few degrees above or below the bark, or looking through wood), a fresh press along a limb can walk the wrong way; the fault is where the camera is, not how the stick is read (a stick-side trial failed), so the fix is the camera after the jam. If the owner says "it walked the wrong way", check against these: `Leaf.JunctionTest 60 above 2 place` (hold S), `Leaf.JunctionTest 60 off 1 place`, `Leaf.JunctionTest 30 above 2 place`; F3 shows the input view, which now says when it uses the old rule.
- [x] v2: exploring is punished: recruits follow the whole wandering path instead of a short route.
- [ ] v2: the treetop looks weird; tree shadows make no sense.
- [x] v2: the way up gets boring by the third time.
- [x] v2: unclear whether wind direction matters, and how to avoid the bird; the bird feels strong but can't be fought.
- [x] v2: cutting feels unchallenging and the cut upgrade pointless.
- [ ] v2: more interaction layers: hide in holes or behind smaller parts during gusts, a nightfall time limit, new opponents each day.

## notes for v2
- [x] "drop your piece to distract the bird" can't happen in practice if you're always sending your ant to go back on its own; could force walking back to the main trunk before the auto option is available
- [x] could make the bird target yesterday's (or previous trips') branches as an incentive to climb higher up
- [x] vignette to warn about wind and bird
- [x] revisit original upgrade ideas (rocket launcher, etc.)

## To revisit: thin-branch controls (2026-11-12)

Superseded on 13 Nov by the screen-direction controls above (the steering wheel stays as `Leaf.Tune move ControlStyle 1`).

Controls are camera-relative, but on thin branches two rules override them: input is snapped to "along the branch" unless it is clearly sideways (more than about 27 degrees off the branch on screen), and clearly sideways input walks the ant round the branch, with the circling direction locked while the stick holds still. Both can make "right" move the ant up on screen. Options:

- [x] Steering-wheel A/D on thin branches: W/S always along the branch (away from / toward the camera), A/D always clockwise / anticlockwise round it as seen from the camera. Consistent, less literal.
  - Chosen (the planning session's pick) and built, on by default. Which end W heads for is fixed when you start pressing and kept until you let go, so the camera's roll cannot flip it mid-move. Small parts of the other axis are dropped, so W alone never spirals. Test on a 6 cm twig: D alone circles at about a lap a second without drifting along; W walks to the tip and rests; S walks straight back to the bough (the old rules wobbled on the same walk back). `Leaf.Tune move bSteeringWheel False` brings back the old rules for comparison. In the package of 13 Nov 09:16.
- [ ] (Not chosen; the steering wheel was picked.) Softer snapping: blend along and around instead of the 27-degree threshold, so diagonal input moves diagonally on the surface. Closer to pure screen-relative, but a slight aim off the branch spirals.
- [ ] (Not chosen.) Keep the current rules and tune the specific spots that feel wrong (needs examples: twig or thicker branch, where the camera was).
- Also contributing: the camera slowly rolls to follow the surface on mid-size and big branches, so screen directions drift while walking.
- [x] nest haze strength: fine (owner, 12 Nov evening: "didn't really notice it")
- [x] camera inside the trunk: fine for now, but worth looking into; idea: keep the camera out of the main trunk, still dither the wood between camera and ant
  - Done your way: where the camera would sit inside wood thicker than 120 cm radius (trunk, roots, big limbs), it slides out onto the bark (12 cm above it), still looking at the ant. Thinner branches it still passes through, and wood between the camera and the ant still dithers away. Looking up the trunk now shows the ant on the bark with the trunk rising behind it, instead of floating in the air. Camera settings `ThickWoodRadius` (0 turns it off) and `WoodClearance`. In the package of 13 Nov 09:16.



## v2 feedback
- [x] there's no UI to indicate Tab = shift ants
- [x] the cut size risk indicator is a bit useless if it only tells you a piece is too big after you've already cut that much
- [x] Tab on the end screen should probably switch ants instead of looking at trails only
- [x] had one instance where the cutting click got stuck and forced me into a full-size piece
  - [x] overall the cutting seems less responsive; i need to retry clicking way more often than before for it to register
- [x] "Flies on Trail 1" isn't very helpful - how do I know which trail is 1?
- [x] guard ant on the leaf floats in mid-air
- [ ] flies sound is too loud
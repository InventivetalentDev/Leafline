# U1: the nest found in the world (material steps for main)

From U1's nest pass (28 Nov; owner: the nest is "kinda hard to find sometimes" on the way down). The C++ side is on branch `t3/rename-bough-branch`: `FDayTuning::bNestFindable` (on) and `NestTrailKeep` (1000 cm), published to `MPC_View` by `AAntCamera::PublishView` only once the collection has the parameters below. Until main applies these steps nothing changes on screen. Switch: `Leaf.Tune day bNestFindable False` sets both values to 0, which is the old look exactly.

## What the shots showed

`Tools/u1_nest_shots.sh base`: the follow camera looking down the trunk at 20, 10 and 5 m, at 0/90/180/270 degrees round from the windward side, on the three trees (36 shots, `Saved/RefShots/u1nest/base-*.png`, sheets `sheet-base-t1..3.png`).

- The nest is in view in 2 of 36: tree 1 at 5 m on the 180 side, and tree 3 at 20 m on the 180 side. From the other sides the trunk and its root flare hide the ground round the entrance: nothing says which way round to go.
- Where it shows, the mound is a pale disc close in tone to the bare clearing, and the entrance is a dark dot of about 11 cm (a few pixels at 5 m).
- The trail into the nest is the thin, faint end of the ribbon: the distance fade from the ant (`TrailFadeNear` 5 m, `TrailFadeFar` 18 m, floor 0.12) dims it most exactly where it would show the way in.

## Step 1: three parameters in MPC_View

Add to `/Game/Leafline/Materials/MPC_View`: scalar `NestTrailKeep` default **0**, scalar `NestContrast` default **0**, vector `NestPos` default (0, 0, 0, 0). The defaults are the old look, so the editor and any build without the C++ show the game as before. (`Tools/materials/mpc_view_params_mcp.py` adds scalars this way; the vector goes into `VectorParameters` the same way.)

## Step 2: M_Trail and M_TrailSmoke, the "TrailNearAnt" Custom node

Give the node two more inputs, `Nest` (CollectionParameter `NestPos`) and `Keep` (CollectionParameter `NestTrailKeep`), and replace its Code with:

```hlsl
// Scent trails fade with distance from the controlled ant (MPC_View, set by AAntCamera::PublishView): full within
// Near, Floor x the old opacity by Far (cm). Views away from the ant publish Near and Far beyond the whole tree.
// U1: within Keep of the nest (NestTrailKeep, 0 = off) every trail keeps full strength, easing out over the last 20 %,
// so the trails converge on the entrance at full strength from anywhere.
float d = distance(WP.xyz, Ant.xyz);
float fade = lerp(1.0, Floor, smoothstep(Near, max(Far, Near + 1.0), d));
float nearNest = Keep > 1.0 ? 1.0 - smoothstep(0.8 * Keep, Keep, distance(WP.xyz, Nest.xyz)) : 0.0;
return max(fade, nearNest);
```

`Tools/materials/trail_fade_mcp.py` built this node; it can be re-run with the new CODE and the two inputs added (it leaves a material that already has the node alone, so either patch the node's `Code` and `Inputs` in place, or build the two materials under new names as CLAUDE.md asks for changed graphs).

## Step 3: M_NestSoil, the "NestSoil" Custom node

Add an input `Contrast` (CollectionParameter `NestContrast`) and paste the new Code from `Tools/materials/nest_soil.hlsl` (the source of truth). With Contrast 0 it is the old node to the bit; with 1: the mound 15 % darker, its spoil rim up to 1.75x lighter (was 1.25x), the black throat from about 14 cm (was 11) and the damp ring darker.

## Then

Main runs `Tools/u1_nest_shots.sh after` and `EXTRA="Leaf.Tune day bNestFindable False" Tools/u1_nest_shots.sh afteroff` on one build, and compares them with `base`. The look is the owner's call by playing.

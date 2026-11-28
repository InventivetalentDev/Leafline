# Leaf material 2 (L1, 28 Nov)

For the main session, who builds it. Math only, no textures.

## Why

Seen from above (the climb reward sends players to the top), the leaves read as flat lime cards: one colour on both faces, one normal per leaf. Codex, against `Art/Concept/Codex/2026-11-12/initial/01-tree-ascent.png`: "Image 1 gets depth from overlapping olive leaves with warm edges where light passes through… use darker greens on the upper faces with restrained backlight transmission." L5's "leaf tone variation across the crown" is folded in.

## What changes, and what does not

`M_Leaf2` is a **duplicate of `M_Leaf`**: blade mask, side veins, bites, richness paleness (vertex A), spent brown (vertex R), backlight (subsurface colour), wind sway (World Position Offset) and the cutaway (`MPC_View`) stay as they are. One Custom node, `Leaf2`, is added. It takes M_Leaf's finished base colour and returns:
- **Upper face** (the front face, on the leaf normal's side, which leans upward by construction in `FLeafSet::Build`): value × 0.80 and saturation × 1.25. The **underside** keeps M_Leaf's colour. The backlight (subsurface colour) is not touched, so leaves seen against the sky from the nest must not get darker.
- **Tone per leaf**:
  - Hue between a cooler (×0.92, 1.00, 1.10) and a warmer (×1.06, 1.03, 0.80) green, weight 0.55, plus value ±7%.
  - Driven by vertex G (leaf index % 97 / 97, already there) and a slow drift over world position, so whole boughs lean warm or cool.
  - Scaled by (1 − 0.6 × richness), so rich leaves vary less and their paleness still reads. Scaled by vertex R, so spent leaves keep their brown.
- **Midrib**: a thin pale line on the upper face (1.4× + 0.015, weight 0.35), narrowing to the tip. **Set `MIDRIB_LIGHT` to 0 if M_Leaf already draws a midrib** (check its vein maths first).
- **Crease** in the normal: each half tilts 0.35 (about 19°) about the midrib, easing in over 0.07 of the width, plus a 0.12 lengthwise arch. Lit from the side, a leaf seen from above then shows two planes, not one card. Two-sided materials mirror it on the underside.
- **Stalk**: colour × 0.72 at the stalk end, easing to 1 at 22% of the length.

Every constant is at the top of `Tools/materials/leaf2_shade.hlsl`.

## Data it needs (already on the leaf mesh; no C++ change for data)

Leaf chunks, grove crowns and the carried piece all carry the following (`FLeafSet::BuildChunkMesh`, `AAntPawn::BuildFragmentMesh`):

| Data | Content | Used for |
|---|---|---|
| UV0.x | 0 stalk … 1 tip | stalk darkening, midrib taper, arch |
| UV0.y | 0 … 1 across, 0.5 midrib | crease, midrib |
| Vertex colour R | 1 live, 0 spent | keep brown leaves brown |
| Vertex colour G | per-leaf value | tone |
| Vertex colour A | richness 0 … 1 | less variation on rich leaves |
| Tangent X | along the leaf (`FProcMeshTangent(L.Dir)`) | tangent-space normal |
| Normal | the leaf normal | tangent-space normal |

Tangent-space Y points toward decreasing V; `CREASE_SIGN` only decides valley or ridge, and both read as two planes.

## Nodes (`Tools/materials/build_leaf2_mcp.py` does all of this over unreal-mcp)

1. **Duplicate** `/Game/Leafline/Materials/M_Leaf` to `/Game/Leafline/Materials/M_Leaf2` (`AssetTools.duplicate`). M_Leaf itself is untouched.
2. **Find the node wired to Base Color** in M_Leaf2. `docs/plan.md` says the spent-brown blend `LinearInterpolate_3` is the last step (`OneMinus_2` on `VertexColor_0.R` → Alpha, base colour toward 0.20, 0.115, 0.04). Confirm in the editor and set `BASE` in the script if it is another node. If anything is wired to **Normal** in M_Leaf, stop and tell the L1 agent (the spec assumes it is empty).
3. **Add the source nodes** (fresh nodes; the old ones are left alone):
   - `TextureCoordinate` (CoordinateIndex 0) → `ComponentMask` (R, G) → Leaf2.**UV**
   - `VertexColor`: its RGB output → Leaf2.**VC**, its **A** output → Leaf2.**VA**
   - `WorldPosition` (Absolute World Position) → Leaf2.**WP**
   - `TwoSidedSign` → Leaf2.**TS**
   - `BASE` (step 2) output → Leaf2.**Base** (its other links stay)
4. **Add the Custom node**: Description `Leaf2`; Code = `Tools/materials/leaf2_shade.hlsl`; Output Type `CMOT_Float3`; Inputs in this order: `Base`, `UV`, `VC`, `VA`, `WP`, `TS`; Additional Outputs: `NormalTS` (`CMOT_Float3`).
5. **Outputs**: Leaf2 (main output) → **Base Color**; Leaf2.**NormalTS** → **Normal**. Leave Tangent Space Normal on (the default). Nothing else changes: Opacity Mask, Subsurface Colour, World Position Offset, Roughness and shading model stay as duplicated.
6. Recompile and save (`save_assets` with an empty list).

After editing constants: `MODE = 'code'` replaces the node's Code in place. Never delete and recreate `M_Leaf2` in the same editor session.

## Switch (in code, already on the branch)

- **Switch**: `Leaf.Tune look bLeafMaterial2 True|False` (`FLookTuning::bLeafMaterial2`, default False).
- **What it switches**: `ATreeActor::SetLeafMaterial2` loads `/Game/Leafline/Materials/M_Leaf2` by path the first time and swaps it onto every leaf chunk and the grove crowns. Pieces cut from then on use it too (`ATreeActor::GetLeafMaterialInUse`).
- **Asset missing**: the log says `Leaf material 2: … not found; the leaves keep M_Leaf`, and nothing changes.

## Shots once it is built (the L1 agent)

With `Tools/l1_shots.sh` and a small plan, M_Leaf against M_Leaf2, same camera and sun:
- looking down from a branch at noon;
- the top with `Leaf.CrownTop 1`;
- the view up from the nest (backlit leaves must not get darker);
- a rich leaf beside a plain one.

Codex compares them with the target image; the owner judges.

## What to watch

- **Rich leaves vs tone.** Rich leaves are lerped toward pale young green (0.32, 0.56, 0.11) by A × 0.9 inside M_Leaf. The tone variation is smaller on them, but if the darker upper face eats the difference, lower `UPPER_DARK` on rich leaves (multiply by `lerp(1, 1.1, rich)`) before raising anything else.
- **Grove crowns.** They use the same material: the crease is low frequency, so it should not shimmer at distance. Check in the far shots.

## Round 2 (28 Nov night, after the first shots)

Shots with M_Leaf2 off and on, same camera: `Saved/RefShots/l1leaf2-*` (plan `Tools/l1_plans/leaf2_shots.txt`).
- **Measured on leaf pixels:**
  - Seen from above (`branchdown`), lightness 0.565 → 0.496, saturation 0.447 → 0.542, hue 86° → 85°.
  - From the nest, unchanged (0.753 → 0.753 at noon, 0.449 → 0.451 in the evening), so backlit leaves did not get darker.
- **No double midrib.** M_Leaf already draws a pale midrib, and Leaf2's line only brightened it.
- **Codex (`l1leaf2-codex-review.md`):** it moves toward the target, but the extra saturation pushes the yellow-green toward lime where the target runs from dark olive to warm yellow-green.

Constants changed in `leaf2_shade.hlsl` (main reruns `build_leaf2_mcp.py` with `MODE = 'code'`):

| Constant | Was | Now |
|---|---|---|
| `UPPER_DARK` | 0.80 | 0.74 |
| `UPPER_SAT` | 1.25 | 1.10 |
| `UPPER_HUE` | (none) | −10° (new: a rotation about the grey axis, toward yellow-olive) |
| `TONE_VAL` | 0.14 | 0.24 (±12%; the warmer leaves are now the darker ones) |
| `MIDRIB_LIGHT` | 0.35 | 0 |
| `CREASE` | 0.35 | 0.44 |
| `CREASE_SOFT` | 0.07 | 0.17 |

## Round 3 (28 Nov night)

Shots: `Saved/RefShots/l1leaf2b-sheet.jpg` (off, round 1, round 2 side by side, with measured leaf lightness and saturation).
- **Round 2 against off:**
  - Looking down: lightness 0.565 → 0.494, saturation 0.392 → 0.425 (round 1 pushed saturation to 0.54).
  - Top: 0.647 → 0.568.
  - Nest at noon: 0.753 → 0.752. Nest in the evening: 0.449 → 0.439.
- **Codex (`l1leaf2b-codex-review.md`):** the closest of the three to the target; worth making the default once the backlit loss and the rich cue are fixed.
- **Changes in `leaf2_shade.hlsl`:**
  - `STALK_DARK_BACK` 0.95 (new): the underside's stalk darkening is milder; it was the 0.72 of the upper face.
  - `RICH_PALE` 0.15 and `RICH_COLOR` (0.40, 0.60, 0.16) (new): rich leaves' upper face blends toward a pale young green.

## Round 4 (28 Nov night)

Shots: `Saved/RefShots/l1leaf2c-sheet.jpg`. Leaf pixels, lightness off → on:
- Looking down: 0.589 → 0.545. Top: 0.648 → 0.591.
- Nest at noon: 0.746 → 0.745. Nest in the evening: 0.451 → 0.443 (round 2: 0.449 → 0.439).
- **Ring-branch tips at the top** (×3.0 leaves with the leader's ×1.8 behind): 0.497 → 0.472 and 0.531 → 0.517. Mostly undersides against the sky.

Codex (`l1leaf2c-codex-review.md`): "Not yet." The evening backlit loss of 0.008 remains, and the ×3.0 leaves do not consistently read paler than the ×1.8 ones.

Changes in `leaf2_shade.hlsl`:
- **`CREASE_BACK` 0.3 (new):** the underside keeps 30% of the crease and arch. A tilted normal underneath is the remaining cause of the backlit loss; round 3's milder stalk darkening there recovered only 0.002.
- **`RICH_PALE` 0.15 → 0.30.**

## Round 5, the last (28 Nov night): backlight gain

Shots: `Saved/RefShots/l1leaf2d-sheet.jpg`. Leaf pixels, lightness off → on:
- Looking down: 0.611 → 0.578. Top: 0.648 → 0.601.
- **Ring-branch tips, looking down at the upper faces:** 0.585 → 0.553 and 0.580 → 0.552.
- Nest at noon: 0.746 → 0.745. **Nest in the evening: 0.449 → 0.444**, short of the 1% bar (0.447). The loss shrank over the rounds: 0.010, 0.008, 0.005.

Codex (`l1leaf2d-codex-review.md`): the rich paleness now reads ("the richest upper faces read as a softer, younger yellow-green against the surrounding x1.8 leaves", subtle, clearest on broad blades). It would make round 4 the default once the backlit views recover.

**Node change, the only one** (`Tools/materials/build_leaf2_sss_mcp.py`, `MODE = 'build'`, run once on M_Leaf2):
1. **Check the source.** Confirm what feeds M_Leaf2's **Subsurface Color**. `docs/plan.md` implies `LinearInterpolate_4`, the backlight blended toward brown by vertex R; set `SSS_FROM` if it is another node.
2. **Add the Multiply.** Add a `Multiply` node (Desc `Leaf2 backlight gain`). Input A ← `SSS_FROM`; ConstB = **1.06**.
3. **Rewire.** Multiply → **Subsurface Color**. Nothing else changes.

1.06 aims slightly over: about 2.5% more transmitted light in linear terms, for the 1.1% display lightness lost. `MODE = 'gain'` changes the constant in place if it ever needs changing. The L1 agent retakes the nest views once to confirm 0.447 or above.

## Final check (28 Nov night, after the backlight gain)

Nest views, off and on alternated twice (`Tools/l1_plans/leaf2_nest.txt`, `Saved/RefShots/l1leaf2f-*`), leaf-pixel lightness:
- **Noon:** off 0.745 / 0.748, on 0.746 / 0.749.
- **Evening, 28 s after the sun change:** off 0.446 / 0.440 (mean 0.443), on 0.443 / 0.441 (mean 0.442). The round 4 gap of 0.005 is closed to 0.001 (0.2%), within the repeat noise.
- **Against the absolute bar:** the evening "off" itself measures 0.443 in this run (0.449 in earlier runs), so the on value is under the absolute 0.447 bar but level with off.
- **A first try with an 8 s settle** (`l1leaf2e-*`) caught auto exposure still moving (off 0.425 / 0.432, on 0.435 / 0.436); not used.

LEAFLINE — LEAF PLACEHOLDER UI v1
Created 2026-11-15. Standalone output only. Nothing is installed in Content/ or Saved/Skin/.

Review Preview.png for a composition made from the actual exported assets, using nine-slice scaling.
Preview labels and numbers are separate; the production PNGs contain no text.

FILES (8-bit RGBA PNG, transparent outside the silhouettes)
Panel_Card.png       512 x 512   Large backgrounds; layered leaf corner from concept 2
Panel_Group.png      256 x 256   HUD groups and stamina surround
Panel_Tag.png        128 x 128   Compact prompts and hints
Button_Selected.png  512 x 128   Blue-teal selection and leaf outline from concept 1
Button_Idle.png      512 x 128   Subdued leaf fragment; can be omitted if idle rows should stay plain
Icon_Ant.png         128 x 128   White side-profile ant facing RIGHT; tint in the renderer
Icon_Leaf.png        128 x 128   White bitten leaf; tint in the renderer
Bar_Track.png        256 x 32    Empty capsule track from concept 2
Bar_Fill.png         256 x 32    White capsule fill; tint green and clip to the actual progress

skin.txt records the intended 2x scale and slice margins. Margins preserve the generated corner artwork.
The five panel/button names are supported by the existing skin loader. The two bar files are supplied
for later renderer integration; the current game draws the bar track and fill in code. Returning ants
will need horizontal mirroring when this side-profile icon replaces the current top-down icon.
No game code, active textures, builds or packages were changed for this output-only delivery.

PROVENANCE AND REPRODUCTION
All visual artwork was generated with the built-in image_gen tool using the two Leafline concept boards.
Sources/ preserves the selected high-resolution generator outputs unchanged.
prompt-set.txt records the prompts. manifest.json maps the selected sources to export dimensions.
prepare-assets.ps1 exports the game-sized RGBA PNGs, repairs transparent dark interiors introduced by
background removal, and removes detached alpha flecks. It does not install files into the game.
make-preview.ps1 composes the review image from those exports.

To regenerate from this folder in PowerShell:
  ./prepare-assets.ps1 -Manifest ./manifest.json -OutputDirectory .
  ./make-preview.ps1

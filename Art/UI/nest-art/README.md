# Chamber walls

Original Leafline nest art drawn by Codex. The six files in `Content/Leafline/UIRaw/` contain PNG bytes under the runtime `.pngraw` names. [layout.json](layout.json) gives the placement and source dimensions. The game supplies the existing text, rows, level pips, prices, selection, meter, and prompts.

## Placement and layers

1. Use the live nest card including its existing padding as the anchor. Set the uniform art scale to the smaller of `live card width / 1536` and `viewport width / 2560`. Map the centre of `card_rect` to the centre of the live card. The width cap lets the whole garden fit at 16:10 while the HUD keeps its current layout.
2. Fill any space beyond the centre image with the side strip at the same scale. Tile horizontally with the phase anchored to centre-image X = 0 and Y = 0. For space above or below the image, repeat the corresponding 64 px patch across the whole viewport and vertically as needed. Keep the grass patch above the art and the soil patch below it. Draw the centre image over the tiles.
3. Draw the garden and reached milestone overlays in their listed rectangles using the same centre-image transform. The background already has the empty hollows. Draw the first N milestone overlays in top-to-bottom order, using the game's reached count.
4. Nine-slice the frame over the backdrop. Use the horizontal bounds of the projected `frame.reference_rect`, and start from the live padded card's top and bottom with the listed vertical outsets multiplied by the art scale. Scale the slice margins with the art and snap neighbouring slices to shared screen-pixel boundaries. Draw the HUD over the opaque interior.

## Garden fill

For a clamped fill fraction greater than zero, interpolate the crop Y from `floor_y` to `full_level_y`. Draw the garden sprite in its original rectangle with only the region at or below that Y visible. Keep the source UV fixed as the crop moves.

For the scalloped crest, pin the surface strip's local Y = 26 to the crop Y and align its left edge with the garden rectangle. Multiply the strip's alpha by the **uncropped** garden alpha at the corresponding coordinates so the crest follows the chamber walls. Below the crop Y, composite the strip over the garden before applying the shared chamber alpha. The flat crop also works on its own. At zero fill, the backdrop supplies the entire empty chamber.

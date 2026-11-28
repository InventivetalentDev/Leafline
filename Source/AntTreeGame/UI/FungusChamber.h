#pragma once

#include "CoreMinimal.h"

class UCanvas;

/**
 * The colony grows (Game Off L6): the nest screen's backdrop, a cross-section of the soil under the nest with the fungus
 * garden chamber behind the upgrade list. Canvas triangles only, no textures. The chamber reaches past both sides of the
 * panel, so its fill shows in the margins; behind the panel the fungus is drawn faint, so the list reads as before.
 */
namespace LeafFungus
{
	/**
	 * Fill: 0..1 toward the next milestone (1 once all are reached). Reached: milestones reached (0..3), each drawn as a
	 * small full chamber in the margins. Panel: the upgrade panel's screen rectangle (min, max).
	 */
	void Draw(UCanvas* Canvas, const FVector2D& PanelMin, const FVector2D& PanelMax, float Fill, int32 Reached, float Scale);
}

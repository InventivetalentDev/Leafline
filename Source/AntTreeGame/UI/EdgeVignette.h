#pragma once

#include "CoreMinimal.h"

class UCanvas;
class APlayerController;
class AAntPawn;
class ADayDirector;

/**
 * Screen-edge warnings (P3, docs/briefs/gameoff-weekend.md), drawn on the HUD canvas under every panel, for the
 * controlled ant during a shift:
 * - Wind: during the gust warning a soft, streaked darkening builds on the side of the screen the wind comes from (its
 *   direction reads without the HUD), full in the gust, gone in the calm. Wind along the view gives a faint frame.
 * - Bird: when the bird starts its dive at the controlled ant, a soft dark wing shadow sweeps across the top edge from
 *   the bird's side, over a dark band that builds to the pass and fades after it.
 * Both scale to nothing in shelter (wind: wherever the HUD says sheltered, from the HUD's own exposure sample; bird: out
 * of the exposed band, where its pass misses), times the Options row "Edge warnings". Nothing is worked out in calm air
 * with no dive. Switch FWindTuning::bVignette (Leaf.Vignette), numbers FWindTuning::Vignette* (Leaf.Tune wind). Looks
 * only: nothing here changes the wind, the bird or the ant.
 */
namespace LeafVignette
{
	/** Exposure: the HUD's sample of the ant's spot (ALeaflineHUD::ExposureShown; negative before the first one). */
	void Draw(UCanvas* Canvas, const APlayerController* PC, const AAntPawn* Ant, const ADayDirector* D, float Strength, float Exposure);
	/** Leaf.VignetteStat: log Draw's game-thread cost (average and worst frame) and triangle count over the next seconds. */
	void StartStat(float Seconds);
}

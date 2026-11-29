#pragma once

#include "CoreMinimal.h"

/**
 * Every player-facing line that names a shelter knot, in one place (owner, 29 Nov: "a knot", never "the knot" for a knot
 * in general; the word itself may still change, and then only this file changes). docs/ui-text.md lists them.
 */
namespace LeafKnotWords
{
	/** The knot hint (hint queue, danger) while a gust warning is on / while a gust blows. */
	inline const TCHAR* HintWarn = TEXT("Gust coming: step into a knot. Nothing can reach an ant in there.");
	inline const TCHAR* HintGust = TEXT("Gust: step into a knot. Nothing can reach an ant in there.");
	/** The wind panel's shelter line with the ant in a knot: the short-line panel and the text HUD / the old icon panel /
	 *  the lean panel / the text HUD's old panel. */
	inline const TCHAR* Safe = TEXT("In a knot, safe");
	inline const TCHAR* SafeLower = TEXT("in a knot, safe");
	inline const TCHAR* Short = TEXT("In a knot");
	inline const TCHAR* SafeYou = TEXT("You're in a knot, safe");
}

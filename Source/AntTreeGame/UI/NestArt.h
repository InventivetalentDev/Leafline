#pragma once

#include "CoreMinimal.h"

class UCanvas;
namespace LeafSkin { struct FImage; }

/**
 * F5, the nest screen art "Chamber walls" (Codex's art, FNestGrowthTuning::bNestScreenArt2): a soil cutaway behind the
 * nest card, the card inside the dug-out hollow with an organic soil-edge frame, the fungus garden in the right wall
 * filling from its floor, and one milestone chamber on the left tunnel per milestone reached. Images load at runtime from
 * Content/Leafline/UIRaw/Nest*.pngraw; the layout (art pixels of NestBg_Center) is Codex's Art/UI/nest-art/layout.json,
 * copied into NestArt.cpp. The art's card rectangle is mapped onto the real card with one uniform scale, so nothing
 * stretches; NestBg_Side tiles out to any width and height.
 */
namespace LeafNestArt
{
	/** All required images are loaded (logs once which are missing otherwise). */
	bool IsReady();

	/**
	 * The backdrop, the milestone chambers and the garden, behind the card. CardMin/CardMax: the card's outer rectangle
	 * on screen (where DrawPanel's frame goes). Fill 0..1 of the garden; Reached 0..3 milestone chambers.
	 */
	void DrawBack(UCanvas* Canvas, const FVector2D& CardMin, const FVector2D& CardMax, float Fill, int32 Reached);

	/**
	 * The card frame as a nine-slice image for ALeaflineHUD::DrawNineSlice, set for this card: OutFrameMin/Max is where to
	 * draw it (the card rectangle grown by the frame's reach in the art). False if the frame is missing.
	 */
	bool GetFrame(const FVector2D& CardMin, const FVector2D& CardMax, float Scale, LeafSkin::FImage& OutImage, FVector2D& OutFrameMin, FVector2D& OutFrameMax);
}

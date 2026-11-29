#pragma once

#include "CoreMinimal.h"

class ATreeActor;
class APlayerController;

/**
 * F6 (owner's playtest, 29 Nov: meet a knot before being told to use one; FDayTuning::bKnotFirstSight): whether a shelter
 * knot is clearly on the player's screen. A knot counts when it is within Range of the controlled ant, in front of the
 * camera and inside the view (5 % margins), its hollow faces the camera (the cosine between the knot's normal and the line
 * to the camera at least FacingMin), and a line from the camera to just off the hollow meets no wood in the tree field
 * (the drawn bark: the knots' dents left out, as for the camera). Leaves are not in the field and are not tested (knots
 * sit on the trunk and limbs). Display only; game thread.
 */
namespace LeafKnotSight
{
	struct FResult
	{
		/** The nearest knot in view, or INDEX_NONE, and its distance from the ant (cm). */
		int32 Knot = INDEX_NONE;
		double DistCm = -1.0;
		/** With no knot in view: the nearest knot within Range and why it is not in view ("behind the trunk", "off
		 *  screen", ...), or, with none within Range, the nearest knot on the tree and "no knot within 6 m". */
		int32 Nearest = INDEX_NONE;
		double NearestCm = -1.0;
		FString Why;
	};

	FResult Find(const ATreeActor* Tree, const APlayerController* PC, const FVector& AntPos, double Range, double FacingMin);
	/** For the log: "knot 3, 4.2 m" or "no knot in view (knot 3 behind the trunk, 2.9 m)". */
	FString Describe(const FResult& R);
}

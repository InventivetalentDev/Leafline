#pragma once

#include "CoreMinimal.h"
#include "Colony/ColonyTypes.h"

class AAntPawn;
class ATreeActor;
class AWindSystem;

/**
 * Debug trace for gust wipe-outs (docs/reviews/wipeouts.md), off by default: the console variable Leaf.WipeoutLog 1.
 * It only reads; nothing in the wind, the ants or any random stream changes, so a traced run plays exactly as an
 * untraced one.
 *
 * - When a line is laid: the exposure along its route for the day's wind (its base direction and the wander either
 *   way), the template piece's risk ratio (what the cut arc's label judges: full gust, exposure 1) and every stretch
 *   where a full gust would blow that piece off (exposure x ratio > 1): where (metres from the nest, height, branch,
 *   facing), how long, how exposed.
 * - For every laden ant on its way home (recruits, and scouts handed to the line system), sampled 10 times a sim second
 *   with the exposure test the blow-off uses: each such stretch it crosses (where, how long it took, the wind while it
 *   was there, the worst force over hold) and whether it got through; then one line per trip.
 */
namespace WipeoutTrace
{
	bool IsOn();
	/** A new day: forget the traced ants and line profiles. */
	void DayStart();
	/** A line was laid. Route is nest first; DiameterCm is the template piece's diameter. */
	void LineLaid(const ATreeActor* Tree, const AWindSystem* Wind, float GripMul, int32 LineNumber, int32 Worker,
		const TArray<FTrailPoint>& Route, float TemplateSize, float DiameterCm);
	/** A laden ant on its way home this step (Who: "recruit" or "scout", Id its index); Route is its line's, nest first. */
	void Laden(const ATreeActor* Tree, const AWindSystem* Wind, float GripMul, const AAntPawn* Ant, const TCHAR* Who, int32 Id,
		int32 LineNumber, const TArray<FTrailPoint>& Route, double SimTime);
	/** After every step: an ant traced before but not laden this step has ended its trip (home, or blown off). */
	void EndStep(const ATreeActor* Tree, const AWindSystem* Wind, double SimTime);
}

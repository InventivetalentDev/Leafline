#pragma once

#include "CoreMinimal.h"

/**
 * D (voters' first five minutes): one large prompt at a time (FDayTuning::bHintQueue). Each frame every hint that is due
 * and still makes sense offers itself (Offer); the queue answers whether it is the one on screen, decided at the end of the
 * last frame (Arbitrate), so the order of the offers within a frame does not matter (one frame of latency).
 *
 * Rules: kinds rank Danger, Warn, Reach (the action in reach), Goal, Tip. Danger and Warn interrupt any lower kind (the
 * one interrupted keeps the time it has shown and comes back while it is still offered); a banner pauses whatever shows. Nothing starts while a worker's
 * banner shows. Danger and Warn start at once; the others wait their kind's gap after the last large prompt ended. A timed
 * hint (Seconds > 0) is done once it has been on screen that long; a held one (Seconds <= 0) shows while it is offered.
 * Display only; every start, end and interruption is logged ("Queue: ...").
 */
namespace LeafHintQueue
{
	/** Danger: what to do right now (the bird's dive, a gust with a knot near). Warn: an alert (the bird is out, flies).
	 *  Both start without a gap; danger interrupts warn, and either interrupts the rest. */
	enum class EKind : uint8 { Danger, Warn, Reach, Goal, Tip };

	struct FGaps
	{
		float Reach = 3.f;
		float Goal = 5.f;
		float Tip = 8.f;
	};

	/** This frame the hint Id is due. True: it is the one on screen; draw it. bFirst: ranked before every other hint of
	 *  its kind (danger or warn: it also interrupts one of them that shows). */
	bool Offer(const FString& Id, EKind Kind, float Seconds, bool bFirst = false);
	/** Whether Id has shown its full time (a timed hint) or ended after showing (a held one). */
	bool IsDone(const FString& Id);
	/** Whether Id has been on screen at all. */
	bool HasShown(const FString& Id);
	/** Whether the danger ranked first in its kind (the prize carrier's Grip!) is on screen: it shows through a worker's
	 *  banner, and the HUD does not draw the banner while it does. */
	bool IsUrgentShowing();
	/** End of the frame: decide what shows next frame. bBanner: a worker's banner is on screen. */
	void Arbitrate(bool bBanner, const FGaps& Gaps);
	/** The queue off (or a new game session): forget everything. */
	void Reset();
}

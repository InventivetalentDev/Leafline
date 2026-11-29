#include "UI/HintQueue.h"
#include "AntTreeGame.h"
#include "HAL/PlatformTime.h"

namespace
{
	using LeafHintQueue::EKind;

	struct FItem
	{
		EKind Kind = EKind::Tip;
		float Seconds = 0.f;   // <= 0: held while offered
		double Shown = 0.0;    // time on screen so far
		double DueSince = -1.0; // first offered (reset after a second without an offer)
		double LastOffer = -1.0;
		bool bOffered = false; // this frame
		bool bDone = false;
		bool bEverShown = false;
		bool bInterrupted = false; // put back by a Danger hint: comes back after a short gap
		bool bFirst = false;       // ranked before the rest of its kind
	};
	/** The danger ranked first in its kind (the prize carrier's Grip!): it does not wait for a worker's banner. */
	bool IsUrgent(const FItem& I) { return I.Kind == EKind::Danger && I.bFirst; }
	TMap<FString, FItem> GItems;
	FString GCurrent;
	double GLastEnd = -1.0e9;
	double GLastArbitrate = -1.0;
	FString GLastEndId;

	const TCHAR* KindName(EKind K)
	{
		return K == EKind::Danger ? TEXT("danger") : K == EKind::Warn ? TEXT("warn") : K == EKind::Reach ? TEXT("in reach") : K == EKind::Goal ? TEXT("goal") : TEXT("tip");
	}

	void EndCurrent(double Now, const TCHAR* Why)
	{
		if (GCurrent.IsEmpty()) return;
		if (FItem* C = GItems.Find(GCurrent))
		{
			UE_LOG(LogLeafline, Log, TEXT("Queue: %s ends (%s, %.1f s shown)"), *GCurrent, Why, C->Shown);
		}
		GLastEnd = Now;
		GLastEndId = GCurrent;
		GCurrent.Reset();
	}
}

bool LeafHintQueue::Offer(const FString& Id, EKind Kind, float Seconds, bool bFirst)
{
	const double Now = FPlatformTime::Seconds();
	FItem& I = GItems.FindOrAdd(Id);
	I.Kind = Kind;
	I.Seconds = Seconds;
	I.bFirst = bFirst;
	if (I.bDone) return false;
	if (I.DueSince < 0.0 || Now - I.LastOffer > 1.0) I.DueSince = Now;
	I.LastOffer = Now;
	I.bOffered = true;
	return GCurrent == Id;
}

bool LeafHintQueue::IsDone(const FString& Id)
{
	const FItem* I = GItems.Find(Id);
	return I && I->bDone;
}

bool LeafHintQueue::HasShown(const FString& Id)
{
	const FItem* I = GItems.Find(Id);
	return I && I->bEverShown;
}

bool LeafHintQueue::IsUrgentShowing()
{
	const FItem* C = GCurrent.IsEmpty() ? nullptr : GItems.Find(GCurrent);
	return C && IsUrgent(*C);
}

void LeafHintQueue::Arbitrate(bool bBanner, const FGaps& Gaps)
{
	const double Now = FPlatformTime::Seconds();
	// Real time on screen, not counting a pause or a menu (no arbitration then), at most a tenth of a second per frame.
	const double Dt = GLastArbitrate < 0.0 ? 0.0 : FMath::Clamp(Now - GLastArbitrate, 0.0, 0.1);
	GLastArbitrate = Now;
	if (!GCurrent.IsEmpty())
	{
		FItem* C = GItems.Find(GCurrent);
		if (!C || !C->bOffered) EndCurrent(Now, TEXT("no longer due"));
		else
		{
			C->Shown += Dt;
			if (C->Seconds > 0.f && C->Shown >= C->Seconds)
			{
				C->bDone = true;
				EndCurrent(Now, TEXT("its time is up"));
			}
		}
	}
	// A worker's banner pauses whatever shows (it comes back after, with the time it has left): never two at once.
	// Except the danger ranked first in its kind (the prize carrier's Grip!): a gust does not wait for a banner, so it shows
	// at once and the banner yields to it (the HUD skips drawing the banner while it shows; IsUrgentShowing).
	if (bBanner && !GCurrent.IsEmpty() && !IsUrgent(GItems.FindChecked(GCurrent)))
	{
		UE_LOG(LogLeafline, Log, TEXT("Queue: %s waits: a worker's banner"), *GCurrent);
		GItems.FindChecked(GCurrent).bInterrupted = true;
		GCurrent.Reset();
	}
	// The best hint due: by kind, then one ranked first in its kind, then the longest waiting.
	FString Best;
	const FItem* B = nullptr;
	for (const TPair<FString, FItem>& P : GItems)
	{
		const FItem& I = P.Value;
		if (!I.bOffered || I.bDone) continue;
		if (!B || I.Kind < B->Kind || (I.Kind == B->Kind && I.bFirst != B->bFirst && I.bFirst)
			|| (I.Kind == B->Kind && I.bFirst == B->bFirst && I.DueSince < B->DueSince))
		{
			Best = P.Key;
			B = &I;
		}
	}
	if (B && !GCurrent.IsEmpty() && Best != GCurrent)
	{
		FItem& C = GItems.FindChecked(GCurrent);
		if (B->Kind <= EKind::Warn && (B->Kind < C.Kind || (B->Kind == C.Kind && B->bFirst && !C.bFirst)))
		{
			UE_LOG(LogLeafline, Log, TEXT("Queue: %s waits: %s (%s) comes first"), *GCurrent, *Best, KindName(B->Kind));
			C.bInterrupted = true;
			GCurrent.Reset(); // no gap after an interruption: the danger hint starts at once
		}
	}
	if (B && GCurrent.IsEmpty() && (!bBanner || IsUrgent(*B)))
	{
		const float Gap = B->bInterrupted ? 1.f : B->Kind <= EKind::Warn ? 0.f : B->Kind == EKind::Reach ? Gaps.Reach : B->Kind == EKind::Goal ? Gaps.Goal : Gaps.Tip;
		if (Now - GLastEnd >= Gap)
		{
			FItem& I = GItems.FindChecked(Best);
			UE_LOG(LogLeafline, Log, TEXT("Queue: %s shows (%s, due %.1f s, %.1f s after %s ended)"), *Best, KindName(I.Kind), Now - I.DueSince,
				FMath::Min(Now - GLastEnd, 999.0), GLastEndId.IsEmpty() ? TEXT("nothing") : *GLastEndId);
			GCurrent = Best;
			I.bEverShown = true;
			I.bInterrupted = false;
		}
	}
	for (TPair<FString, FItem>& P : GItems) P.Value.bOffered = false;
}

void LeafHintQueue::Reset()
{
	GItems.Reset();
	GCurrent.Reset();
	GLastEnd = -1.0e9;
	GLastArbitrate = -1.0;
	GLastEndId.Reset();
}

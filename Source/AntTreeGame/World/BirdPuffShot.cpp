// The puff shot (Game Off N2b, the overseer's spec of 28 Nov): a puffball is ammunition. The controlled ant with no piece
// picks one up with the cut button and carries it overhead (weightless: the ant carries no piece, so nothing changes for
// speed or wind); holding the cut button aims, letting go fires it on a ballistic arc. The pod bursts at the bird's body,
// on wood, the ground or its range end; a burst near the bird startles it (a dive ends, it stays away PuffAwaySeconds, no
// swoop used). Nothing harms the bird. Picks, drops, the flight, the burst and the hit run in the bird's fixed steps
// (Advance -> AdvancePuffShot); the pod's look, the spores and the sounds only follow. Switch: Leaf.Tune bird bPuffShot.
#include "World/BirdSystem.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Tree/TreeActor.h"
#include "Tree/TreeField.h"
#include "World/DayDirector.h"
#include "World/FlySystem.h"
#include "Colony/LineSystem.h"
#include "Audio/LeafSound.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Misc/Paths.h"

namespace
{
	const TCHAR* EndName(ABirdSystem::EPodEnd E)
	{
		switch (E)
		{
		case ABirdSystem::EPodEnd::Bird: return TEXT("at the bird");
		case ABirdSystem::EPodEnd::Wood: return TEXT("on wood");
		case ABirdSystem::EPodEnd::Ground: return TEXT("on the ground");
		default: return TEXT("at its range end");
		}
	}

	const TCHAR* BirdStateName(EBirdState S)
	{
		switch (S)
		{
		case EBirdState::Circling: return TEXT("Circling");
		case EBirdState::Diving: return TEXT("Diving");
		case EBirdState::Away: return TEXT("Away");
		default: return TEXT("Off");
		}
	}

	bool HaveSound(const TCHAR* Name)
	{
		return FPaths::FileExists(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Leafline/AudioRaw"), FString(Name) + TEXT(".wavraw")));
	}

	/** The pod's radius for the wood test (cm). */
	constexpr float PodRadius = 8.f;
}

// ---------------------------------------------------------------------------------------------------------------------
// Requests (from the controller and the debug commands; taken at the next fixed step)

int32 ABirdSystem::GetPickInReach(const AAntPawn* Ant) const
{
	if (!IsPuffShotOn() || !Ant || PodIndex != INDEX_NONE || bPodFlying || Ant->IsCarrying() || Ant->IsCutting()) return INDEX_NONE;
	return GetPuffballInReach(Ant);
}

bool ABirdSystem::RequestPick(AAntPawn* Ant)
{
	const int32 Index = GetPickInReach(Ant);
	if (Index == INDEX_NONE) return false;
	PickRequest = Index;
	PickRequestBy = Ant;
	return true;
}

bool ABirdSystem::RequestDropPod(AAntPawn* Ant)
{
	if (!HasPod(Ant) || bPodFlying) return false;
	DropPodRequestBy = Ant;
	return true;
}

bool ABirdSystem::RequestFire(AAntPawn* Ant, const FVector& Dir)
{
	if (!HasPod(Ant) || bPodFlying || Dir.IsNearlyZero()) return false;
	FireRequestBy = Ant;
	FireRequestDir = Dir.GetSafeNormal();
	DebugAimDir = FVector::ZeroVector;
	return true;
}

FVector ABirdSystem::AimDirFor(const FVector& CameraForward) const
{
	if (!DebugAimDir.IsNearlyZero()) return DebugAimDir.GetSafeNormal();
	const FVector F = CameraForward.GetSafeNormal();
	const FVector H = F.GetSafeNormal2D();
	if (H.IsNearlyZero()) return F;
	const float Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(F.Z, -1.f, 1.f))) + Tuning.PuffAimLift, -80.f, 85.f);
	const float R = FMath::DegreesToRadians(Pitch);
	return H * FMath::Cos(R) + FVector::UpVector * FMath::Sin(R);
}

FVector ABirdSystem::PodLaunchPos(const AAntPawn* Ant) const
{
	if (!Ant || !Ant->GetAntMovement()) return FVector::ZeroVector;
	const float Dia = (Puffballs.IsValidIndex(PodIndex) ? Puffballs[PodIndex].Diameter : 24.f) * FMath::Max(Tuning.PodScale, 0.1f);
	// The middle of the carried pod: over the ant's back along the bark's normal.
	return Ant->GetAntMovement()->GetSurfacePosition() + Ant->GetAntMovement()->GetSurfaceNormal() * (Tuning.PodCarryHeight + Dia * 0.45f);
}

// ---------------------------------------------------------------------------------------------------------------------
// The flight (sim) and its preview

bool ABirdSystem::PodStepEnds(const FVector& P0, const FVector& P1, float T, const FVector& Start, bool bHaveBird, const FVector& BirdAt,
	EPodEnd& OutWhy, FVector& OutAt, FVector& OutNormal) const
{
	OutNormal = FVector::UpVector;
	// The bird's body: the step's segment within PuffHitRadius of it.
	if (bHaveBird && FMath::PointDistToSegmentSquared(BirdAt, P0, P1) <= FMath::Square((double)Tuning.PuffHitRadius))
	{
		OutWhy = EPodEnd::Bird;
		OutAt = FMath::ClosestPointOnSegment(BirdAt, P0, P1);
		OutNormal = (OutAt - BirdAt).GetSafeNormal();
		return true;
	}
	const FTreeField* Field = Tree && Tree->GetField().IsValid() ? &Tree->GetField() : nullptr;
	if (Field)
	{
		// Wood (not the first 20 cm: it leaves from over the ant's back, close to the bark).
		if (FVector::DistSquared(P1, Start) > FMath::Square(20.0) && Field->DistanceMT(P1) < PodRadius)
		{
			OutWhy = EPodEnd::Wood;
			OutAt = P1;
			FVector N;
			FVector Q = P1;
			if (Field->Project(Q, N, 0.0))
			{
				OutAt = Q;
				OutNormal = N;
			}
			return true;
		}
		if (P1.Z <= Field->GroundZ + 2.0)
		{
			OutWhy = EPodEnd::Ground;
			OutAt = FVector(P1.X, P1.Y, Field->GroundZ + 2.0);
			return true;
		}
	}
	if (FVector::DistSquared2D(P1, Start) >= FMath::Square((double)Tuning.PuffRange) || T >= Tuning.PuffMaxSeconds)
	{
		OutWhy = EPodEnd::Range;
		OutAt = P1;
		return true;
	}
	return false;
}

ABirdSystem::EPodEnd ABirdSystem::PredictShot(const FVector& Start, const FVector& Vel, TArray<FVector>* OutPoints, FVector& OutEnd, FVector& OutNormal, bool& bOutSnap) const
{
	FVector BirdAt;
	const bool bBird = GetBirdBody(BirdAt);
	const float Dt = FMath::Clamp(SimStepDt, 1.f / 480.f, 1.f / 30.f);
	const float G = Tuning.PuffGravity;
	FVector P = Start, V = Vel;
	float T = 0.f;
	bOutSnap = false;
	if (OutPoints)
	{
		OutPoints->Reset();
		OutPoints->Add(Start);
	}
	const int32 MaxSteps = FMath::CeilToInt(FMath::Max(Tuning.PuffMaxSeconds, 0.1f) / Dt) + 2;
	for (int32 k = 0; k < MaxSteps; ++k)
	{
		const FVector P0 = P;
		V.Z -= G * Dt;
		P += V * Dt;
		T += Dt;
		if (bBird && FMath::PointDistToSegmentSquared(BirdAt, P0, P) <= FMath::Square((double)Tuning.PuffSnapRadius)) bOutSnap = true;
		EPodEnd Why;
		FVector At, N;
		if (PodStepEnds(P0, P, T, Start, bBird, BirdAt, Why, At, N))
		{
			if (OutPoints) OutPoints->Add(At);
			OutEnd = At;
			OutNormal = N;
			return Why;
		}
		if (OutPoints && (k % 4) == 3) OutPoints->Add(P);
	}
	OutEnd = P;
	OutNormal = FVector::UpVector;
	return EPodEnd::Range;
}

bool ABirdSystem::SolveShotAt(const FVector& From, const FVector& To, FVector& OutDir, float* OutTime) const
{
	const double V = FMath::Max(Tuning.PuffLaunchSpeed, 1.f), G = FMath::Max(Tuning.PuffGravity, 1.f);
	const FVector D3 = To - From;
	const double D = FVector(D3.X, D3.Y, 0.0).Size(), H = D3.Z;
	if (D < 1.0)
	{
		OutDir = H >= 0.0 ? FVector::UpVector : -FVector::UpVector;
		if (OutTime) *OutTime = float(FMath::Abs(H) / V);
		return true;
	}
	const double Disc = V * V * V * V - G * (G * D * D + 2.0 * H * V * V);
	if (Disc < 0.0) return false;
	const double Theta = FMath::Atan((V * V - FMath::Sqrt(Disc)) / (G * D)); // the low arc
	const FVector Hz = FVector(D3.X, D3.Y, 0.0) / D;
	OutDir = Hz * FMath::Cos(Theta) + FVector::UpVector * FMath::Sin(Theta);
	if (OutTime) *OutTime = float(D / (V * FMath::Cos(Theta)));
	return true;
}

bool ABirdSystem::SolveShotAtBird(const AAntPawn* Ant, bool bLead, FVector& OutDir, float* OutTime) const
{
	FVector BirdAt;
	if (!Ant || !GetBirdBody(BirdAt)) return false;
	const FVector From = PodLaunchPos(Ant);
	float T = 0.f;
	if (!SolveShotAt(From, BirdAt, OutDir, &T)) return false;
	if (OutTime) *OutTime = T;
	if (!bLead) return true;
	// Lead the bird: aim where it will be when the pod gets there (a few rounds).
	for (int32 k = 0; k < 4; ++k)
	{
		const FVector Ahead = PredictBirdPos(T);
		if (!SolveShotAt(From, Ahead, OutDir, &T)) return false;
	}
	if (OutTime) *OutTime = T;
	return true;
}

bool ABirdSystem::HasClearShot(const AAntPawn* Ant) const
{
	if (!HasPod(Ant) || bPodFlying) return false;
	FVector Dir;
	if (!SolveShotAtBird(Ant, false, Dir)) return false;
	FVector End, N;
	bool bSnap = false;
	return PredictShot(PodLaunchPos(Ant), Dir * Tuning.PuffLaunchSpeed, nullptr, End, N, bSnap) == EPodEnd::Bird;
}

void ABirdSystem::ResetPuffShot()
{
	if (PodIndex != INDEX_NONE || bPodFlying) ++PodSerial;
	PodCarrier = nullptr;
	PodIndex = INDEX_NONE;
	PickRequest = INDEX_NONE;
	PickRequestBy = nullptr;
	DropPodRequestBy = nullptr;
	FireRequestBy = nullptr;
	bPodFlying = false;
	ShotsFired = 0;
}

void ABirdSystem::PutPodDown(const FVector& Pos, const FVector& Normal, const FVector& Along, const TCHAR* Why)
{
	if (!Puffballs.IsValidIndex(PodIndex))
	{
		PodIndex = INDEX_NONE;
		PodCarrier = nullptr;
		return;
	}
	FPuffball& P = Puffballs[PodIndex];
	const AAntPawn* By = PodCarrier.Get();
	FVector Q = Pos, N = Normal;
	if (Tree && Tree->GetField().IsValid() && !Tree->GetField().Project(Q, N, 0.0))
	{
		Q = Pos;
		N = Normal;
	}
	P.Pos = Q;
	P.Normal = N.GetSafeNormal();
	P.Along = (Along - P.Normal * FVector::DotProduct(Along, P.Normal)).GetSafeNormal();
	if (P.Along.IsNearlyZero()) P.Along = FVector::CrossProduct(P.Normal, FVector::RightVector).GetSafeNormal();
	P.bCarried = false;
	P.RingIn.Reset();
	P.RingOut.Reset();
	UE_LOG(LogLeafline, Log, TEXT("Puff shot: %s puts puffball %d down at %s (%s); it can be picked up again"),
		By ? *Describe(By) : TEXT("its ant"), PodIndex, *Q.ToCompactString(), Why);
	PodIndex = INDEX_NONE;
	PodCarrier = nullptr;
	++PodSerial;
	PublishPuffballs();
}

void ABirdSystem::AdvancePuffShot(float Dt)
{
	const bool bShift = InShift();
	// The switch went off with a pod in hand or in the air: it is put down / gone.
	if (!IsPuffShotOn())
	{
		if (PodIndex != INDEX_NONE && !bPodFlying && PodCarrier.IsValid()) PutPodDown(PodCarrierPos, PodCarrierNormal, PodCarrierAlong, TEXT("bPuffShot switched off"));
		bPodFlying = false;
		PickRequest = INDEX_NONE;
		FireRequestBy = nullptr;
		DropPodRequestBy = nullptr;
		return;
	}

	// The carrier: where it is (a pod it cannot keep is left there). It holds the pod through anything but walking home.
	if (PodIndex != INDEX_NONE && !bPodFlying)
	{
		AAntPawn* C = PodCarrier.Get();
		const UAntMovementComponent* M = C ? C->GetAntMovement() : nullptr;
		if (!Puffballs.IsValidIndex(PodIndex))
		{
			PodIndex = INDEX_NONE;
			PodCarrier = nullptr;
			++PodSerial;
		}
		else if (!C || !M || C->IsVanishing())
		{
			PutPodDown(PodCarrierPos, PodCarrierNormal, PodCarrierAlong, TEXT("its ant is gone"));
		}
		else
		{
			const EAntState S = M->GetState();
			if (S == EAntState::Returning || S == EAntState::WalkingHome)
			{
				// Q (send home), or a fall that ended in the walk home: the pod stays on the bark where it was held.
				PutPodDown(S == EAntState::Returning ? M->GetSurfacePosition() : PodCarrierPos,
					S == EAntState::Returning ? M->GetSurfaceNormal() : PodCarrierNormal, PodCarrierAlong,
					S == EAntState::Returning ? TEXT("sent home; the pod stays on the bark") : TEXT("its ant fell and walks home"));
			}
			else if (S != EAntState::Falling)
			{
				PodCarrierPos = M->GetSurfacePosition();
				PodCarrierNormal = M->GetSurfaceNormal();
				PodCarrierAlong = C->GetActorForwardVector();
			}
		}
	}

	if (PickRequest != INDEX_NONE)
	{
		const int32 Index = PickRequest;
		AAntPawn* By = PickRequestBy.Get();
		PickRequest = INDEX_NONE;
		PickRequestBy = nullptr;
		const UAntMovementComponent* M = By ? By->GetAntMovement() : nullptr;
		if (!bShift || !Puffballs.IsValidIndex(Index) || !IsWhole(Puffballs[Index]) || !M || !CanBurst(By) || By->IsCarrying() || By->IsCutting()
			|| PodIndex != INDEX_NONE || bPodFlying)
		{
			UE_LOG(LogLeafline, Log, TEXT("Puff shot: pick of puffball %d refused (shift %d, whole %d, carrying %d, a pod already held %d)"), Index, bShift ? 1 : 0,
				Puffballs.IsValidIndex(Index) && IsWhole(Puffballs[Index]) ? 1 : 0, By && By->IsCarrying() ? 1 : 0, PodIndex != INDEX_NONE ? 1 : 0);
		}
		else if (FVector::Dist(M->GetSurfacePosition(), Puffballs[Index].Pos) > Tuning.PuffballReach + 30.f
			|| !IsSameSide(M->GetSurfacePosition(), M->GetSurfaceNormal(), Index, true))
		{
			UE_LOG(LogLeafline, Log, TEXT("Puff shot: pick of puffball %d refused (no longer in reach)"), Index);
		}
		else
		{
			FPuffball& P = Puffballs[Index];
			P.bCarried = true;
			PodIndex = Index;
			PodCarrier = By;
			PodCarrierPos = M->GetSurfacePosition();
			PodCarrierNormal = M->GetSurfaceNormal();
			PodCarrierAlong = By->GetActorForwardVector();
			++PodSerial;
			PublishPuffballs();
			UE_LOG(LogLeafline, Log, TEXT("Puff shot: %s picks up puffball %d (%.0f cm) at %s; the bird is %s"), *Describe(By), Index, P.Diameter,
				*P.Pos.ToCompactString(), BirdStateName(State));
		}
	}

	if (AAntPawn* By = DropPodRequestBy.Get())
	{
		DropPodRequestBy = nullptr;
		if (HasPod(By) && !bPodFlying && By->GetAntMovement())
		{
			PutPodDown(By->GetAntMovement()->GetSurfacePosition(), By->GetAntMovement()->GetSurfaceNormal(), By->GetActorForwardVector(), TEXT("the drop button"));
		}
	}
	DropPodRequestBy = nullptr;

	if (AAntPawn* By = FireRequestBy.Get())
	{
		FireRequestBy = nullptr;
		if (!bShift || !HasPod(By) || bPodFlying || !Puffballs.IsValidIndex(PodIndex))
		{
			UE_LOG(LogLeafline, Log, TEXT("Puff shot: fire refused (shift %d, holds a pod %d)"), bShift ? 1 : 0, HasPod(By) ? 1 : 0);
		}
		else
		{
			FPuffball& P = Puffballs[PodIndex];
			P.bCarried = false;
			P.bFired = true;
			PodStart = PodLaunchPos(By);
			PodPos = PodStart;
			PodVel = FireRequestDir * Tuning.PuffLaunchSpeed;
			PodTime = 0.f;
			PodClosest = -1.f;
			bPodFlying = true;
			PodCarrier = nullptr;
			++ShotsFired;
			++PodSerial;
			PublishPuffballs();
			FVector BirdAt, End, N;
			const bool bBird = GetBirdBody(BirdAt);
			bool bSnap = false;
			const EPodEnd Pred = PredictShot(PodStart, PodVel, nullptr, End, N, bSnap);
			const float Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FireRequestDir.Z, -1.f, 1.f)));
			UE_LOG(LogLeafline, Log, TEXT("Puff shot: %s fires puffball %d from %s, yaw %.1f pitch %.1f, %.0f cm/s; the bird is %s%s; it should burst %s at %s, %.1f m out"),
				*Describe(By), PodIndex, *PodStart.ToCompactString(), FireRequestDir.Rotation().Yaw, Pitch, Tuning.PuffLaunchSpeed, BirdStateName(State),
				bBird ? *FString::Printf(TEXT(" %.1f m away"), FVector::Dist(BirdAt, PodStart) / 100.0) : TEXT(" (not out)"),
				EndName(Pred), *End.ToCompactString(), FVector::Dist2D(End, PodStart) / 100.0);
		}
	}
	FireRequestBy = nullptr;

	if (bPodFlying)
	{
		if (!bShift)
		{
			UE_LOG(LogLeafline, Log, TEXT("Puff shot: the shift ended with the pod in the air; it is gone"));
			bPodFlying = false;
			PodIndex = INDEX_NONE;
			++PodSerial;
			return;
		}
		const FVector P0 = PodPos;
		PodVel.Z -= Tuning.PuffGravity * Dt;
		PodPos += PodVel * Dt;
		PodTime += Dt;
		FVector BirdAt;
		const bool bBird = GetBirdBody(BirdAt);
		if (bBird)
		{
			const float D = FMath::Sqrt(FMath::PointDistToSegmentSquared(BirdAt, P0, PodPos));
			PodClosest = PodClosest < 0.f ? D : FMath::Min(PodClosest, D);
		}
		EPodEnd Why;
		FVector At, N;
		if (PodStepEnds(P0, PodPos, PodTime, PodStart, bBird, BirdAt, Why, At, N)) BurstPod(At, Why);
	}
}

void ABirdSystem::BurstPod(const FVector& At, EPodEnd Why)
{
	bPodFlying = false;
	PodBurstPos = At;
	++PodBurstSerial;
	++PodSerial;
	FVector BirdAt;
	const bool bBird = GetBirdBody(BirdAt);
	const float BirdDist = bBird ? (float)FVector::Dist(BirdAt, At) : -1.f;
	UE_LOG(LogLeafline, Log, TEXT("Puff shot: puffball %d bursts %s at %s after %.2f s, %.1f m out; the bird %s"), PodIndex, EndName(Why), *At.ToCompactString(),
		PodTime, FVector::Dist2D(At, PodStart) / 100.0,
		bBird ? *FString::Printf(TEXT("is %.1f m from the burst (nearest %.1f m on the way)"), BirdDist / 100.f, PodClosest / 100.f) : TEXT("is not out"));
	PodIndex = INDEX_NONE;
	// Flies within reach of the cloud scatter, as when walked into.
	if (AFlySystem* Flies = AFlySystem::Get(this)) Flies->ScatterNear(At, Tuning.PuffFlyRadius, TEXT("the puff shot's spores"));
	if (bBird && BirdDist <= Tuning.PuffHitRadius + 1.f) ScareBird();
	else UE_LOG(LogLeafline, Log, TEXT("Puff shot: a miss; the pod is spent"));
}

void ABirdSystem::ScareBird()
{
	const EBirdState Was = State;
	if (!bActiveToday || !(Was == EBirdState::Circling || Was == EBirdState::Diving)) return;
	const bool bDive = Was == EBirdState::Diving;
	const bool bLate = bDive && StateTime + 1e-6 >= DiveWarn - FMath::Max(Tuning.CommitSeconds, 0.f);
	const AAntPawn* T = Target.Get();
	const FString What = bDive
		? FString::Printf(TEXT("diving at %s, %.2f s into a %.2f s dive (its target %s)"), TargetBait != INDEX_NONE ? TEXT("the dropped piece") : *Describe(T), StateTime, DiveWarn,
			TargetBait != INDEX_NONE ? TEXT("stays on the bark") : T && T->IsCarrying() ? TEXT("keeps its piece") : TEXT("carries nothing"))
		: FString(TEXT("circling"));
	// A dive pulls back out the way it came (BreakSerial; nothing is tested, its target keeps its piece); a circle flies
	// off. Not a swoop: SwoopsLeft and Swoops stay.
	if (bDive) ++BreakSerial;
	State = EBirdState::Away;
	StateTime = 0.0;
	AwayFor = FMath::Max(Tuning.PuffAwaySeconds, 1.f) * (bLate ? 2.f : 1.f);
	Target = nullptr;
	TargetBait = INDEX_NONE;
	bScaredAway = true;
	bLastScareLate = bLate;
	++ScaredCount;
	++ScareSerial;
	UE_LOG(LogLeafline, Log, TEXT("Bird: scared off by a puff shot while %s (state %s)%s: it shrieks, shakes and flies off; away %.0f s, no swoop used (%d swoops made today, %d left)"),
		*What, BirdStateName(Was), bLate ? TEXT(", at the last second") : TEXT(""), AwayFor, Swoops, SwoopsLeft);
	if (!(Lines && Lines->GetSpeedFactor() > 20.f))
	{
		static const bool bHaveAlarm = HaveSound(TEXT("bird_alarm"));
		LeafSound::PlayAt(this, bHaveAlarm ? TEXT("bird_alarm") : TEXT("bird_call"), VisPos, Tuning.AlarmVolume, bHaveAlarm ? 1.f : 1.3f);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Aiming (display: time slowed, camera eased out)

void ABirdSystem::SetAiming(AAntPawn* Ant, bool bAim, const TCHAR* Why)
{
	if (!Tuning.bPuffAimSlow && !bAimSlowActive)
	{
		// N2b as it was: an instant step to PuffAimSlowdown and back.
		if (bAim && !bAimingNow)
		{
			SavedDilation = UGameplayStatics::GetGlobalTimeDilation(this);
			const float Slow = FMath::Clamp(Tuning.PuffAimSlowdown, 0.05f, 1.f);
			if (Slow < 1.f) UGameplayStatics::SetGlobalTimeDilation(this, SavedDilation * Slow);
			UE_LOG(LogLeafline, Log, TEXT("Puff shot: %s aims (time x%.2f)"), Ant ? *Describe(Ant) : TEXT("?"), Slow);
		}
		else if (!bAim && bAimingNow)
		{
			UGameplayStatics::SetGlobalTimeDilation(this, SavedDilation);
			UE_LOG(LogLeafline, Log, TEXT("Puff shot: aiming ends (time x%.2f again)"), SavedDilation);
		}
		bAimingNow = bAim;
		AimAnt = bAim ? Ant : nullptr;
		return;
	}
	// F2: the slow time eases in and out in real seconds (UpdateAimSlow, every frame); only the clock that feeds the
	// fixed steps slows, the steps themselves run as always.
	const double Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	if (bAim && !bAimingNow)
	{
		if (!bAimSlowActive) SavedDilation = UGameplayStatics::GetGlobalTimeDilation(this);
		bAimSlowActive = true;
		bAimSlowCapped = false;
		bAimSlowFullLogged = false;
		AimSlowReal = 0.f;
		AimSlowEaseFrom = Now;
		UE_LOG(LogLeafline, Log, TEXT("Puff shot: %s aims; time eases from x%.2f to x%.2f over %.2f s (real), sound pitch x%.2f, view %.0f degrees narrower; slow for at most %.1f s (real)"),
			Ant ? *Describe(Ant) : TEXT("?"), UGameplayStatics::GetGlobalTimeDilation(this), SavedDilation * FMath::Clamp(Tuning.PuffAimSlowTime, 0.05f, 1.f),
			Tuning.PuffAimEaseSeconds, Tuning.PuffAimPitch, Tuning.PuffAimFovPull, Tuning.PuffAimSlowMaxSeconds);
	}
	else if (!bAim && bAimingNow)
	{
		AimEndWhy = Why ? Why : TEXT("the aim ended");
		AimSlowEaseFrom = Now;
		UE_LOG(LogLeafline, Log, TEXT("Puff shot: aiming ends (%s) after %.2f s (real); time eases from x%.2f back to x%.2f over %.2f s (real)"),
			AimEndWhy, AimSlowReal, UGameplayStatics::GetGlobalTimeDilation(this), SavedDilation, Tuning.PuffAimEaseSeconds);
	}
	bAimingNow = bAim;
	AimAnt = bAim ? Ant : nullptr;
}

float ABirdSystem::GetAimSlowAmount() const
{
	return FMath::SmoothStep(0.f, 1.f, FMath::Clamp(AimSlowEase, 0.f, 1.f));
}

void ABirdSystem::UpdateAimSlow()
{
	if (!bAimSlowActive) return;
	UWorld* World = GetWorld();
	if (!World) return;
	// Real seconds: the ease, the cap and the look must not slow with the world.
	const float RealDt = FMath::Min((float)World->DeltaRealTimeSeconds, 0.1f);
	const double Now = World->GetRealTimeSeconds();
	const float MaxSlow = FMath::Max(Tuning.PuffAimSlowMaxSeconds, 0.f);
	if (bAimingNow)
	{
		AimSlowReal += RealDt;
		if (!bAimSlowCapped && AimSlowReal >= MaxSlow)
		{
			bAimSlowCapped = true;
			AimSlowEaseFrom = Now;
			UE_LOG(LogLeafline, Log, TEXT("Puff shot: slow time capped after %.2f s (real); time eases back to x%.2f while the aim goes on"), AimSlowReal, SavedDilation);
		}
	}
	const bool bWant = bAimingNow && !bAimSlowCapped;
	const float Rate = 1.f / FMath::Max(Tuning.PuffAimEaseSeconds, 0.01f);
	AimSlowEase = FMath::FInterpConstantTo(AimSlowEase, bWant ? 1.f : 0.f, RealDt, Rate);
	if (!bWant && AimSlowEase <= 0.f)
	{
		EndAimSlowNow(bAimingNow ? TEXT("the cap") : (AimEndWhy ? AimEndWhy : TEXT("the aim ended")));
		return;
	}
	const float S = GetAimSlowAmount();
	const float Slow = FMath::Clamp(Tuning.PuffAimSlowTime, 0.05f, 1.f);
	UGameplayStatics::SetGlobalTimeDilation(this, SavedDilation * FMath::Lerp(1.f, Slow, S));
	AimPitchSet = FMath::Lerp(1.f, FMath::Clamp(Tuning.PuffAimPitch, 0.5f, 1.f), S);
	UGameplayStatics::SetGlobalPitchModulation(this, AimPitchSet, 0.f);
	if (bWant && AimSlowEase >= 1.f && !bAimSlowFullLogged)
	{
		bAimSlowFullLogged = true;
		UE_LOG(LogLeafline, Log, TEXT("Puff shot: time is x%.2f (eased in over %.2f s real), sound pitch x%.2f"), UGameplayStatics::GetGlobalTimeDilation(this),
			Now - AimSlowEaseFrom, AimPitchSet);
	}
}

void ABirdSystem::EndAimSlowNow(const TCHAR* Why)
{
	if (!bAimSlowActive) return;
	const double Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	UGameplayStatics::SetGlobalTimeDilation(this, SavedDilation);
	UGameplayStatics::SetGlobalPitchModulation(this, 1.f, 0.f);
	AimPitchSet = 1.f;
	UE_LOG(LogLeafline, Log, TEXT("Puff shot: time back to x%.2f (eased out over %.2f s real, after %s), sound pitch x1.00"), UGameplayStatics::GetGlobalTimeDilation(this),
		Now - AimSlowEaseFrom, Why);
	bAimSlowActive = false;
	AimSlowEase = 0.f;
}

void ABirdSystem::CancelAim(AAntPawn* Ant, const TCHAR* How)
{
	if (!IsAiming(Ant)) return;
	SetAiming(Ant, false, TEXT("cancelled"));
	UE_LOG(LogLeafline, Log, TEXT("Puff shot: aim cancelled with %s: %s keeps puffball %d (no shot; %d fired today, scared off %d times); the bird %s (%.1f s)"),
		How, *Describe(Ant), PodIndex, ShotsFired, ScaredCount, BirdStateName(State), StateTime);
}

float ABirdSystem::GetAimBoomScale(const AAntPawn* Ant, float Dt)
{
	const float Want = IsAiming(Ant) ? 1.f : 0.f;
	// F2: in real seconds with the slow time on (the pull-out keeps its pace while the world slows).
	if (Tuning.bPuffAimSlow && GetWorld()) Dt = FMath::Min((float)GetWorld()->DeltaRealTimeSeconds, 0.1f);
	AimBoomEase = FMath::FInterpTo(AimBoomEase, Want, Dt, 5.f);
	return 1.f + (FMath::Max(Tuning.PuffAimBoomScale, 1.f) - 1.f) * AimBoomEase;
}

// ---------------------------------------------------------------------------------------------------------------------
// The pod's look: on the carrier's back, in the air, the cloud and the sounds

void ABirdSystem::UpdatePodVisual(float Dt)
{
	if (!PodMesh) return;
	if (PodBurstSerial != VisPodBurstSerial)
	{
		VisPodBurstSerial = PodBurstSerial;
		static const bool bHavePop = HaveSound(TEXT("puffball_pop"));
		LeafSound::PlayAt(this, bHavePop ? TEXT("puffball_pop") : TEXT("pickup"), PodBurstPos, Tuning.PopVolume);
		// Its own stream for nothing but the spores' look.
		SpawnSporeCloud(PodBurstPos, FVector::UpVector, 1.6f, 7001 + Day * 131 + ShotsFired * 17);
	}
	if (bPodFlying && !bVisPodWasFlying)
	{
		static const bool bHaveLaunch = HaveSound(TEXT("puff_launch"));
		LeafSound::PlayAt(this, bHaveLaunch ? TEXT("puff_launch") : TEXT("pickup"), PodStart, Tuning.LaunchVolume);
	}
	bVisPodWasFlying = bPodFlying;
	const AAntPawn* C = PodCarrier.Get();
	const bool bShow = Puffballs.IsValidIndex(PodIndex) && (bPodFlying || (C && !C->IsHidden()));
	if (!bShow)
	{
		if (PodMesh->IsVisible()) PodMesh->SetVisibility(false);
		return;
	}
	if (VisPodMeshSerial != PodIndex)
	{
		// The puffball it was, at PodScale, foot at the origin, growing along +Z.
		VisPodMeshSerial = PodIndex;
		FPuffball Q = Puffballs[PodIndex];
		Q.Pos = FVector::ZeroVector;
		Q.Normal = FVector::UpVector;
		Q.Along = FVector::ForwardVector;
		Q.Diameter *= FMath::Max(Tuning.PodScale, 0.1f);
		TArray<FVector> V;
		TArray<int32> Tri;
		TArray<FVector> Nrm;
		TArray<FLinearColor> Col;
		AppendPuffballShape(Q, 0.f, V, Tri, Nrm, Col);
		// Lift it so the origin is its middle (the flight's point).
		const float Mid = Q.Diameter * 0.45f;
		for (FVector& P : V) P.Z -= Mid;
		PodMesh->CreateMeshSection_LinearColor(0, V, Tri, Nrm, {}, {}, {}, {}, Col, {}, false, false);
		if (PuffballMaterial) PodMesh->SetMaterial(0, PuffballMaterial);
	}
	if (!PodMesh->IsVisible()) PodMesh->SetVisibility(true);
	const float Dia = Puffballs[PodIndex].Diameter * FMath::Max(Tuning.PodScale, 0.1f);
	if (bPodFlying)
	{
		// The sim's point; it tumbles slowly as it flies.
		const FQuat Spin(FVector(0.3f, 1.f, 0.f).GetSafeNormal(), PodTime * 5.f);
		PodMesh->SetWorldLocationAndRotation(PodPos, Spin);
	}
	else if (C)
	{
		// Over the ant's back, the pore up, bobbing a little with its steps.
		const FVector Up = C->GetActorUpVector();
		const float Bob = 0.8f * FMath::Sin(GetWorld()->GetTimeSeconds() * 9.f);
		PodMesh->SetWorldLocationAndRotation(C->GetActorLocation() + Up * (Tuning.PodCarryHeight + Dia * 0.45f + Bob),
			FRotationMatrix::MakeFromZX(Up, C->GetActorForwardVector()).ToQuat());
	}
}

void ABirdSystem::LogPod() const
{
	const AAntPawn* C = PodCarrier.Get();
	FVector BirdAt;
	const bool bBird = GetBirdBody(BirdAt);
	UE_LOG(LogLeafline, Log, TEXT("Puff shot: bPuffShot %d (on %d); pod %d held by %s%s; %d fired today, scared off %d times; the bird %s (%.1f s, away for %.0f)%s; whole puffballs %d"),
		Tuning.bPuffShot ? 1 : 0, IsPuffShotOn() ? 1 : 0, PodIndex, C ? *Describe(C) : TEXT("nobody"), bPodFlying ? TEXT(", in the air") : TEXT(""),
		ShotsFired, ScaredCount, BirdStateName(State), StateTime, AwayFor,
		bBird && C ? *FString::Printf(TEXT(", %.1f m from the holder"), FVector::Dist(BirdAt, PodLaunchPos(C)) / 100.0) : TEXT(""), NumWhole());
}

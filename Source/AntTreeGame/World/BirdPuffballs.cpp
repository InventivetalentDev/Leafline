// The puffball (Game Off N2, docs/briefs/gameoff-new-features.md): ABirdSystem's puffball half. Puffballs grow on bird
// days once the Puffballs row is bought; the controlled ant bursts one and the bird leaves for the rest of the day. The
// rule runs in the bird's fixed steps (Advance -> AdvancePuffballs); the shape, the spore cloud and the sound only follow.
#include "World/BirdSystem.h"
#include "World/PuffballAvoid.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Tree/TreeActor.h"
#include "Tree/TreeField.h"
#include "Tree/LeafSet.h"
#include "World/WindSystem.h"
#include "World/DayDirector.h"
#include "World/FlySystem.h"
#include "Colony/LineSystem.h"
#include "Game/Upgrades.h"
#include "Game/LeaflineGameInstance.h"
#include "Audio/LeafSound.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Misc/Paths.h"

namespace
{
	/** What the walk-round reads (PublishPuffballs): each puffball's foot, its axis and how far ants keep off its axis. */
	struct FAvoidPuff
	{
		FVector Pos;
		FVector N;
		float Need;
	};
	TArray<FAvoidPuff> GAvoid;
	TWeakObjectPtr<const UWorld> GAvoidWorld;

	const TCHAR* StateName(EBirdState S)
	{
		switch (S)
		{
		case EBirdState::Circling: return TEXT("Circling");
		case EBirdState::Diving: return TEXT("Diving");
		case EBirdState::Away: return TEXT("Away");
		default: return TEXT("Off");
		}
	}

	/** The puffball grows upward: its axis leans from the bark's normal halfway toward straight up. */
	FVector PuffAxis(const FVector& Normal)
	{
		return (Normal + FVector::UpVector * 0.6f).GetSafeNormal();
	}

	/** A small per-vertex speckle (0..1) so the cap is not one flat tone. */
	float Speckle(int32 A, int32 B, float Look)
	{
		const uint32 H = HashCombine(GetTypeHash(A * 7349 + B * 191), GetTypeHash(int32(Look * 9973.f)));
		return float(H & 1023u) / 1023.f;
	}
}

bool LeafPuffballs::WalkRound(const UWorld* World, const FVector& Pos, const FVector& Forward, const FVector& Up, FVector& OutOffset, float& OutYaw)
{
	OutOffset = FVector::ZeroVector;
	OutYaw = 0.f;
	if (GAvoid.Num() == 0 || !World || GAvoidWorld.Get() != World) return false;
	bool bAny = false;
	for (const FAvoidPuff& P : GAvoid)
	{
		const FVector D = Pos - P.Pos;
		if (D.SizeSquared() > FMath::Square(P.Need + 60.f)) continue;
		// In the bark's plane at the puffball: how far ahead or behind it the ant is, and how far to one side.
		const FVector N = Up.GetSafeNormal();
		const FVector F = (Forward - N * FVector::DotProduct(Forward, N)).GetSafeNormal();
		if (F.IsNearlyZero()) continue;
		const FVector Dt = D - N * FVector::DotProduct(D, N);
		const float Along = FVector::DotProduct(Dt, F);
		const FVector SideV = Dt - F * Along;
		const float Side = SideV.Size();
		const float Window = P.Need + 30.f;
		if (Side >= P.Need || FMath::Abs(Along) >= Window) continue;
		// Passing on its right unless the ant is already to one side; the push eases in and out over the window (a cosine
		// bump), so the drawn path is an arc round the puffball and the ant turns along it.
		const FVector Right = FVector::CrossProduct(N, F).GetSafeNormal();
		const FVector S = Side > 0.5f ? SideV / Side : Right;
		const float T = FMath::Abs(Along) / Window;
		const float W = 0.5f * (1.f + FMath::Cos(PI * T));
		const float Push = (P.Need - Side) * W;
		const float Slope = -(P.Need - Side) * 0.5f * PI / Window * FMath::Sin(PI * T) * FMath::Sign(Along);
		OutOffset += S * Push;
		OutYaw += (FVector::DotProduct(S, Right) >= 0.f ? 1.f : -1.f) * FMath::Atan(Slope);
		bAny = true;
	}
	return bAny;
}

void ABirdSystem::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GAvoidWorld.Get() == GetWorld())
	{
		GAvoid.Reset();
		GAvoidWorld = nullptr;
	}
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------------------------------------------------------------
// Sim

int32 ABirdSystem::PuffballLevel() const
{
	const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
	return GI ? GI->GetUpgradeLevel(ELeaflineUpgrade::Puffballs) : 0;
}

void ABirdSystem::PublishPuffballs() const
{
	GAvoid.Reset();
	GAvoidWorld = GetWorld();
	for (const FPuffball& P : Puffballs)
	{
		// A burst one stays on the bark as a flattened husk; the ants keep going round it.
		GAvoid.Add({ P.Pos, P.Normal, P.Diameter * (P.bBurst ? 0.54f : 0.5f) + Tuning.PuffballWalkRound });
	}
}

void ABirdSystem::GrowPuffballs(bool bForce)
{
	Puffballs.Reset();
	PuffballsBurst = 0;
	BurstRequest = INDEX_NONE;
	BurstRequestBy = nullptr;
	bBurstByCommand = false;
	++PuffSetSerial;
	PublishPuffballs();
	const int32 Level = PuffballLevel();
	if (!bForce)
	{
		// Level 0 or the switch off: nothing grows and nothing is logged (the game without puffballs).
		if (!ArePuffballsOn() || Level < 1) return;
		if (!bActiveToday)
		{
			UE_LOG(LogLeafline, Log, TEXT("Puffballs: day %d, none grow (no bird today)"), Day);
			return;
		}
	}
	if (!Tree || !Tree->GetField().IsValid()) return;
	const double StartTime = FPlatformTime::Seconds();
	const FTreeField& Field = Tree->GetField();
	const FLeafSet& Leaves = Tree->GetLeaves();
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	// Boughs the colony has cut on: a bitten leaf on the bough or one of its twigs, or a line's bough (yesterday's, which
	// the bird watches; today's lines are not laid yet).
	TSet<int32> CutOn;
	for (int32 i = 0; i < Leaves.Num(); ++i)
	{
		const FTreeLeaf& L = Leaves.Get(i);
		if (L.Bites == 0) continue;
		const int32 B = BoughOf(Tree, L.Branch);
		if (B != INDEX_NONE) CutOn.Add(B);
	}
	for (const FHuntBough& H : HuntBoughs) CutOn.Add(H.Bough);
	// Where the colony works: from a little under the lowest leaf it can still cut to PuffballBandHeight above it, so a
	// scout can reach one on its day (the crown goes on for a few hundred metres).
	double LowZ = TNumericLimits<double>::Max();
	for (int32 i = 0; i < Leaves.Num(); ++i)
	{
		if (Leaves.Get(i).CanCut()) LowZ = FMath::Min(LowZ, (double)Leaves.Get(i).Base.Z);
	}
	if (LowZ == TNumericLimits<double>::Max()) LowZ = Field.GroundZ;
	const double BandLo = LowZ - 500.0, BandHi = LowZ + FMath::Max(Tuning.PuffballBandHeight, 0.f);
	TArray<int32> Cands;
	int32 Boughs = 0, OutOfBand = 0;
	for (int32 b = 0; b < Br.Num(); ++b)
	{
		const FTreeBranch& B = Br[b];
		if (B.Level != 2) continue;
		++Boughs;
		if (B.bStub || B.Samples.Num() < 3 || B.SampleRadius.Num() != B.Samples.Num() || B.SampleDist.Num() != B.Samples.Num()) continue;
		const double MidZ = B.Samples[B.Samples.Num() / 2].Z;
		if (MidZ < BandLo || MidZ > BandHi)
		{
			++OutOfBand;
			continue;
		}
		if (!CutOn.Contains(b)) Cands.Add(b);
	}
	// Their own stream (never the bird's, the wind's or the tree's): the same tree and day always give the same puffballs.
	FRandomStream R((int32)(HashCombine(GetTypeHash(Seed), GetTypeHash(Day * 6007 + 1777)) & 0x7fffffff));
	const int32 Lo = FMath::Max(Tuning.PuffballsMin, 0);
	const int32 Want = R.RandRange(Lo, FMath::Max(Tuning.PuffballsMax, Lo));
	for (int32 i = Cands.Num() - 1; i > 0; --i) Cands.Swap(i, R.RandRange(0, i));
	const float DiaLo = FMath::Max(Tuning.PuffballDiameterMin, 2.f);
	const float DiaHi = FMath::Max(Tuning.PuffballDiameterMax, DiaLo);
	int32 Tried = 0, Thin = 0, Steep = 0, NoProject = 0, Elsewhere = 0, Under = 0, NearBranch = 0, NearLeaf = 0;
	for (int32 c = 0; c < Cands.Num() && Puffballs.Num() < Want; ++c)
	{
		const int32 b = Cands[c];
		const FTreeBranch& B = Br[b];
		const int32 NS = B.Samples.Num();
		for (int32 Attempt = 0; Attempt < 4; ++Attempt)
		{
			// The same draws on every attempt, so a rejected spot never moves the next bough's.
			const double S = B.Length() * R.FRandRange(0.2f, 0.75f);
			const float Dia = R.FRandRange(DiaLo, DiaHi);
			const float Look = R.FRand();
			++Tried;
			int32 Seg = 0;
			while (Seg < NS - 2 && B.SampleDist[Seg + 1] < S) ++Seg;
			const double D0 = B.SampleDist[Seg], D1 = B.SampleDist[Seg + 1];
			const double A = D1 > D0 ? FMath::Clamp((S - D0) / (D1 - D0), 0.0, 1.0) : 0.0;
			const FVector C = FMath::Lerp(B.Samples[Seg], B.Samples[Seg + 1], A);
			const float RingR = FMath::Lerp(B.SampleRadius[Seg], B.SampleRadius[Seg + 1], (float)A);
			const FVector T = (B.Samples[Seg + 1] - B.Samples[Seg]).GetSafeNormal();
			if (RingR < Tuning.PuffballMinBoughRadius) { ++Thin; continue; }
			// A bough that climbs steeply has no upper side to speak of.
			if (T.IsNearlyZero() || FMath::Abs(T.Z) > 0.8f) { ++Steep; continue; }
			const FVector U = (FVector::UpVector - T * T.Z).GetSafeNormal();
			FVector Q = C + U * (RingR + 20.0), N;
			if (!Field.Project(Q, N, 0.0)) { ++NoProject; continue; }
			// On this bough's own bark, not slid onto a twig, another branch or the ground.
			int32 Nearest = INDEX_NONE;
			Field.Distance(Q, &Nearest);
			if (Nearest != b || FVector::DistSquared(Q, C + U * RingR) > FMath::Square(0.25 * RingR + 30.0)) { ++Elsewhere; continue; }
			if (N.Z < Tuning.PuffballMinUp) { ++Under; continue; }
			// Clear of every other branch (its twigs' junctions) and of the leaves growing on the bough itself.
			const double Clear = Tuning.PuffballClear + Dia;
			bool bNear = false;
			for (int32 o = 0; o < Br.Num() && !bNear; ++o)
			{
				if (o == b) continue;
				const FTreeBranch& O = Br[o];
				if (!O.Bounds.IsValid || O.Bounds.ComputeSquaredDistanceToPoint(Q) > Clear * Clear) continue;
				if (Field.BranchDistance(o, Q) < Clear) bNear = true;
			}
			if (bNear) { ++NearBranch; continue; }
			bool bLeaf = false;
			if (const TArray<int32>* OnBough = Leaves.LeavesOnBranch(b))
			{
				for (int32 li : *OnBough)
				{
					const FTreeLeaf& L = Leaves.Get(li);
					if (FVector::DistSquared(L.Base, Q) < Clear * Clear || FVector::DistSquared(L.Origin, Q) < Clear * Clear) { bLeaf = true; break; }
				}
			}
			if (bLeaf) { ++NearLeaf; continue; }
			FPuffball& P = Puffballs.AddDefaulted_GetRef();
			P.Pos = Q;
			P.Normal = N;
			P.Along = (T - N * FVector::DotProduct(T, N)).GetSafeNormal();
			P.Diameter = Dia;
			P.Bough = b;
			P.Look = Look;
			break;
		}
	}
	FString List;
	for (int32 i = 0; i < Puffballs.Num(); ++i)
	{
		const FPuffball& P = Puffballs[i];
		List += FString::Printf(TEXT("%s%d on bough %d at %s (%.0f cm, %.0f m up, normal z %.2f, exposure %.2f)"), i ? TEXT("; ") : TEXT(""), i, P.Bough,
			*P.Pos.ToCompactString(), P.Diameter, (P.Pos.Z - Field.GroundZ) / 100.0, P.Normal.Z, Wind ? Wind->GetExposure(P.Pos, P.Normal) : 0.f);
	}
	UE_LOG(LogLeafline, Log, TEXT("Puffballs: day %d, %d grow (%d wanted%s), on boughs the colony has not cut on between %.0f and %.0f m up (%d of %d boughs; %d outside that band), %.1f ms: %s"),
		Day, Puffballs.Num(), Want, bForce ? TEXT(", Leaf.Puffballs grow") : TEXT(""), (BandLo - Field.GroundZ) / 100.0, (BandHi - Field.GroundZ) / 100.0,
		Cands.Num(), Boughs, OutOfBand, (FPlatformTime::Seconds() - StartTime) * 1000.0, Puffballs.Num() ? *List : TEXT("none"));
	if (Puffballs.Num() < Want)
	{
		UE_LOG(LogLeafline, Log, TEXT("Puffballs: %d spots tried: %d thin, %d steep, %d no projection, %d slid elsewhere, %d not on the upper side, %d near a branch, %d near a leaf"),
			Tried, Thin, Steep, NoProject, Elsewhere, Under, NearBranch, NearLeaf);
	}
	++PuffSetSerial;
	PublishPuffballs();
}

bool ABirdSystem::CanBurst(const AAntPawn* Ant) const
{
	// Only the ant the player walks: never a recruit, and never a scout walking home by itself (watched or not).
	if (!Ant || Ant->IsRecruit() || !Ant->IsPlayerControlled() || Ant->IsVanishing()) return false;
	if (Director && Director->IsWatchingReturning(Ant)) return false;
	const UAntMovementComponent* M = Ant->GetAntMovement();
	if (!M) return false;
	const EAntState S = M->GetState();
	return S != EAntState::Falling && S != EAntState::WalkingHome && S != EAntState::Returning;
}

int32 ABirdSystem::GetPuffballInReach(const AAntPawn* Ant) const
{
	if (Puffballs.Num() == 0 || !ArePuffballsOn() || !InShift() || !CanBurst(Ant)) return INDEX_NONE;
	const FVector At = Ant->GetAntMovement()->GetSurfacePosition();
	int32 Best = INDEX_NONE;
	double BestD = FMath::Square((double)Tuning.PuffballReach);
	for (int32 i = 0; i < Puffballs.Num(); ++i)
	{
		if (Puffballs[i].bBurst) continue;
		const double D = FVector::DistSquared(At, Puffballs[i].Pos);
		if (D <= BestD)
		{
			BestD = D;
			Best = i;
		}
	}
	return Best;
}

bool ABirdSystem::RequestBurst(AAntPawn* Ant)
{
	const int32 Index = GetPuffballInReach(Ant);
	if (Index == INDEX_NONE) return false;
	BurstRequest = Index;
	BurstRequestBy = Ant;
	bBurstByCommand = false;
	return true;
}

void ABirdSystem::DebugBurst(int32 Index)
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	BurstRequest = Index;
	BurstRequestBy = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	bBurstByCommand = true;
	UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballBurst %d: taken at the next fixed step (the bird is %s now)"), Index, StateName(State));
}

void ABirdSystem::DebugPlaceOnLine(int32 LineNumber, float Metres)
{
	const FColonyLine* Line = nullptr;
	if (Lines)
	{
		for (const FColonyLine& L : Lines->GetLines())
		{
			if (L.Number == LineNumber) Line = &L;
		}
	}
	if (!Line || Line->Route.Num() < 2 || !Tree)
	{
		UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballOnLine: no line %d today"), LineNumber);
		return;
	}
	const TArray<FTrailPoint>& R = Line->Route;
	double Run = 0.0;
	int32 k = 0;
	while (k + 1 < R.Num() - 1 && Run + FVector::Dist(R[k].Pos, R[k + 1].Pos) < Metres * 100.0)
	{
		Run += FVector::Dist(R[k].Pos, R[k + 1].Pos);
		++k;
	}
	FVector Q = R[k].Pos, N = R[k].Normal;
	if (!Tree->GetField().Project(Q, N, 0.0)) N = R[k].Normal;
	FPuffball& P = Puffballs.AddDefaulted_GetRef();
	P.Pos = Q;
	P.Normal = N;
	P.Along = ((R[k + 1].Pos - R[k].Pos) - N * FVector::DotProduct(R[k + 1].Pos - R[k].Pos, N)).GetSafeNormal();
	P.Diameter = 0.5f * (Tuning.PuffballDiameterMin + Tuning.PuffballDiameterMax);
	P.Bough = BoughOf(Tree, Line->CutBranch);
	P.Look = 0.37f;
	++PuffSetSerial;
	PublishPuffballs();
	UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballOnLine: puffball %d on line %d's route, %.1f m from the nest at %s (route point %d of %d)"),
		Puffballs.Num() - 1, LineNumber, Run / 100.0, *Q.ToCompactString(), k, R.Num());
}

void ABirdSystem::DebugGrowPuffballs(bool bForce)
{
	GrowPuffballs(bForce);
	if (Puffballs.Num() == 0)
	{
		UE_LOG(LogLeafline, Log, TEXT("Leaf.Puffballs grow: none (level %d, bPuffball %d, bird %s today)"), PuffballLevel(), Tuning.bPuffball ? 1 : 0,
			bActiveToday ? TEXT("out") : TEXT("not out"));
	}
}

void ABirdSystem::AdvancePuffballs()
{
	// The switch turned off mid-day (Leaf.Tune bird bPuffball False, or Leaf.Bird 0): today's puffballs go at once.
	if (!ArePuffballsOn())
	{
		if (Puffballs.Num() > 0)
		{
			UE_LOG(LogLeafline, Log, TEXT("Puffballs: switched off; today's %d puffballs are gone"), Puffballs.Num());
			Puffballs.Reset();
			++PuffSetSerial;
			PublishPuffballs();
		}
		BurstRequest = INDEX_NONE;
		BurstRequestBy = nullptr;
		return;
	}
	const bool bShift = InShift();
	if (BurstRequest != INDEX_NONE)
	{
		const int32 Index = BurstRequest;
		const bool bCommand = bBurstByCommand;
		AAntPawn* By = BurstRequestBy.Get();
		BurstRequest = INDEX_NONE;
		bBurstByCommand = false;
		BurstRequestBy = nullptr;
		if (!bShift)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Puffball: a burst is taken only during a shift"));
		}
		else if (!Puffballs.IsValidIndex(Index) || Puffballs[Index].bBurst)
		{
			UE_LOG(LogLeafline, Log, TEXT("Puffball: no whole puffball %d to burst"), Index);
		}
		else if (bCommand)
		{
			BurstPuffball(Index, By, TEXT("Leaf.PuffballBurst"));
		}
		// The cut button: still beside it at this step (a little slack for the frames between).
		else if (CanBurst(By) && FVector::Dist(By->GetAntMovement()->GetSurfacePosition(), Puffballs[Index].Pos) <= Tuning.PuffballReach + 30.f)
		{
			BurstPuffball(Index, By, TEXT("the cut button"));
		}
	}
	if (!bShift) return;
	// Walking into one bursts it. The controlled ant moves on the frame tick: its position is read as it is at this step.
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const AAntPawn* Mine = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	if (!CanBurst(Mine)) return;
	const FVector At = Mine->GetAntMovement()->GetSurfacePosition();
	for (int32 i = 0; i < Puffballs.Num(); ++i)
	{
		const FPuffball& P = Puffballs[i];
		if (!P.bBurst && FVector::DistSquared(At, P.Pos) < FMath::Square(P.Diameter * 0.5f + Tuning.PuffballContact))
		{
			BurstPuffball(i, Mine, TEXT("walked into it"));
		}
	}
}

void ABirdSystem::BurstPuffball(int32 Index, const AAntPawn* By, const TCHAR* How)
{
	FPuffball& P = Puffballs[Index];
	P.bBurst = true;
	++PuffballsBurst;
	++PuffBurstSerial;
	PublishPuffballs();
	UE_LOG(LogLeafline, Log, TEXT("Puffball: %s bursts puffball %d (%s) on bough %d at %s; its spores drift downwind (wind %.2f)"),
		By ? *Describe(By) : TEXT("the console"), Index, How, P.Bough, *P.Pos.ToCompactString(), Wind ? Wind->GetStrength() : 0.f);
	LeaveForDay(Index);
	// Flies (N3) within reach of the cloud scatter as if walked into.
	if (AFlySystem* Flies = AFlySystem::Get(this)) Flies->ScatterNear(P.Pos, Tuning.PuffballFlyRadius, TEXT("the puffball's spores"));
}

void ABirdSystem::LeaveForDay(int32 Puffball)
{
	const EBirdState Was = State;
	if (!bActiveToday || Was == EBirdState::Off)
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird: not out (%s); puffball %d changes nothing for it"), !Tuning.bBird ? TEXT("Leaf.Bird 0") : TEXT("not a bird day, or the shift is over"), Puffball);
		return;
	}
	if (bGoneForDay)
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird: already gone for the day; puffball %d changes nothing"), Puffball);
		return;
	}
	const FString What = Was == EBirdState::Diving
		? FString::Printf(TEXT("diving at %s"), TargetBait != INDEX_NONE ? TEXT("the dropped piece") : *Describe(Target.Get()))
		: Was == EBirdState::Circling ? FString(TEXT("circling")) : FString(TEXT("away after a pass"));
	const int32 Unused = SwoopsLeft;
	// It breaks off whatever it is doing: a dive pulls back out the way it came (BreakSerial), a circle flies off. Nothing
	// hits it and it hits nothing; it simply leaves.
	if (Was == EBirdState::Diving) ++BreakSerial;
	GoneFrom = Was;
	bGoneForDay = true;
	SwoopsLeft = 0;
	State = EBirdState::Away;
	StateTime = 0.0;
	AwayFor = 1e9;
	Target = nullptr;
	TargetBait = INDEX_NONE;
	UE_LOG(LogLeafline, Log, TEXT("Bird: puffball %d burst while the bird was %s (state %s): it breaks off and leaves for the rest of the day (%d swoops made today, %d left unused)"),
		Puffball, *What, StateName(Was), Swoops, Unused);
}

bool ABirdSystem::GetPuffball(int32 Index, FVector& OutPos, FVector& OutNormal, FVector& OutAlong, float& OutDiameter, bool& bOutBurst) const
{
	if (!Puffballs.IsValidIndex(Index)) return false;
	const FPuffball& P = Puffballs[Index];
	OutPos = P.Pos;
	OutNormal = P.Normal;
	OutAlong = P.Along;
	OutDiameter = P.Diameter;
	bOutBurst = P.bBurst;
	return true;
}

void ABirdSystem::LogPuffballs() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const AAntPawn* Mine = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	const FVector At = Mine && Mine->GetAntMovement() ? Mine->GetAntMovement()->GetSurfacePosition() : FVector::ZeroVector;
	UE_LOG(LogLeafline, Log, TEXT("Puffballs: day %d, level %d, bPuffball %d, %d today, %d burst; the bird %s%s; in reach of the controlled ant: %d"),
		Day, PuffballLevel(), Tuning.bPuffball ? 1 : 0, Puffballs.Num(), PuffballsBurst, StateName(State),
		bGoneForDay ? *FString::Printf(TEXT(", gone for the day (it was %s)"), StateName(GoneFrom)) : TEXT(""), GetPuffballInReach(Mine));
	for (int32 i = 0; i < Puffballs.Num(); ++i)
	{
		const FPuffball& P = Puffballs[i];
		UE_LOG(LogLeafline, Log, TEXT("  puffball %d: bough %d at %s, %.1f cm, normal z %.2f, exposure %.2f, %s, %.1f m from the controlled ant"),
			i, P.Bough, *P.Pos.ToCompactString(), P.Diameter, P.Normal.Z, Wind ? Wind->GetExposure(P.Pos, P.Normal) : 0.f,
			P.bBurst ? TEXT("burst") : TEXT("whole"), Mine ? FVector::Dist(At, P.Pos) / 100.0 : -1.0);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Visible: the puffballs (one section), the spore cloud and the pop

void ABirdSystem::BuildPuffballMesh()
{
	if (!PuffballMesh) return;
	if (Puffballs.Num() == 0)
	{
		PuffballMesh->ClearAllMeshSections();
		PuffballMesh->SetVisibility(false);
		return;
	}
	constexpr int32 Segs = 18;
	TArray<FVector> V;
	TArray<int32> Tri;
	TArray<FVector> Nrm;
	TArray<FLinearColor> Col;
	struct FRing { float R; float H; float Pore; float Top; };
	TArray<FRing> Rings;
	for (const FPuffball& P : Puffballs)
	{
		// Collapse after a burst (0 whole .. 1 spent): the cap sinks and wrinkles, the pore opens, the colour browns.
		const float K = P.bBurst ? FMath::SmoothStep(0.f, 0.35f, FMath::Max(P.VisBurst, 0.f)) : 0.f;
		const float Dia = P.Diameter;
		const float Rad = Dia * 0.5f * (1.f + 0.08f * K);
		const float Foot = FMath::Max(Tuning.PuffballFoot, 0.f) * Dia;
		const float A = 0.5f * FMath::Max(Tuning.PuffballSquash, 0.2f) * Dia * (1.f - 0.5f * K); // the body's half height
		const float Hc = Foot + A;
		const float Top = Hc + A;
		// The profile, foot to pore (radius, height along the axis, pore share, top share).
		Rings.Reset();
		Rings.Add({ 0.46f * Rad, -1.5f, 0.f, 0.f });  // sunk a little into the bark
		Rings.Add({ 0.42f * Rad, 0.f, 0.f, 0.f });
		Rings.Add({ 0.35f * Rad, Foot * 0.6f, 0.f, 0.f });
		const float Th0 = FMath::Asin(0.4f), Th1 = PI - 0.32f;
		constexpr int32 Body = 11;
		for (int32 k = 0; k <= Body; ++k)
		{
			const float Th = FMath::Lerp(Th0, Th1, float(k) / Body);
			const float H = Hc - A * FMath::Cos(Th);
			Rings.Add({ Rad * FMath::Sin(Th), H, 0.f, FMath::Clamp((H - Hc) / A, 0.f, 1.f) });
		}
		const float Lip = FMath::Lerp(0.16f, 0.30f, K) * Rad;
		Rings.Add({ Lip, Top - 0.02f * A, 0.25f, 1.f });
		Rings.Add({ Lip * 0.62f, Top - 0.12f * A, 1.f, 1.f });
		Rings.Add({ Lip * 0.42f, Top - 0.38f * A, 1.f, 1.f });
		Rings.Add({ 0.f, Top - 0.42f * A, 1.f, 1.f });
		const int32 NR = Rings.Num();
		const FVector Ax = PuffAxis(P.Normal);
		FVector X = (P.Along - Ax * FVector::DotProduct(P.Along, Ax)).GetSafeNormal();
		if (X.IsNearlyZero()) X = FVector::CrossProduct(Ax, FVector::RightVector).GetSafeNormal();
		const FVector Y = FVector::CrossProduct(Ax, X);
		const int32 Base = V.Num();
		for (int32 r = 0; r < NR; ++r)
		{
			// The profile's slope gives the normal in the profile plane: (radial, axial), on the side the triangles face
			// (outward on the body, up over the lip, toward the axis down in the pore).
			const FRing& Ra = Rings[FMath::Max(r - 1, 0)];
			const FRing& Rb = Rings[FMath::Min(r + 1, NR - 1)];
			FVector2D Prof(Rb.H - Ra.H, -(Rb.R - Ra.R));
			Prof.Normalize();
			const bool bBody = r >= 3 && r < 3 + Body + 1;
			for (int32 s = 0; s < Segs; ++s)
			{
				const float Phi = 2.f * PI * s / Segs;
				const FVector Dir = X * FMath::Cos(Phi) + Y * FMath::Sin(Phi);
				// Not a perfect circle: a gentle lobing per puffball, and wrinkles once spent.
				float Wob = 1.f;
				if (bBody)
				{
					const float Sin = FMath::Sin(PI * (r - 3) / Body);
					Wob += Sin * (0.035f * FMath::Sin(3.f * Phi + 6.f * P.Look) + 0.02f * FMath::Sin(5.f * Phi + 11.f * P.Look));
					Wob -= K * Rings[r].Top * 0.10f * FMath::Abs(FMath::Sin(4.f * Phi + 9.f * P.Look));
				}
				V.Add(P.Pos + Dir * (Rings[r].R * Wob) + Ax * Rings[r].H);
				Nrm.Add((Dir * Prof.X + Ax * Prof.Y).GetSafeNormal());
				const float Sp = Speckle(r, s, P.Look);
				FLinearColor C = r < 3 ? Tuning.PuffballColor * 0.82f : FMath::Lerp(Tuning.PuffballColor, Tuning.PuffballTopColor, FMath::Square(Rings[r].Top));
				C = C * (0.94f + 0.12f * Sp);
				C = FMath::Lerp(C, Tuning.PuffballPoreColor, Rings[r].Pore);
				C = FMath::Lerp(C, Tuning.PuffballSpentColor, K * (1.f - Rings[r].Pore));
				C.A = 1.f;
				Col.Add(C);
			}
		}
		for (int32 r = 0; r + 1 < NR; ++r)
		{
			for (int32 s = 0; s < Segs; ++s)
			{
				const int32 A0 = Base + r * Segs + s, A1 = Base + r * Segs + (s + 1) % Segs;
				const int32 B0 = A0 + Segs, B1 = A1 + Segs;
				Tri.Append({ A0, B0, A1, A1, B0, B1 });
			}
		}
	}
	PuffballMesh->CreateMeshSection_LinearColor(0, V, Tri, Nrm, {}, {}, {}, {}, Col, {}, false, false);
	if (PuffballMaterial) PuffballMesh->SetMaterial(0, PuffballMaterial);
	PuffballMesh->SetVisibility(true);
}

void ABirdSystem::UpdatePuffballVisual(float Dt)
{
	bool bRebuild = VisPuffSetSerial != PuffSetSerial;
	if (bRebuild)
	{
		VisPuffSetSerial = PuffSetSerial;
		VisPuffBurstSerial = PuffBurstSerial;
		Spores.Reset();
	}
	if (PuffBurstSerial != VisPuffBurstSerial)
	{
		// Newly burst: the pop and a cloud of spores out of the pore (as often as bursts happened, even if several steps
		// ran in this frame).
		VisPuffBurstSerial = PuffBurstSerial;
		for (FPuffball& P : Puffballs)
		{
			if (!P.bBurst || P.VisBurst >= 0.f) continue;
			P.VisBurst = 0.f;
			const FVector Ax = PuffAxis(P.Normal);
			const FVector Pore = P.Pos + Ax * (P.Diameter * (FMath::Max(Tuning.PuffballFoot, 0.f) + FMath::Max(Tuning.PuffballSquash, 0.2f)));
			static const bool bHavePop = FPaths::FileExists(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Leafline/AudioRaw/puffball_pop.wavraw")));
			LeafSound::PlayAt(this, bHavePop ? TEXT("puffball_pop") : TEXT("pickup"), Pore, Tuning.PopVolume);
			SporeRand.Initialize(int32(P.Look * 100000.f) + Day * 31);
			const FVector X = FVector::CrossProduct(Ax, FVector::RightVector).GetSafeNormal();
			const FVector Y = FVector::CrossProduct(Ax, X);
			const float Scale = P.Diameter / 12.f;
			for (int32 i = 0; i < FMath::Max(Tuning.SporePuffs, 0); ++i)
			{
				FSpore& S = Spores.AddDefaulted_GetRef();
				const float Phi = SporeRand.FRandRange(0.f, 2.f * PI);
				const FVector Side = X * FMath::Cos(Phi) + Y * FMath::Sin(Phi);
				S.Pos = Pore + Side * SporeRand.FRandRange(0.f, 2.f) * Scale;
				// A jet up out of the pore, spreading; the slow ones hang back and make the cloud's body.
				S.Vel = Ax * SporeRand.FRandRange(40.f, 150.f) * Scale + Side * SporeRand.FRandRange(5.f, 45.f) * Scale;
				S.Life = FMath::Max(Tuning.SporeSeconds, 0.5f) * SporeRand.FRandRange(0.55f, 1.f);
				S.Size0 = SporeRand.FRandRange(2.f, 4.f) * Scale;
				S.Size1 = SporeRand.FRandRange(16.f, 36.f) * Scale;
				S.Shade = SporeRand.FRandRange(0.8f, 1.25f);
				S.Alpha = SporeRand.FRandRange(0.7f, 1.f);
			}
		}
	}
	for (FPuffball& P : Puffballs)
	{
		if (P.VisBurst < 0.f) continue;
		const bool bCollapsing = P.VisBurst < 0.4f;
		P.VisBurst += Dt;
		bRebuild |= bCollapsing;
	}
	if (bRebuild) BuildPuffballMesh();
	UpdateSpores(Dt);
}

void ABirdSystem::UpdateSpores(float Dt)
{
	if (!SporeMesh) return;
	if (Spores.Num() == 0)
	{
		if (SporeMesh->GetNumSections() > 0) SporeMesh->ClearAllMeshSections();
		return;
	}
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return;
	const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
	const FVector CamRight = FRotationMatrix(CamRot).GetUnitAxis(EAxis::Y), CamUp = FRotationMatrix(CamRot).GetUnitAxis(EAxis::Z);
	const FVector WindDir = Wind ? Wind->GetDirection().GetSafeNormal() : FVector::ForwardVector;
	const float Drift = Tuning.SporeDrift + Tuning.SporeDriftWind * (Wind ? Wind->GetStrength() : 0.f);
	const FVector Goal = WindDir * Drift + FVector(0.f, 0.f, 6.f);
	const float Ease = 1.f - FMath::Exp(-1.6f * Dt);
	TArray<FVector> V;
	TArray<int32> Tri;
	TArray<FVector> Nrm;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Col;
	for (int32 i = Spores.Num() - 1; i >= 0; --i)
	{
		FSpore& S = Spores[i];
		S.Age += Dt;
		if (S.Age >= S.Life)
		{
			Spores.RemoveAtSwap(i);
			continue;
		}
		S.Vel = FMath::Lerp(S.Vel, Goal, Ease);
		S.Pos += S.Vel * Dt;
		const float T = S.Age / S.Life;
		const float Size = FMath::Lerp(S.Size0, S.Size1, 1.f - FMath::Square(1.f - T));
		const float Alpha = Tuning.SporeColor.A * S.Alpha * FMath::Clamp(T / 0.06f, 0.f, 1.f) * FMath::Pow(1.f - T, 1.5f);
		// Three nested soft quads: one quad of M_Exposure has a firm rim (the wind cues' dust does the same).
		for (int32 q = 0; q < 3; ++q)
		{
			const float Sz = Size * (1.f - 0.3f * q);
			const int32 B = V.Num();
			// The fly specks' corner order (FlySystem's AddQuad), so the quads face the camera.
			V.Append({ S.Pos + CamRight * Sz - CamUp * Sz, S.Pos - CamRight * Sz - CamUp * Sz, S.Pos + CamRight * Sz + CamUp * Sz, S.Pos - CamRight * Sz + CamUp * Sz });
			UV.Append({ FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) });
			const FVector Back = FVector::CrossProduct(CamUp, CamRight);
			Nrm.Append({ Back, Back, Back, Back });
			FLinearColor C = Tuning.SporeColor * S.Shade;
			C.A = Alpha * 0.45f;
			Col.Append({ C, C, C, C });
			Tri.Append({ B, B + 2, B + 1, B + 1, B + 2, B + 3 });
		}
	}
	if (V.Num() == 0)
	{
		SporeMesh->ClearAllMeshSections();
		return;
	}
	SporeMesh->CreateMeshSection_LinearColor(0, V, Tri, Nrm, UV, {}, {}, {}, Col, {}, false, false);
	if (SporeMaterial) SporeMesh->SetMaterial(0, SporeMaterial);
}

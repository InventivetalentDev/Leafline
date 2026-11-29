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
#include "Audio/LeaflineAudioSubsystem.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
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
	/** The side each drawn ant passes each puffball on (+1 its right, -1 its left), kept from its approach until it has
	 *  passed (display only). Keyed by the ant's movement component and the puffball's index. */
	TMap<TPair<const void*, int32>, float> GWalkSide;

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

	/** The wind map's ring round a puffball's foot, laid on the bark (boughs curve too much for a flat ring): Segs points
	 *  on each edge, each projected onto the walking field Lift cm out. Computed once when the puffball grows. */
	void LayRing(const FTreeField& Field, const FVector& Pos, const FVector& Normal, float Inner, float Outer, float Lift,
		TArray<FVector>& OutIn, TArray<FVector>& OutOut)
	{
		constexpr int32 Segs = 28;
		OutIn.Reset(Segs);
		OutOut.Reset(Segs);
		FVector U = FVector::CrossProduct(Normal, FVector::UpVector);
		if (U.SizeSquared() < 1e-4) U = FVector::CrossProduct(Normal, FVector::ForwardVector);
		U.Normalize();
		const FVector V = FVector::CrossProduct(Normal, U);
		for (int32 j = 0; j < Segs; ++j)
		{
			const double A = 2.0 * PI * j / Segs;
			const FVector Dir = U * FMath::Cos(A) + V * FMath::Sin(A);
			for (int32 e = 0; e < 2; ++e)
			{
				FVector Q = Pos + Dir * (e ? Outer : Inner) + Normal * Lift, N;
				if (!Field.Project(Q, N, Lift)) Q = Pos + Dir * (e ? Outer : Inner) + Normal * Lift;
				(e ? OutOut : OutIn).Add(Q);
			}
		}
	}

	/** A small per-vertex speckle (0..1) so the cap is not one flat tone. */
	float Speckle(int32 A, int32 B, float Look)
	{
		const uint32 H = HashCombine(GetTypeHash(A * 7349 + B * 191), GetTypeHash(int32(Look * 9973.f)));
		return float(H & 1023u) / 1023.f;
	}
}

bool LeafPuffballs::WalkRound(const UWorld* World, const void* Key, const FVector& Pos, const FVector& Forward, const FVector& Up,
	FVector& OutOffset, float& OutYaw)
{
	OutOffset = FVector::ZeroVector;
	OutYaw = 0.f;
	if (GAvoid.Num() == 0 || !World || GAvoidWorld.Get() != World) return false;
	// In the bark's plane at the ant: ahead along its heading, and across it (positive on its right).
	const FVector N = Up.GetSafeNormal();
	const FVector F = (Forward - N * FVector::DotProduct(Forward, N)).GetSafeNormal();
	if (F.IsNearlyZero()) return false;
	const FVector Right = FVector::CrossProduct(N, F).GetSafeNormal();
	bool bAny = false;
	for (int32 i = 0; i < GAvoid.Num(); ++i)
	{
		const FAvoidPuff& P = GAvoid[i];
		const TPair<const void*, int32> SideKey(Key, i);
		float* Kept = GWalkSide.Num() > 0 ? GWalkSide.Find(SideKey) : nullptr;
		const FVector D = Pos - P.Pos;
		const FVector Dt = D - N * FVector::DotProduct(D, N);
		const float Along = FVector::DotProduct(Dt, F);
		const float Lat = FVector::DotProduct(Dt, Right);
		const float Window = P.Need + 30.f;
		if (FMath::Abs(Along) >= Window || FMath::Abs(Lat) >= P.Need + 30.f || D.SizeSquared() > FMath::Square(P.Need + 90.f))
		{
			if (Kept) GWalkSide.Remove(SideKey);
			continue;
		}
		// The side is chosen once, on the approach (the side the ant is on, its right when dead on), and kept until it has
		// passed, so the drawn ant never flips across the puffball when its route crosses the axis. The push eases in and
		// out over the window (a cosine bump): the drawn path is an arc round the puffball and the ant turns along it.
		const float Sgn = Kept ? *Kept : (Lat < -0.5f ? -1.f : 1.f);
		if (!Kept) GWalkSide.Add(SideKey, Sgn);
		const float OnSide = Sgn * Lat;
		if (OnSide >= P.Need) continue;
		const float T = FMath::Abs(Along) / Window;
		const float W = 0.5f * (1.f + FMath::Cos(PI * T));
		const float Push = (P.Need - OnSide) * W;
		const float Slope = -(P.Need - OnSide) * 0.5f * PI / Window * FMath::Sin(PI * T) * FMath::Sign(Along);
		OutOffset += Right * (Sgn * Push);
		OutYaw += Sgn * FMath::Atan(Slope);
		bAny = true;
	}
	return bAny;
}

void ABirdSystem::EndPlay(const EEndPlayReason::Type Reason)
{
	EndAimSlowNow(TEXT("the world ending"));
	if (GAvoidWorld.Get() == GetWorld())
	{
		GAvoid.Reset();
		GWalkSide.Reset();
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
		// N2b: one an ant holds, or one fired, is not on the bark. Kept as a far-off entry so indices stay the same.
		if (P.bCarried || P.bFired)
		{
			GAvoid.Add({ FVector(0, 0, -1e7), FVector::UpVector, 0.f });
			continue;
		}
		// A burst one stays on the bark as a flattened husk; the ants keep going round it.
		GAvoid.Add({ P.Pos, P.Normal, P.Diameter * (P.bBurst ? 0.54f : 0.5f) + Tuning.PuffballWalkRound });
	}
}

void ABirdSystem::GrowPuffballs(bool bForce)
{
	Puffballs.Reset();
	GWalkSide.Reset();
	PuffballsBurst = 0;
	BurstRequest = INDEX_NONE;
	bLatePuffballDue = false;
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
	bLatePuffballDue = false;
	if (Tuning.bPuffballNearWork)
	{
		// O3: where the colony works. Yesterday's trails (same tree: a move drops them): their bark, and the far end of
		// each (the end higher up: its leaf patch) for the height band; without them, the colony's cuts on this tree.
		TArray<FVector> Trail;
		TArray<double> WorkZ;
		const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
		if (GI && GI->GetYesterdayDay() == Day - 1)
		{
			for (const FSavedTrail& T : GI->GetYesterdayTrails())
			{
				if (T.Points.Num() < 2) continue;
				for (int32 k = 0; k < T.Points.Num(); k += 3) Trail.Add(T.Points[k]);
				Trail.Add(T.Points.Last());
				WorkZ.Add(FMath::Max(T.Points[0].Z, T.Points.Last().Z));
			}
		}
		// N2c (bPuffballInSight): today's laid lines count as trail too (none at dawn; Leaf.Puffballs grow after lines).
		if (Tuning.bPuffballInSight && Lines)
		{
			for (const FColonyLine& L : Lines->GetLines())
			{
				for (int32 k = 0; k < L.Route.Num(); k += 3) Trail.Add(L.Route[k].Pos);
			}
		}
		const TCHAR* From = TEXT("yesterday's trails");
		if (WorkZ.Num() == 0)
		{
			From = TEXT("the colony's cuts on this tree");
			for (int32 i = 0; i < Leaves.Num(); ++i)
			{
				if (Leaves.Get(i).Bites > 0) WorkZ.Add(Leaves.Get(i).Base.Z);
			}
		}
		if (WorkZ.Num() == 0) From = TEXT("no work yet: the lowest leaves");
		FRandomStream R((int32)(HashCombine(GetTypeHash(Seed), GetTypeHash(Day * 6007 + 1777)) & 0x7fffffff));
		const int32 Lo = FMath::Max(Tuning.PuffballsMin, 0);
		const int32 Want = R.RandRange(Lo, FMath::Max(Tuning.PuffballsMax, Lo));
		// No trail to grow beside yet: one fewer now (at least one, for the pointer), one more by today's first line.
		const bool bLate = Trail.Num() == 0 && Want > 0;
		const int32 Now = bLate ? FMath::Clamp(FMath::Min(Want, FMath::Max(Tuning.PuffballsMax, 1) - 1), 1, Want) : Want;
		UE_LOG(LogLeafline, Log, TEXT("Puffballs: day %d, %d wanted%s; work heights from %s (%d), %d trail points"), Day, Want,
			bForce ? TEXT(" (Leaf.Puffballs grow)") : TEXT(""), From, WorkZ.Num(), Trail.Num());
		GrowNearWork(Now, Trail, WorkZ, R, false);
		bLatePuffballDue = bLate;
		if (bLatePuffballDue) UE_LOG(LogLeafline, Log, TEXT("Puffballs: day %d, no trail at dawn: %d grew now, one more grows near today's first line"), Day, Puffballs.Num());
		UE_LOG(LogLeafline, Log, TEXT("Puffballs: day %d placed in %.1f ms"), Day, (FPlatformTime::Seconds() - StartTime) * 1000.0);
		++PuffSetSerial;
		PublishPuffballs();
		return;
	}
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
	// Uncut boughs in the band first (shuffled below); then, should those leave fewer spots than wanted (on a kept tree a
	// partly cut leaf can hold the band round boughs the bites already exclude), the uncut boughs outside it, nearest
	// to the band first.
	TArray<int32> Cands;
	TArray<TPair<double, int32>> Outside;
	int32 Boughs = 0;
	for (int32 b = 0; b < Br.Num(); ++b)
	{
		const FTreeBranch& B = Br[b];
		if (B.Level != 2) continue;
		++Boughs;
		if (B.bStub || B.Samples.Num() < 3 || B.SampleRadius.Num() != B.Samples.Num() || B.SampleDist.Num() != B.Samples.Num()) continue;
		if (CutOn.Contains(b)) continue;
		const double MidZ = B.Samples[B.Samples.Num() / 2].Z;
		if (MidZ < BandLo || MidZ > BandHi) Outside.Add({ MidZ < BandLo ? BandLo - MidZ : MidZ - BandHi, b });
		else Cands.Add(b);
	}
	const int32 InBand = Cands.Num();
	Outside.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); });
	// Their own stream (never the bird's, the wind's or the tree's): the same tree and day always give the same puffballs.
	FRandomStream R((int32)(HashCombine(GetTypeHash(Seed), GetTypeHash(Day * 6007 + 1777)) & 0x7fffffff));
	const int32 Lo = FMath::Max(Tuning.PuffballsMin, 0);
	const int32 Want = R.RandRange(Lo, FMath::Max(Tuning.PuffballsMax, Lo));
	for (int32 i = Cands.Num() - 1; i > 0; --i) Cands.Swap(i, R.RandRange(0, i));
	for (const TPair<double, int32>& O : Outside) Cands.Add(O.Value);
	int32 FromOutside = 0;
	double FarthestOutside = 0.0;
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
			LayRing(Field, P.Pos, P.Normal, Dia * Tuning.PuffballMapRingInner, Dia * Tuning.PuffballMapRingOuter, 1.2f, P.RingIn, P.RingOut);
			if (c >= InBand)
			{
				++FromOutside;
				FarthestOutside = FMath::Max(FarthestOutside, Outside[c - InBand].Key);
			}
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
	UE_LOG(LogLeafline, Log, TEXT("Puffballs: day %d, %d grow (%d wanted%s), on boughs the colony has not cut on between %.0f and %.0f m up (%d of %d boughs; %d uncut ones outside that band)%s, %.1f ms: %s"),
		Day, Puffballs.Num(), Want, bForce ? TEXT(", Leaf.Puffballs grow") : TEXT(""), (BandLo - Field.GroundZ) / 100.0, (BandHi - Field.GroundZ) / 100.0,
		InBand, Boughs, Outside.Num(),
		FromOutside ? *FString::Printf(TEXT("; %d of them outside the band, up to %.0f m from it"), FromOutside, FarthestOutside / 100.0) : TEXT(""),
		(FPlatformTime::Seconds() - StartTime) * 1000.0, Puffballs.Num() ? *List : TEXT("none"));
	if (Puffballs.Num() < FMath::Min(Want, 2))
	{
		UE_LOG(LogLeafline, Warning, TEXT("Puffballs: day %d, only %d grew (wanted %d) on %d uncut boughs in all"), Day, Puffballs.Num(), Want, InBand + Outside.Num());
	}
	if (Puffballs.Num() < Want)
	{
		UE_LOG(LogLeafline, Log, TEXT("Puffballs: %d spots tried: %d thin, %d steep, %d no projection, %d slid elsewhere, %d not on the upper side, %d near a branch, %d near a leaf"),
			Tried, Thin, Steep, NoProject, Elsewhere, Under, NearBranch, NearLeaf);
	}
	++PuffSetSerial;
	PublishPuffballs();
}

void ABirdSystem::GrowNearWork(int32 Count, const TArray<FVector>& Trail, const TArray<double>& WorkZIn, FRandomStream& R, bool bLate)
{
	if (Count <= 0 || !Tree || !Tree->GetField().IsValid()) return;
	const FTreeField& Field = Tree->GetField();
	const FLeafSet& Leaves = Tree->GetLeaves();
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	// The band: from a little under the work heights (10th percentile) to a layer over them (90th); with no work yet,
	// the old band over the lowest leaf the colony can cut.
	double BandLo, BandHi;
	if (WorkZIn.Num() > 0)
	{
		TArray<double> Z = WorkZIn;
		Z.Sort();
		BandLo = Z[FMath::FloorToInt((Z.Num() - 1) * 0.1f)] - FMath::Max(Tuning.PuffballWorkBelow, 0.f);
		BandHi = Z[FMath::CeilToInt((Z.Num() - 1) * 0.9f)] + FMath::Max(Tuning.PuffballWorkAbove, 0.f);
	}
	else
	{
		double LowZ = TNumericLimits<double>::Max();
		for (int32 i = 0; i < Leaves.Num(); ++i)
		{
			if (Leaves.Get(i).CanCut()) LowZ = FMath::Min(LowZ, (double)Leaves.Get(i).Base.Z);
		}
		if (LowZ == TNumericLimits<double>::Max()) LowZ = Field.GroundZ;
		BandLo = LowZ - 500.0;
		BandHi = LowZ + FMath::Max(Tuning.PuffballBandHeight, 0.f);
	}
	struct FSpot
	{
		FVector Q, N, T;
		int32 B;
		float Dia, Look, Base, TrailD;
		float Seen = -1.f;   // N2c: metres of trail that see it
		bool bLit = true;    // N2c: a clear line to the noon sun
		float Score = 0.f;   // N2c: Seen, a shaded one weighed down
	};
	// N2c: the sight test's eyes over the trail bark (PuffSightStep apart) and the noon sun.
	const bool bSight = Tuning.bPuffballInSight && Trail.Num() > 0;
	const bool bSun = Tuning.bPuffballSunSide;
	const FVector SunDir = bSun && Director ? Director->GetSunToward(0.5f).GetSafeNormal() : FVector::UpVector;
	TArray<FVector> Eyes;
	// Built whenever there is a trail, so the log can say how much trail sees each puffball under the old rule too.
	if (Trail.Num() > 0)
	{
		FVector Last(1e12, 1e12, 1e12);
		const double Step2 = FMath::Square(FMath::Max((double)Tuning.PuffSightStep, 20.0));
		for (const FVector& P : Trail)
		{
			if (FVector::DistSquared(P, Last) < Step2) continue;
			Last = P;
			FVector E = P, EN;
			if (!Field.Project(E, EN, FMath::Max(Tuning.PuffSightEye, 1.f))) E = P + FVector::UpVector * Tuning.PuffSightEye;
			Eyes.Add(E);
		}
	}
	const double SightT0 = FPlatformTime::Seconds();
	int32 SightTested = 0;
	int32 TrailTilted = 0, LeafRelaxed = 0;
	const float DiaLo = FMath::Max(Tuning.PuffballDiameterMin, 2.f);
	const float DiaHi = FMath::Max(Tuning.PuffballDiameterMax, DiaLo);
	const float NearTrail = FMath::Max(Tuning.PuffballNearTrail, 0.f);
	const int32 Goal = Puffballs.Num() + Count;
	const int32 Before = Puffballs.Num();
	TArray<FSpot> Spots;
	double UsedLo = BandLo, UsedHi = BandHi, UsedReach = Tuning.PuffballBaseReach;
	int32 Branches = 0, Tried = 0, Thin = 0, Steep = 0, NoProject = 0, Elsewhere = 0, Under = 0, NearBranch = 0, NearLeaf = 0, OnTrail = 0, FarTrail = 0, OutBand = 0;
	// One spot per branch in the band (up to Attempts tries), from MinOff to Reach along it from where it leaves its parent
	// (Reach < 0: anywhere up to its last 20 cm); bNearOnly: only spots within NearTrail of the trail.
	auto Collect = [&](double Reach, int32 Attempts, bool bNearOnly, TArray<FSpot>& Out)
	{
		Branches = Tried = Thin = Steep = NoProject = Elsewhere = Under = NearBranch = NearLeaf = OnTrail = FarTrail = OutBand = 0;
		for (int32 b = 0; b < Br.Num(); ++b)
		{
			const FTreeBranch& B = Br[b];
			if (B.Level != 1 && B.Level != 2) continue;
			const int32 NS = B.Samples.Num();
			if (B.bStub || NS < 3 || B.SampleRadius.Num() != NS || B.SampleDist.Num() != NS || !Br.IsValidIndex(B.Parent)) continue;
			if (B.Bounds.IsValid && (B.Bounds.Min.Z > UsedHi + 200.0 || B.Bounds.Max.Z < UsedLo - 200.0)) continue;
			++Branches;
			// Where it leaves its parent: the first centreline sample outside the parent's wood.
			int32 First = 0;
			while (First < NS - 1 && Field.BranchDistance(B.Parent, B.Samples[First]) < 0.0) ++First;
			const double S0 = B.SampleDist[First];
			// N2c (bPuffballOutOnBranch): out along the branch, past the junction's skirt, not in the crotch.
			const bool bOut = Tuning.bPuffballOutOnBranch;
			double OutLo = S0, OutHi = S0;
			if (bOut)
			{
				double SkirtEnd = S0;
				if (B.FilletK > 0.f && B.FilletOuter > 0.f)
				{
					int32 k = First;
					while (k < NS - 1 && FVector::Dist(B.Samples[k], B.FilletCenter) < B.FilletOuter) ++k;
					SkirtEnd = FMath::Max(S0, (double)B.SampleDist[k]);
				}
				OutLo = SkirtEnd + FMath::Max(Tuning.PuffballOutBeyondSkirt, 0.f);
				// The along-branch fallback (Reach < 0) keeps its reach to the branch's end, past the skirt all the same.
				OutHi = Reach < 0.0 ? (double)B.Length() - 20.0 : FMath::Min(S0 + (double)FMath::Max(Tuning.PuffballOutReach, 0.f), (double)B.Length() - 20.0);
				if (OutHi <= OutLo) { ++Thin; continue; }
			}
			FSpot BestSpot{};
			bool bBest = false;
			bool bBestClose = false;
			for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
			{
				const float Dia = R.FRandRange(DiaLo, DiaHi);
				const float Look = R.FRand();
				const double MinOff = Tuning.PuffballClear + Dia;
				const double Hi = Reach < 0.0 ? B.Length() - 20.0 - S0 : Reach;
				const double S = bOut ? FMath::Max((double)R.FRandRange((float)OutLo, (float)OutHi), S0 + MinOff)
					: S0 + R.FRandRange(MinOff, FMath::Max(Hi, MinOff + 1.0));
				++Tried;
				if (S >= B.Length() - 20.0) { ++Thin; continue; }
				int32 Seg = 0;
				while (Seg < NS - 2 && B.SampleDist[Seg + 1] < S) ++Seg;
				const double D0 = B.SampleDist[Seg], D1 = B.SampleDist[Seg + 1];
				const double A = D1 > D0 ? FMath::Clamp((S - D0) / (D1 - D0), 0.0, 1.0) : 0.0;
				const FVector C = FMath::Lerp(B.Samples[Seg], B.Samples[Seg + 1], A);
				const float RingR = FMath::Lerp(B.SampleRadius[Seg], B.SampleRadius[Seg + 1], (float)A);
				const FVector T = (B.Samples[Seg + 1] - B.Samples[Seg]).GetSafeNormal();
				if (RingR < Tuning.PuffballMinBoughRadius) { ++Thin; continue; }
				if (T.IsNearlyZero() || FMath::Abs(T.Z) > 0.8f) { ++Steep; continue; }
				const FVector Up0 = (FVector::UpVector - T * T.Z).GetSafeNormal();
				const float TiltRad = FMath::DegreesToRadians(FMath::Clamp(Tuning.PuffSunTilt, 0.f, 60.f));
				// The branch top turned PuffSunTilt toward Want (across the branch); straight up when Want lies along it.
				auto TiltToward = [&](const FVector& Want)
				{
					FVector Side = Want - T * FVector::DotProduct(Want, T);
					Side -= Up0 * FVector::DotProduct(Side, Up0);
					if (Side.SizeSquared() < 1e-4) return Up0;
					return (Up0 * FMath::Cos(TiltRad) + Side.GetSafeNormal() * FMath::Sin(TiltRad)).GetSafeNormal();
				};
				// One placement of this try with the top turned to U: the old checks (bRelaxLeaf: half the leaf clearance),
				// then its light and its sight. False when rejected (the counters say why).
				auto TrySide = [&](const FVector& U, bool bRelaxLeaf, FSpot& OutSp, float& OutNearestSeen) -> bool
				{
					FVector Q = C + U * (RingR + 20.0), N;
					if (!Field.Project(Q, N, 0.0)) { ++NoProject; return false; }
					if (Q.Z < UsedLo || Q.Z > UsedHi) { ++OutBand; return false; }
					float TrailD = -1.f;
					if (Trail.Num() > 0)
					{
						double Best = TNumericLimits<double>::Max();
						for (const FVector& P : Trail) Best = FMath::Min(Best, FVector::DistSquared(P, Q));
						TrailD = (float)FMath::Sqrt(Best);
						// Beside the trail, never on it (walking into one bursts it).
						if (TrailD < Tuning.PuffballTrailMin) { ++OnTrail; return false; }
						if (bNearOnly && TrailD > NearTrail) { ++FarTrail; return false; }
					}
					int32 Nearest = INDEX_NONE;
					Field.Distance(Q, &Nearest);
					if (Nearest != b || FVector::DistSquared(Q, C + U * RingR) > FMath::Square(0.25 * RingR + 30.0)) { ++Elsewhere; return false; }
					if (N.Z < Tuning.PuffballMinUp) { ++Under; return false; }
					const double Clear = Tuning.PuffballClear + Dia;
					for (int32 o = 0; o < Br.Num(); ++o)
					{
						if (o == b) continue;
						const FTreeBranch& O = Br[o];
						if (!O.Bounds.IsValid || O.Bounds.ComputeSquaredDistanceToPoint(Q) > Clear * Clear) continue;
						if (Field.BranchDistance(o, Q) < Clear) { ++NearBranch; return false; }
					}
					const double LeafClear = Clear * (bRelaxLeaf ? 0.5 : 1.0);
					if (const TArray<int32>* OnBranch = Leaves.LeavesOnBranch(b))
					{
						for (int32 li : *OnBranch)
						{
							const FTreeLeaf& L = Leaves.Get(li);
							if (FVector::DistSquared(L.Base, Q) < LeafClear * LeafClear || FVector::DistSquared(L.Origin, Q) < LeafClear * LeafClear) { ++NearLeaf; return false; }
						}
					}
					OutSp = FSpot{ Q, N, T, b, Dia, Look, (float)(S - S0), TrailD };
					if (bSun)
					{
						double Hit = 1.0;
						OutSp.bLit = !Field.March(Q + N * 20.0, Q + N * 20.0 + SunDir * 3000.0, -FMath::Max(Tuning.PuffSightTwig, 0.f), Hit);
					}
					OutNearestSeen = -1.f;
					if (bSight)
					{
						float Weighted = 0.f;
						TArray<int32> Near;
						LeavesNear(b, Q, Near);
						OutSp.Seen = SeenFrom(Eyes, Q + PuffAxis(N) * (Dia * 0.6f), &OutNearestSeen, &Weighted, &Near);
						OutSp.Score = Weighted * (OutSp.bLit ? 1.f : FMath::Clamp(Tuning.PuffShadeWeight, 0.f, 1.f)) + (OutSp.bLit ? 0.01f : 0.f);
						++SightTested;
					}
					return true;
				};
				// 1. The sunward flank first (a preference).
				FSpot Sp{};
				float NearSeen = -1.f;
				bool bOk = TrySide(bSun ? TiltToward(SunDir) : Up0, false, Sp, NearSeen);
				if (!bSight)
				{
					if (!bOk) continue;
					Out.Add(Sp);
					break;
				}
				// The requirement (the overseer, 29 Nov): a trail point within PuffSightClose sees it.
				const float Close = FMath::Max(Tuning.PuffSightClose, 1.f);
				auto SeenClose = [Close](bool bValid, float Ns) { return bValid && Ns >= 0.f && Ns <= Close; };
				if (!SeenClose(bOk, NearSeen) && Eyes.Num() > 0)
				{
					// 2. Turned toward the trail stretch that would see it: the eyes within PuffSightClose of the branch here
					//    (else within PuffSightRange), their middle.
					FVector Sum = FVector::ZeroVector;
					int32 Cnt = 0;
					for (const float R2 : { Close, Tuning.PuffSightRange })
					{
						for (const FVector& E : Eyes)
						{
							if (FVector::DistSquared(E, C) <= FMath::Square((double)R2)) { Sum += E; ++Cnt; }
						}
						if (Cnt > 0) break;
					}
					const FVector TrailSide = Cnt > 0 ? TiltToward(Sum / Cnt - C) : Up0;
					FSpot Sp2{};
					float Ns2 = -1.f;
					if (TrySide(TrailSide, false, Sp2, Ns2) && (!bOk || SeenClose(true, Ns2) || Sp2.Score > Sp.Score))
					{
						Sp = Sp2;
						NearSeen = Ns2;
						bOk = true;
						++TrailTilted;
					}
					// 3. Only then half the leaf clearance (toward the trail, then the sunward flank).
					if (!SeenClose(bOk, NearSeen))
					{
						for (const FVector& U2 : { TrailSide, bSun ? TiltToward(SunDir) : Up0 })
						{
							FSpot Sp3{};
							float Ns3 = -1.f;
							if (TrySide(U2, true, Sp3, Ns3) && (!bOk || (SeenClose(true, Ns3) && !SeenClose(true, NearSeen)) || Sp3.Score > Sp.Score))
							{
								Sp = Sp3;
								NearSeen = Ns3;
								bOk = true;
								++LeafRelaxed;
							}
						}
					}
				}
				if (!bOk) continue;
				// Every try on this branch is weighed; one seen from within PuffSightClose first, then the best seen.
				const bool bClose = SeenClose(true, NearSeen);
				if (!bBest || (bClose && !bBestClose) || (bClose == bBestClose && Sp.Score > BestSpot.Score))
				{
					BestSpot = Sp;
					bBestClose = bClose;
				}
				bBest = true;
			}
			if (bBest) Out.Add(BestSpot);
		}
	};
	auto Grow = [this, &Field](const FSpot& S)
	{
		FPuffball& P = Puffballs.AddDefaulted_GetRef();
		P.Pos = S.Q;
		P.Normal = S.N;
		P.Along = (S.T - S.N * FVector::DotProduct(S.T, S.N)).GetSafeNormal();
		P.Diameter = S.Dia;
		P.Bough = S.B;
		P.Look = S.Look;
		P.BaseDist = S.Base;
		P.TrailDist = S.TrailD;
		P.Seen = S.Seen;
		P.bLit = S.bLit;
		LayRing(Field, P.Pos, P.Normal, S.Dia * Tuning.PuffballMapRingInner, S.Dia * Tuning.PuffballMapRingOuter, 1.2f, P.RingIn, P.RingOut);
	};
	auto NearOneGrown = [&]()
	{
		for (int32 i = Before; i < Puffballs.Num(); ++i)
		{
			if (Puffballs[i].TrailDist >= 0.f && Puffballs[i].TrailDist <= NearTrail) return true;
		}
		return false;
	};
	bool bAlongBranch = false;
	// Widened by 10 m each round should the band leave too few spots.
	for (int32 Round = 0; Round < 4 && (Puffballs.Num() < Goal || (Trail.Num() > 0 && !NearOneGrown() && !bAlongBranch)); ++Round)
	{
		UsedLo = BandLo - 1000.0 * Round;
		UsedHi = BandHi + 1000.0 * Round;
		const double Spacing = Tuning.PuffballSpacing * (bLate ? 0.4 : 1.0);
		auto Fits = [this, Spacing](const FSpot& S)
		{
			for (const FPuffball& P : Puffballs)
			{
				if (P.bBurst) continue;
				if (P.Bough == S.B || FVector::DistSquared(P.Pos, S.Q) < FMath::Square(Spacing)) return false;
			}
			return true;
		};
		if (Puffballs.Num() < Goal)
		{
			// Today's first line (bLate): from the third round twice the reach from the branch base.
			UsedReach = Tuning.PuffballBaseReach * (bLate && Round >= 2 ? 2.0 : 1.0);
			Spots.Reset();
			Collect(UsedReach, bSight ? 8 : 3, bLate, Spots);
			for (int32 i = Spots.Num() - 1; i > 0; --i) Spots.Swap(i, R.RandRange(0, i));
			// N2c: the best seen from the trail first (the shuffle stays, so equal ones keep their order).
			if (bSight) Spots.StableSort([](const FSpot& A, const FSpot& B) { return A.Score > B.Score; });
			// One beside the trail first (when there is one), then those within twice that, then any in the band.
			const float Passes[3] = { NearTrail, 2.f * NearTrail, TNumericLimits<float>::Max() };
			for (int32 Pass = Trail.Num() > 0 ? 0 : 2; Pass < 3; ++Pass)
			{
				for (const FSpot& S : Spots)
				{
					if (Puffballs.Num() >= Goal || (Pass == 0 && NearOneGrown())) break;
					if (S.TrailD <= Passes[Pass] && Fits(S)) Grow(S);
				}
			}
		}
		// None beside the trail within the reach of a branch base: the spot within NearTrail of trail bark nearest a branch
		// base, anywhere along the branches in the band (it takes the last one's place if the day's count is full).
		if (Trail.Num() > 0 && !NearOneGrown())
		{
			TArray<FSpot> Near;
			Collect(-1.0, 6, true, Near);
			Near.Sort([bSight](const FSpot& A, const FSpot& B)
			{
				if (bSight && A.Score != B.Score) return A.Score > B.Score;
				return A.Base < B.Base || (A.Base == B.Base && A.B < B.B);
			});
			for (const FSpot& S : Near)
			{
				const bool bFull = Puffballs.Num() >= Goal && Puffballs.Num() > Before;
				FPuffball Kept;
				if (bFull) Kept = Puffballs.Pop();
				if (Fits(S))
				{
					Grow(S);
					bAlongBranch = true;
					break;
				}
				if (bFull) Puffballs.Add(Kept);
			}
		}
	}
	// N2c: the one beside the trail read poorly from along it (a limb base close by the trunk is seen only from beside
	// it): a spot anywhere along the branches within NearTrail of trail bark (the O3 fallback's spots) takes its place
	// when it is clearly better seen.
	if (bSight && Puffballs.Num() > Before)
	{
		int32 NearIdx = INDEX_NONE;
		float NearScore = 0.f;
		for (int32 i = Before; i < Puffballs.Num(); ++i)
		{
			const FPuffball& P = Puffballs[i];
			if (P.TrailDist < 0.f || P.TrailDist > NearTrail) continue;
			float W = 0.f;
			TArray<int32> Near;
			LeavesNear(P.Bough, P.Pos, Near);
			SeenFrom(Eyes, P.Pos + PuffAxis(P.Normal) * (P.Diameter * 0.6f), nullptr, &W, &Near);
			W *= P.bLit ? 1.f : FMath::Clamp(Tuning.PuffShadeWeight, 0.f, 1.f);
			if (NearIdx == INDEX_NONE || W < NearScore) { NearIdx = i; NearScore = W; }
		}
		if (NearIdx != INDEX_NONE)
		{
			TArray<FSpot> Along;
			Collect(-1.0, 12, true, Along);
			Along.Sort([](const FSpot& A, const FSpot& B) { return A.Score > B.Score || (A.Score == B.Score && A.B < B.B); });
			const FPuffball Kept = Puffballs[NearIdx];
			Puffballs.RemoveAt(NearIdx);
			bool bSwapped = false;
			for (const FSpot& S : Along)
			{
				if (S.Score < NearScore * 1.5f + 1.f) break;
				bool bFits = true;
				for (const FPuffball& P : Puffballs)
				{
					if (P.Bough == S.B || FVector::DistSquared(P.Pos, S.Q) < FMath::Square((double)Tuning.PuffballSpacing * (bLate ? 0.4 : 1.0))) bFits = false;
				}
				if (!bFits) continue;
				Grow(S);
				const FPuffball Moved = Puffballs.Pop();
				Puffballs.Insert(Moved, NearIdx);
				UE_LOG(LogLeafline, Log, TEXT("Puffballs: the one beside the trail on %d read poorly from along it (weighted %.1f m): one %.1f m along branch %d takes its place (weighted %.1f m)"),
					Kept.Bough, NearScore, S.Base / 100.0, S.B, S.Score);
				bSwapped = true;
				break;
			}
			if (!bSwapped) Puffballs.Insert(Kept, NearIdx);
		}
	}
	const double GroundZ = Field.GroundZ;
	FString List;
	for (int32 i = Before; i < Puffballs.Num(); ++i)
	{
		const FPuffball& P = Puffballs[i];
		List += FString::Printf(TEXT("%s%d on %s %d at %s (%.0f cm, %.0f m up, %.1f m from the branch base, %s, normal z %.2f%s%s)"), i > Before ? TEXT("; ") : TEXT(""),
			i, Br[P.Bough].Level == 1 ? TEXT("limb") : TEXT("branch"), P.Bough, *P.Pos.ToCompactString(), P.Diameter, (P.Pos.Z - GroundZ) / 100.0,
			P.BaseDist / 100.0, P.TrailDist >= 0.f ? *FString::Printf(TEXT("%.1f m from trail bark"), P.TrailDist / 100.0) : TEXT("no trail"), P.Normal.Z,
			P.Seen >= 0.f ? *FString::Printf(TEXT(", seen from %.0f m of trail"), P.Seen)
				: Eyes.Num() > 0 ? *FString::Printf(TEXT(", seen from %.0f m of trail (not used to place it)"), SeenFrom(Eyes, P.Pos + PuffAxis(P.Normal) * (P.Diameter * 0.6f))) : TEXT(""), bSun ? (P.bLit ? TEXT(", sunlit at noon") : TEXT(", shaded at noon")) : TEXT(""));
	}
	if (bSight)
	{
		bool bAnySeen = false;
		for (int32 i = Before; i < Puffballs.Num(); ++i) bAnySeen |= Puffballs[i].Seen > 0.f;
		UE_LOG(LogLeafline, Log, TEXT("Puffballs: sight test: %d spots weighed against %d trail eyes in %.1f ms (%d turned toward the trail, %d with half the leaf clearance)%s"), SightTested, Eyes.Num(),
			(FPlatformTime::Seconds() - SightT0) * 1000.0, TrailTilted, LeafRelaxed, bAnySeen || Puffballs.Num() == Before ? TEXT("") : TEXT("; no spot in sight of the trail, the best by visible length taken"));
	}
	UE_LOG(LogLeafline, Log, TEXT("Puffballs: day %d, %d grow%s (%d wanted) in the band %.0f to %.0f m up%s, %s: %d spots on %d branches: %s"),
		Day, Puffballs.Num() - Before, bLate ? TEXT(" near today's first line") : TEXT(""), Count, (UsedLo - GroundZ) / 100.0, (UsedHi - GroundZ) / 100.0,
		UsedLo != BandLo ? *FString::Printf(TEXT(" (widened from %.0f to %.0f)"), (BandLo - GroundZ) / 100.0, (BandHi - GroundZ) / 100.0) : TEXT(""),
		Tuning.bPuffballOutOnBranch ? *FString::Printf(TEXT("from %.1f m past the junction's skirt to %.0f m out along the branch"), Tuning.PuffballOutBeyondSkirt / 100.0, Tuning.PuffballOutReach / 100.0)
			: *FString::Printf(TEXT("within %.0f m of the branch base"), UsedReach / 100.0),
		Spots.Num(), Branches, Puffballs.Num() > Before ? *List : TEXT("none"));
	if (Puffballs.Num() < Goal)
	{
		UE_LOG(LogLeafline, Log, TEXT("Puffballs: %d spots tried: %d short or thin, %d steep, %d no projection, %d outside the band, %d slid elsewhere, %d not on the upper side, %d near a branch, %d near a leaf, %d on a trail, %d far from the trail"),
			Tried, Thin, Steep, NoProject, OutBand, Elsewhere, Under, NearBranch, NearLeaf, OnTrail, FarTrail);
	}
}

bool ABirdSystem::ShouldPointToPuffball() const
{
	if (!ArePuffballsOn() || !Tuning.bPuffballPointer || !bActiveToday || bGoneForDay || !InShift()) return false;
	if (IsPuffShotOn())
	{
		// N2b (owner: the icon from the ground was weird): only while the bird is out and a whole puffball is within
		// PuffPointerRange of the controlled ant; the motes are the far cue.
		if (!(State == EBirdState::Circling || State == EBirdState::Diving)) return false;
		const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		const AAntPawn* Mine = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
		if (!Mine || !Mine->GetAntMovement() || HasPod(Mine)) return false;
		FVector Top;
		float Dist = 0.f;
		return GetNearestWholePuffball(Mine->GetAntMovement()->GetSurfacePosition(), Top, Dist) && Dist <= Tuning.PuffPointerRange;
	}
	if (!(State == EBirdState::Circling || State == EBirdState::Diving || (State == EBirdState::Away && SwoopsLeft > 0))) return false;
	return NumWhole() > 0;
}

int32 ABirdSystem::NumWhole() const
{
	int32 N = 0;
	for (const FPuffball& P : Puffballs) N += IsWhole(P) ? 1 : 0;
	return N;
}

FVector ABirdSystem::PuffTop(const FPuffball& P) const
{
	return P.Pos + PuffAxis(P.Normal) * (P.Diameter * (FMath::Max(Tuning.PuffballFoot, 0.f) + FMath::Max(Tuning.PuffballSquash, 0.2f)));
}

bool ABirdSystem::GetNearestWholePuffball(const FVector& From, FVector& OutTop, float& OutDistance) const
{
	double BestD = TNumericLimits<double>::Max();
	for (const FPuffball& P : Puffballs)
	{
		if (!IsWhole(P)) continue;
		const double D = FVector::DistSquared(From, P.Pos);
		if (D < BestD)
		{
			BestD = D;
			OutTop = PuffTop(P);
		}
	}
	if (BestD == TNumericLimits<double>::Max()) return false;
	OutDistance = (float)FMath::Sqrt(BestD);
	return true;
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

bool ABirdSystem::IsSameSide(const FVector& AntPos, const FVector& AntN, int32 Index, bool bCheckWood) const
{
	const FPuffball& P = Puffballs[Index];
	// Not from the other side of the wood (an ant under the bough the puffball sits on): the bark faces the same way...
	if (FVector::DotProduct(AntN, P.Normal) < -0.2f) return false;
	if (!bCheckWood || !Tree || !Tree->GetField().IsValid()) return true;
	// ...and, for the cut button's longer reach, no wood on the straight line between them, 6 cm off the bark.
	double Hit = 1.0;
	return !Tree->GetField().March(AntPos + AntN * 6.0, P.Pos + P.Normal * 6.0, 2.0, Hit);
}

int32 ABirdSystem::GetPuffballInReach(const AAntPawn* Ant) const
{
	if (Puffballs.Num() == 0 || !ArePuffballsOn() || !InShift() || !CanBurst(Ant)) return INDEX_NONE;
	const FVector At = Ant->GetAntMovement()->GetSurfacePosition();
	const FVector AtN = Ant->GetAntMovement()->GetSurfaceNormal();
	int32 Best = INDEX_NONE;
	double BestD = FMath::Square((double)Tuning.PuffballReach);
	for (int32 i = 0; i < Puffballs.Num(); ++i)
	{
		if (!IsWhole(Puffballs[i])) continue;
		const double D = FVector::DistSquared(At, Puffballs[i].Pos);
		if (D <= BestD && IsSameSide(At, AtN, i, true))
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
	LayRing(Tree->GetField(), P.Pos, P.Normal, P.Diameter * Tuning.PuffballMapRingInner, P.Diameter * Tuning.PuffballMapRingOuter, 1.2f, P.RingIn, P.RingOut);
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
			ResetPuffShot();
			Puffballs.Reset();
			++PuffSetSerial;
			PublishPuffballs();
		}
		BurstRequest = INDEX_NONE;
		BurstRequestBy = nullptr;
		return;
	}
	const bool bShift = InShift();
	// O3: no trail at dawn, so one more grows near today's first line once it is laid (bPuffballNearWork; its own stream).
	if (bLatePuffballDue && bShift && Lines && Lines->GetLines().Num() > 0 && PuffballLevel() >= 1)
	{
		bLatePuffballDue = false;
		const FColonyLine& First = Lines->GetLines()[0];
		TArray<FVector> Trail;
		for (int32 k = 0; k < First.Route.Num(); k += 3) Trail.Add(First.Route[k].Pos);
		if (First.Route.Num() > 0) Trail.Add(First.Route.Last().Pos);
		// One of today's already beside the new trail: none more.
		double Nearest = TNumericLimits<double>::Max();
		for (const FPuffball& P : Puffballs)
		{
			if (P.bBurst) continue;
			for (const FVector& Q : Trail) Nearest = FMath::Min(Nearest, FVector::DistSquared(P.Pos, Q));
		}
		if (Nearest <= FMath::Square((double)Tuning.PuffballNearTrail))
		{
			UE_LOG(LogLeafline, Log, TEXT("Puffballs: day %d, line %d is laid; one of today's is already %.1f m from its trail, so none more grows"), Day, First.Number, FMath::Sqrt(Nearest) / 100.0);
		}
		else if (Tuning.bPuffballNearWork && First.Route.Num() >= 2)
		{
			const TArray<double> WorkZ = { (double)First.Route.Last().Pos.Z };
			FRandomStream R((int32)(HashCombine(GetTypeHash(Seed), GetTypeHash(Day * 6007 + 4099)) & 0x7fffffff));
			const int32 Had = Puffballs.Num();
			GrowNearWork(1, Trail, WorkZ, R, true);
			if (Puffballs.Num() > Had)
			{
				++PuffSetSerial;
				PublishPuffballs();
			}
		}
	}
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
		else if (!Puffballs.IsValidIndex(Index) || !IsWhole(Puffballs[Index]))
		{
			UE_LOG(LogLeafline, Log, TEXT("Puffball: no whole puffball %d to burst"), Index);
		}
		else if (bCommand)
		{
			BurstPuffball(Index, By, TEXT("Leaf.PuffballBurst"));
		}
		// The cut button: still beside it at this step (a little slack for the frames between).
		else if (CanBurst(By) && FVector::Dist(By->GetAntMovement()->GetSurfacePosition(), Puffballs[Index].Pos) <= Tuning.PuffballReach + 30.f
			&& IsSameSide(By->GetAntMovement()->GetSurfacePosition(), By->GetAntMovement()->GetSurfaceNormal(), Index, true))
		{
			BurstPuffball(Index, By, TEXT("the cut button"));
		}
	}
	if (!bShift) return;
	// N2b: with the puff shot a puffball is picked up, never burst by walking into it.
	if (IsPuffShotOn())
	{
		LastContactAnt = nullptr;
		return;
	}
	// Walking into one bursts it. The controlled ant moves on the frame tick, so several fixed steps can see the same
	// position and a ride (up to 11 m/s, about 37 cm a frame at 30 fps) can jump past a puffball between two looks: the
	// test is against the path moved since the last check (a jump over 3 m, a teleport, counts as a fresh start).
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const AAntPawn* Mine = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	if (!CanBurst(Mine))
	{
		LastContactAnt = nullptr;
		return;
	}
	const FVector At = Mine->GetAntMovement()->GetSurfacePosition();
	const FVector AtN = Mine->GetAntMovement()->GetSurfaceNormal();
	const FVector From = LastContactAnt.Get() == Mine && FVector::DistSquared(LastContactPos, At) < FMath::Square(300.0) ? LastContactPos : At;
	LastContactAnt = Mine;
	LastContactPos = At;
	for (int32 i = 0; i < Puffballs.Num(); ++i)
	{
		const FPuffball& P = Puffballs[i];
		if (!IsWhole(P)) continue;
		const float Reach = P.Diameter * 0.5f + Tuning.PuffballContact;
		if (FMath::PointDistToSegmentSquared(P.Pos, From, At) < FMath::Square(Reach) && IsSameSide(At, AtN, i, false))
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

bool ABirdSystem::GetPuffballRing(int32 Index, const TArray<FVector>*& OutInner, const TArray<FVector>*& OutOuter, FVector& OutNormal) const
{
	if (!Puffballs.IsValidIndex(Index) || !IsWhole(Puffballs[Index]) || Puffballs[Index].RingIn.Num() == 0) return false;
	OutInner = &Puffballs[Index].RingIn;
	OutOuter = &Puffballs[Index].RingOut;
	OutNormal = Puffballs[Index].Normal;
	return true;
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
			P.bBurst ? TEXT("burst") : P.bCarried ? TEXT("carried") : P.bFired ? TEXT("fired") : TEXT("whole"), Mine ? FVector::Dist(At, P.Pos) / 100.0 : -1.0);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Visible: the puffballs (one section), the spore cloud and the pop

void ABirdSystem::AppendPuffballShape(const FPuffball& P, float Collapse, TArray<FVector>& V, TArray<int32>& Tri, TArray<FVector>& Nrm, TArray<FLinearColor>& Col) const
{
	constexpr int32 Segs = 18;
	struct FRing { float R; float H; float Pore; float Top; };
	TArray<FRing, TInlineAllocator<24>> Rings;
	// Collapse after a burst (0 whole .. 1 spent): the cap sinks and wrinkles, the pore opens, the colour browns.
	const float K = Collapse;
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

void ABirdSystem::BuildPuffballMesh()
{
	if (!PuffballMesh) return;
	if (Puffballs.Num() == 0)
	{
		PuffballMesh->ClearAllMeshSections();
		PuffballMesh->SetVisibility(false);
		return;
	}
	TArray<FVector> V;
	TArray<int32> Tri;
	TArray<FVector> Nrm;
	TArray<FLinearColor> Col;
	for (const FPuffball& P : Puffballs)
	{
		// N2b: one an ant holds (drawn on the ant) or one fired leaves nothing on the bark.
		if (P.bCarried || P.bFired) continue;
		// Collapse after a burst (0 whole .. 1 spent): the cap sinks and wrinkles, the pore opens, the colour browns.
		AppendPuffballShape(P, P.bBurst ? FMath::SmoothStep(0.f, 0.35f, FMath::Max(P.VisBurst, 0.f)) : 0.f, V, Tri, Nrm, Col);
	}
	PuffballMesh->CreateMeshSection_LinearColor(0, V, Tri, Nrm, {}, {}, {}, {}, Col, {}, false, false);
	if (PuffballMaterial) PuffballMesh->SetMaterial(0, PuffballMaterial);
	PuffballMesh->SetVisibility(true);
}

void ABirdSystem::SpawnSporeCloud(const FVector& Pore, const FVector& Ax, float Scale, int32 StreamSeed)
{
	SporeRand.Initialize(StreamSeed);
	const FVector X = FVector::CrossProduct(Ax, FVector::RightVector).GetSafeNormal();
	const FVector Y = FVector::CrossProduct(Ax, X);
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

void ABirdSystem::UpdatePuffballVisual(float Dt)
{
	bool bRebuild = VisPuffSetSerial != PuffSetSerial;
	if (bRebuild)
	{
		VisPuffSetSerial = PuffSetSerial;
		VisPuffBurstSerial = PuffBurstSerial;
		VisPodMeshSerial = -1;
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
			// The cloud grows with the puffball, a little less than in proportion (it was tuned on 12 cm ones).
			SpawnSporeCloud(Pore, Ax, FMath::Sqrt(P.Diameter / 12.f), int32(P.Look * 100000.f) + Day * 31);
		}
	}
	for (FPuffball& P : Puffballs)
	{
		if (P.VisBurst < 0.f) continue;
		const bool bCollapsing = P.VisBurst < 0.4f;
		P.VisBurst += Dt;
		bRebuild |= bCollapsing;
	}
	// N2b: picked up, put down or fired: the bark mesh follows (the spores stay).
	if (PodSerial != VisPodSerial)
	{
		VisPodSerial = PodSerial;
		bRebuild = true;
	}
	if (bRebuild) BuildPuffballMesh();
	UpdatePodVisual(Dt);
	UpdateSpores(Dt);
	UpdateMotes();
	UpdateBreaths();
}

void ABirdSystem::UpdateMotes()
{
	if (!SporeMesh) return;
	int32 Whole = 0;
	for (const FPuffball& P : Puffballs) Whole += IsWhole(P) ? 1 : 0;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const int32 Per = FMath::Clamp(Tuning.MoteCount, 0, 64);
	if (!Tuning.bPuffballMotes || !ArePuffballsOn() || Whole == 0 || Per == 0 || !PC || !PC->PlayerCameraManager)
	{
		if (MoteQuadCap > 0) SporeMesh->ClearMeshSection(1);
		MoteQuadCap = 0;
		return;
	}
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
	const FVector CamRight = FRotationMatrix(CamRot).GetUnitAxis(EAxis::Y), CamUp = FRotationMatrix(CamRot).GetUnitAxis(EAxis::Z);
	float ViewW = 1920.f;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 1.f) ViewW = Size.X;
	}
	// Radians per pixel across the view, so a far mote is never thinner than MotePixels (the wind cues' CueMinPixels).
	const float PixelAngle = 2.f * FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle()) * 0.5f) / ViewW;
	const float Now = (float)FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.0);
	FVector WindDir = Wind ? Wind->GetDirection().GetSafeNormal2D() : FVector::ForwardVector;
	if (WindDir.IsNearlyZero()) WindDir = FVector::ForwardVector;
	const FVector Across = FVector::CrossProduct(FVector::UpVector, WindDir);
	const float Drift = Tuning.MoteDrift + Tuning.MoteDriftWind * (Wind ? FMath::Clamp(Wind->GetStrength(), 0.f, 1.5f) : 0.f);
	const float Life0 = FMath::Max(Tuning.MoteSeconds, 1.f);
	const float Far = FMath::Max(Tuning.MoteFar, Tuning.MoteFull + 1.f);
	const int32 Quads = Puffballs.Num() * Per * 2;
	TArray<FVector> V;
	TArray<FLinearColor> Col;
	V.Reserve(Quads * 4);
	Col.Reserve(Quads * 4);
	for (const FPuffball& P : Puffballs)
	{
		const FVector Top = PuffTop(P);
		const float Fade = !IsWhole(P) ? 0.f : 1.f - FMath::SmoothStep(Tuning.MoteFull, Far, (float)FVector::Dist(Top, Cam));
		for (int32 i = 0; i < Per; ++i)
		{
			// Per mote: its own pace, height and sway (a fixed hash, no stream), staggered round the cycle.
			const float H1 = FMath::Frac(FMath::Sin((i + 1) * 12.9898f + P.Look * 78.233f) * 43758.547f);
			const float H2 = FMath::Frac(FMath::Sin((i + 1) * 39.3468f + P.Look * 11.135f) * 24634.635f);
			const float Life = Life0 * (0.8f + 0.4f * H1);
			const float T = FMath::Frac(Now / Life + float(i) / Per + P.Look * 7.f);
			const float Sway = FMath::Sin(Now * (0.5f + 0.4f * H2) + i * 2.1f + P.Look * 10.f);
			const FVector Pos = Top + FVector::UpVector * (Tuning.MoteRise * T * (0.8f + 0.4f * H2)) + WindDir * (Drift * T)
				+ Across * (Sway * (3.f + 16.f * T)) + WindDir * (FMath::Cos(Now * 0.7f + i * 1.3f) * 6.f * T);
			float A = Fade * FMath::SmoothStep(0.f, 0.12f, T) * (1.f - FMath::SmoothStep(0.55f, 1.f, T));
			const float Half = A > 0.f ? FMath::Max(Tuning.MoteSize, 0.5f * Tuning.MotePixels * PixelAngle * (float)FVector::Dist(Pos, Cam)) : 0.f;
			for (int32 q = 0; q < 2; ++q)
			{
				// A soft outer quad and a firmer core.
				FLinearColor C = Tuning.MoteColor;
				C.A = Tuning.MoteColor.A * A * (q ? 1.f : 0.5f);
				const float Sz = Half * (q ? 0.55f : 1.f);
				V.Append({ Pos + CamRight * Sz - CamUp * Sz, Pos - CamRight * Sz - CamUp * Sz, Pos + CamRight * Sz + CamUp * Sz, Pos - CamRight * Sz + CamUp * Sz });
				Col.Append({ C, C, C, C });
			}
		}
	}
	if (MoteQuadCap != Quads)
	{
		TArray<int32> Tri;
		TArray<FVector> Nrm;
		TArray<FVector2D> UV;
		Tri.Reserve(Quads * 6);
		UV.Reserve(Quads * 4);
		Nrm.Init(-FRotationMatrix(CamRot).GetUnitAxis(EAxis::X), Quads * 4);
		for (int32 q = 0; q < Quads; ++q)
		{
			const int32 B = q * 4;
			Tri.Append({ B, B + 2, B + 1, B + 1, B + 2, B + 3 });
			UV.Append({ FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) });
		}
		SporeMesh->CreateMeshSection_LinearColor(1, V, Tri, Nrm, UV, {}, {}, {}, Col, {}, false, false);
		if (SporeMaterial) SporeMesh->SetMaterial(1, SporeMaterial);
		MoteQuadCap = Quads;
	}
	else
	{
		SporeMesh->UpdateMeshSection_LinearColor(1, V, {}, {}, {}, {}, {}, Col, {}, false);
	}
}

void ABirdSystem::UpdateSpores(float Dt)
{
	if (!SporeMesh) return;
	bool bAlive = false;
	for (const FSpore& S : Spores) bAlive |= S.Age < S.Life;
	if (!bAlive)
	{
		Spores.Reset();
		// Section 0 only: section 1 holds the motes (O3).
		if (SporeQuadCap > 0) SporeMesh->ClearMeshSection(0);
		SporeQuadCap = 0;
		return;
	}
	const FVector WindDir = Wind ? Wind->GetDirection().GetSafeNormal() : FVector::ForwardVector;
	const float Drift = Tuning.SporeDrift + Tuning.SporeDriftWind * (Wind ? Wind->GetStrength() : 0.f);
	const FVector Goal = WindDir * Drift + FVector(0.f, 0.f, 6.f);
	const float Ease = 1.f - FMath::Exp(-1.6f * Dt);
	FVector Mid = FVector::ZeroVector;
	int32 NumAlive = 0;
	for (FSpore& S : Spores)
	{
		if (S.Age >= S.Life) continue;
		S.Age += Dt;
		S.Vel = FMath::Lerp(S.Vel, Goal, Ease);
		S.Pos += S.Vel * Dt;
		Mid += S.Pos;
		++NumAlive;
	}
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager || NumAlive == 0) return;
	// Far off (over 80 m) the cloud is a few pixels: it drifts on, but its quads are not rebuilt.
	if (FVector::DistSquared(Mid / NumAlive, PC->PlayerCameraManager->GetCameraLocation()) > FMath::Square(8000.0)) return;
	const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
	const FVector CamRight = FRotationMatrix(CamRot).GetUnitAxis(EAxis::Y), CamUp = FRotationMatrix(CamRot).GetUnitAxis(EAxis::Z);
	// Fixed quads per burst (three nested per spore: one quad of M_Exposure has a firm rim, as the wind cues' dust found);
	// the section is made once and then updated in place, a spent spore collapsing to a point.
	const int32 Quads = Spores.Num() * 3;
	TArray<FVector> V;
	TArray<FLinearColor> Col;
	V.Reserve(Quads * 4);
	Col.Reserve(Quads * 4);
	for (const FSpore& S : Spores)
	{
		const bool bLive = S.Age < S.Life;
		const float T = bLive ? S.Age / S.Life : 1.f;
		const float Size = bLive ? FMath::Lerp(S.Size0, S.Size1, 1.f - FMath::Square(1.f - T)) : 0.f;
		const float Alpha = bLive ? Tuning.SporeColor.A * S.Alpha * FMath::Clamp(T / 0.06f, 0.f, 1.f) * FMath::Pow(1.f - T, 1.5f) : 0.f;
		FLinearColor C = Tuning.SporeColor * S.Shade;
		C.A = Alpha * 0.45f;
		for (int32 q = 0; q < 3; ++q)
		{
			const float Sz = Size * (1.f - 0.3f * q);
			// The fly specks' corner order (FlySystem's AddQuad), so the quads face the camera.
			V.Append({ S.Pos + CamRight * Sz - CamUp * Sz, S.Pos - CamRight * Sz - CamUp * Sz, S.Pos + CamRight * Sz + CamUp * Sz, S.Pos - CamRight * Sz + CamUp * Sz });
			Col.Append({ C, C, C, C });
		}
	}
	if (SporeQuadCap != Quads)
	{
		TArray<int32> Tri;
		TArray<FVector> Nrm;
		TArray<FVector2D> UV;
		Tri.Reserve(Quads * 6);
		UV.Reserve(Quads * 4);
		Nrm.Init(-FRotationMatrix(CamRot).GetUnitAxis(EAxis::X), Quads * 4);
		for (int32 q = 0; q < Quads; ++q)
		{
			const int32 B = q * 4;
			Tri.Append({ B, B + 2, B + 1, B + 1, B + 2, B + 3 });
			UV.Append({ FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) });
		}
		SporeMesh->CreateMeshSection_LinearColor(0, V, Tri, Nrm, UV, {}, {}, {}, Col, {}, false, false);
		if (SporeMaterial) SporeMesh->SetMaterial(0, SporeMaterial);
		SporeQuadCap = Quads;
	}
	else
	{
		SporeMesh->UpdateMeshSection_LinearColor(0, V, {}, {}, {}, {}, {}, Col, {}, false);
	}
}

bool ABirdSystem::LineSees(const FVector& E, const FVector& P, const TArray<int32>* NearLeaves) const
{
	if (!Tree || !Tree->GetField().IsValid()) return false;
	const FTreeField& Field = Tree->GetField();
	double Hit = 1.0;
	if (Field.March(E, P, -FMath::Max(Tuning.PuffSightTwig, 0.f), Hit)) return false;
	// The last 1.5 m counts any wood (+2 cm): a line that grazes the puffball's own branch top does not see it.
	const FVector Dir = (P - E).GetSafeNormal();
	const double Last = FMath::Min(150.0, FVector::Dist(E, P) - 1.0);
	if (Last > 5.0 && Field.March(P - Dir * Last, P - Dir * 4.0, 2.0, Hit)) return false;
	// Leaves are not in the field: the blades growing round the puffball are tested one by one.
	if (NearLeaves)
	{
		const FLeafSet& Leaves = Tree->GetLeaves();
		for (int32 li : *NearLeaves)
		{
			const FTreeLeaf& L = Leaves.Get(li);
			if (L.Remaining <= 0.05f) continue;
			const double D0 = FVector::DotProduct(E - L.Origin, L.Normal), D1 = FVector::DotProduct(P - L.Origin, L.Normal);
			if (D0 * D1 > 0.0) continue;
			const double T = D0 / (D0 - D1);
			const FVector X = FMath::Lerp(E, P, T) - L.Origin;
			const float Along = (float)FVector::DotProduct(X, L.Dir);
			if (Along < 0.f || Along > L.Length) continue;
			if (FMath::Abs((float)FVector::DotProduct(X, L.Side)) <= L.HalfWidthAt(Along)) return false;
		}
	}
	return true;
}

void ABirdSystem::LeavesNear(int32 Branch, const FVector& Q, TArray<int32>& Out) const
{
	Out.Reset();
	if (!Tree) return;
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	const FLeafSet& Leaves = Tree->GetLeaves();
	auto AddFrom = [&](int32 b)
	{
		if (const TArray<int32>* On = Leaves.LeavesOnBranch(b))
		{
			for (int32 li : *On)
			{
				if (FVector::DistSquared(Leaves.Get(li).Origin, Q) < FMath::Square(400.0)) Out.Add(li);
			}
		}
	};
	AddFrom(Branch);
	for (int32 o = 0; o < Br.Num(); ++o)
	{
		if (Br[o].Parent != Branch || !Br[o].Bounds.IsValid || Br[o].Bounds.ComputeSquaredDistanceToPoint(Q) > FMath::Square(400.0)) continue;
		AddFrom(o);
		for (int32 g = 0; g < Br.Num(); ++g)
		{
			if (Br[g].Parent == o && Br[g].Bounds.IsValid && Br[g].Bounds.ComputeSquaredDistanceToPoint(Q) < FMath::Square(400.0)) AddFrom(g);
		}
	}
}

float ABirdSystem::SeenFrom(const TArray<FVector>& Eyes, const FVector& P, float* OutNearest, float* OutWeighted, const TArray<int32>* NearLeaves) const
{
	double Weighted = 0.0;
	const double Far = FMath::Max((double)Tuning.PuffSightFar, 1.0);
	if (!Tree || !Tree->GetField().IsValid()) return 0.f;
	const FTreeField& Field = Tree->GetField();
	const double Range2 = FMath::Square((double)Tuning.PuffSightRange);
	const double Twig = -FMath::Max(Tuning.PuffSightTwig, 0.f);
	int32 Seen = 0;
	double Nearest = TNumericLimits<double>::Max();
	for (const FVector& E : Eyes)
	{
		const double D2 = FVector::DistSquared(E, P);
		if (D2 > Range2) continue;
		if (!LineSees(E, P, NearLeaves)) continue;
		++Seen;
		// Close by counts a tenth, ramping to full at PuffSightFar.
		Weighted += FMath::Clamp((FMath::Sqrt(D2) - 500.0) / FMath::Max(Far - 500.0, 1.0), 0.1, 1.0);
		Nearest = FMath::Min(Nearest, D2);
	}
	if (OutNearest) *OutNearest = Seen > 0 ? (float)FMath::Sqrt(Nearest) : -1.f;
	if (OutWeighted) *OutWeighted = (float)(Weighted * FMath::Max(Tuning.PuffSightStep, 20.f) / 100.0);
	return Seen * FMath::Max(Tuning.PuffSightStep, 20.f) / 100.f;
}

void ABirdSystem::DebugBreathNow(int32 Index)
{
	if (!Puffballs.IsValidIndex(Index)) return;
	FPuffball& P = Puffballs[Index];
	const float Now = (float)FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.0);
	const float H = FMath::Frac(FMath::Sin(P.Look * 91.7f + 3.1f) * 43758.547f);
	const float Period = FMath::Lerp(FMath::Max(Tuning.BreathPeriodMin, 1.f), FMath::Max(Tuning.BreathPeriodMax, Tuning.BreathPeriodMin), H);
	const float Ph = Now + P.Look * Period * 3.1f + P.BreathShift;
	// Shift its clock so a new cycle starts now.
	P.BreathShift += Period - FMath::Fmod(Ph, Period);
	UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffBreath: puffball %d breathes now (every %.1f s)"), Index, Period);
}

void ABirdSystem::UpdateBreaths()
{
	if (!SporeMesh) return;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const int32 Per = FMath::Clamp(Tuning.BreathPuffs, 0, 12);
	if (!Tuning.bPuffballBreath || !ArePuffballsOn() || NumWhole() == 0 || Per == 0 || !PC || !PC->PlayerCameraManager)
	{
		if (BreathQuadCap > 0) SporeMesh->ClearMeshSection(2);
		BreathQuadCap = 0;
		return;
	}
	if (BreathSeen.Num() != Puffballs.Num()) BreathSeen.Init(-1, Puffballs.Num());
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
	const FVector CamRight = FRotationMatrix(CamRot).GetUnitAxis(EAxis::Y), CamUp = FRotationMatrix(CamRot).GetUnitAxis(EAxis::Z);
	const float Now = (float)FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.0);
	FVector WindDir = Wind ? Wind->GetDirection().GetSafeNormal2D() : FVector::ForwardVector;
	if (WindDir.IsNearlyZero()) WindDir = FVector::ForwardVector;
	const FVector Across = FVector::CrossProduct(FVector::UpVector, WindDir);
	const float Drift = Tuning.BreathDrift + Tuning.BreathDriftWind * (Wind ? FMath::Clamp(Wind->GetStrength(), 0.f, 1.5f) : 0.f);
	const float Life = FMath::Max(Tuning.BreathSeconds, 0.5f);
	const int32 Quads = Puffballs.Num() * Per * 3;
	TArray<FVector> V;
	TArray<FLinearColor> Col;
	V.Reserve(Quads * 4);
	Col.Reserve(Quads * 4);
	for (int32 i = 0; i < Puffballs.Num(); ++i)
	{
		const FPuffball& P = Puffballs[i];
		const bool bWhole = IsWhole(P);
		// Its own beat, 5 to 8 s, and its own phase (a fixed hash of the puffball; stateless, nothing to save).
		const float H = FMath::Frac(FMath::Sin(P.Look * 91.7f + 3.1f) * 43758.547f);
		const float Period = FMath::Lerp(FMath::Max(Tuning.BreathPeriodMin, 1.f), FMath::Max(Tuning.BreathPeriodMax, Tuning.BreathPeriodMin), H);
		const float Ph = Now + P.Look * Period * 3.1f + P.BreathShift;
		const int32 Index = FMath::FloorToInt(Ph / Period);
		const float T = Ph - Index * Period;
		const FVector Top = PuffTop(P);
		// The sound: once at each breath's start, at the pore, near enough to hear.
		if (bWhole && T < 0.25f && BreathSeen[i] != Index)
		{
			BreathSeen[i] = Index;
			if (Tuning.bPuffballBreathSound && FVector::DistSquared(Top, Cam) < FMath::Square(Tuning.BreathHearInner + Tuning.BreathHearRange) && !(Lines && Lines->GetSpeedFactor() > 1.5f))
			{
				static const bool bHave = FPaths::FileExists(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Leafline/AudioRaw/puffball_breath.wavraw")));
				if (bHave)
				{
					if (ULeaflineAudioSubsystem* Audio = LeafSound::Get(this)) Audio->PlayOneShotAtRange(TEXT("puffball_breath"), Top, Tuning.BreathVolume, Tuning.BreathHearInner, Tuning.BreathHearRange);
				}
			}
		}
		for (int32 k = 0; k < Per; ++k)
		{
			const float Hk = FMath::Frac(FMath::Sin((k + 1) * 17.31f + P.Look * 53.7f) * 24634.635f);
			const float Delay = k * 0.14f + Hk * 0.1f;
			const float L = Life - Delay;
			const float Age = T - Delay;
			const bool bLive = bWhole && Age > 0.f && Age < L;
			const float U = bLive ? Age / L : 0.f;
			// Out of the pore, rising and slowing, then drifting off downwind, a little apart from each other.
			const FVector Pos = Top + FVector::UpVector * (Tuning.BreathRise * (0.75f + 0.5f * Hk) * (1.f - FMath::Square(1.f - U)))
				+ WindDir * (Drift * U * L * 0.5f) + Across * ((Hk - 0.5f) * 30.f * U);
			const float Size = bLive ? FMath::Lerp(Tuning.BreathSize0, Tuning.BreathSize1, FMath::Sqrt(U)) * (0.8f + 0.4f * Hk) : 0.f;
			const float A = bLive ? Tuning.BreathColor.A * FMath::SmoothStep(0.f, 0.1f, U) * FMath::Pow(1.f - U, 1.3f) : 0.f;
			for (int32 q = 0; q < 3; ++q)
			{
				// Three nested soft quads (one quad of M_Exposure has a firm rim), the core paler: lit from above.
				FLinearColor C = Tuning.BreathColor * (1.f + 0.12f * q);
				C.A = A * (q == 0 ? 0.35f : q == 1 ? 0.5f : 0.7f);
				const float Sz = Size * (1.f - 0.28f * q);
				V.Append({ Pos + CamRight * Sz - CamUp * Sz, Pos - CamRight * Sz - CamUp * Sz, Pos + CamRight * Sz + CamUp * Sz, Pos - CamRight * Sz + CamUp * Sz });
				Col.Append({ C, C, C, C });
			}
		}
	}
	if (BreathQuadCap != Quads)
	{
		TArray<int32> Tri;
		TArray<FVector> Nrm;
		TArray<FVector2D> UV;
		Tri.Reserve(Quads * 6);
		UV.Reserve(Quads * 4);
		Nrm.Init(-FRotationMatrix(CamRot).GetUnitAxis(EAxis::X), Quads * 4);
		for (int32 q = 0; q < Quads; ++q)
		{
			const int32 B = q * 4;
			Tri.Append({ B, B + 2, B + 1, B + 1, B + 2, B + 3 });
			UV.Append({ FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) });
		}
		SporeMesh->CreateMeshSection_LinearColor(2, V, Tri, Nrm, UV, {}, {}, {}, Col, {}, false, false);
		if (SporeMaterial) SporeMesh->SetMaterial(2, SporeMaterial);
		BreathQuadCap = Quads;
	}
	else
	{
		SporeMesh->UpdateMeshSection_LinearColor(2, V, {}, {}, {}, {}, {}, Col, {}, false);
	}
}

void ABirdSystem::LogPuffballSides() const
{
	// O3 follow-up (main, 28 Nov): where the player's ants walk today (every line's route, a point every few metres), is
	// the nearest whole puffball behind wood? The pointer then points through it. Counted at the day's end, log only.
	if (!Lines || !Tree || !Tree->GetField().IsValid() || Puffballs.Num() == 0) return;
	const FTreeField& Field = Tree->GetField();
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	int32 Points = 0, Clear = 0, Trunk = 0, Other = 0, NoneWhole = 0;
	double NearSum = 0.0;
	for (const FColonyLine& L : Lines->GetLines())
	{
		double Run = 0.0;
		for (int32 k = 0; k < L.Route.Num(); ++k)
		{
			if (k > 0) Run += FVector::Dist(L.Route[k - 1].Pos, L.Route[k].Pos);
			if (k > 0 && k < L.Route.Num() - 1 && Run < 300.0) continue;
			Run = 0.0;
			const FVector P = L.Route[k].Pos + L.Route[k].Normal * 6.0;
			const FPuffball* Best = nullptr;
			double BestD = TNumericLimits<double>::Max();
			for (const FPuffball& Q : Puffballs)
			{
				if (Q.bBurst) continue;
				const double D = FVector::DistSquared(P, Q.Pos);
				if (D < BestD) { BestD = D; Best = &Q; }
			}
			if (!Best) { ++NoneWhole; continue; }
			++Points;
			NearSum += FMath::Sqrt(BestD);
			double Hit = 1.0;
			const FVector To = Best->Pos + Best->Normal * 6.0;
			if (!Field.March(P, To, 2.0, Hit)) { ++Clear; continue; }
			int32 B = INDEX_NONE;
			Field.Distance(FMath::Lerp(P, To, Hit), &B);
			// The wood first hit: the trunk (level 0) or a root counts as the trunk; anything else is a limb or branch.
			if (Br.IsValidIndex(B) && Br[B].Level <= 0) ++Trunk;
			else ++Other;
		}
	}
	UE_LOG(LogLeafline, Log, TEXT("Puffballs: day %d, along today's %d line routes (%d points 3 m apart): the nearest whole puffball in the open from %d, behind the trunk from %d (%.0f %%), behind a limb or branch from %d; mean %.1f m away%s"),
		Day, Lines->GetLines().Num(), Points, Clear, Trunk, Points ? 100.0 * Trunk / Points : 0.0, Other, Points ? NearSum / Points / 100.0 : 0.0,
		NoneWhole ? *FString::Printf(TEXT("; %d points with none whole"), NoneWhole) : TEXT(""));
}

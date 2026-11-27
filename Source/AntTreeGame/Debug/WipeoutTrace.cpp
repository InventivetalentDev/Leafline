// Gust wipe-out trace (docs/reviews/wipeouts.md). Leaf.WipeoutLog 1; reads only.
#include "Debug/WipeoutTrace.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Tree/TreeActor.h"
#include "World/WindSystem.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarWipeoutLog(TEXT("Leaf.WipeoutLog"), 0,
		TEXT("Leaf.WipeoutLog 0|1: log each line's route exposure and every laden ant's passage through stretches where a full gust would blow its piece off (docs/reviews/wipeouts.md). Reads only. Off by default."),
		ECVF_Default);

	constexpr double SampleEvery = 0.1; // sim s

	const TCHAR* PhaseName(EWindPhase P)
	{
		switch (P)
		{
		case EWindPhase::Calm: return TEXT("calm");
		case EWindPhase::Warning: return TEXT("warning");
		case EWindPhase::Rising: return TEXT("rising");
		case EWindPhase::Holding: return TEXT("holding");
		case EWindPhase::Falling: return TEXT("falling");
		}
		return TEXT("?");
	}

	const TCHAR* WipeoutLevelName(int32 Level)
	{
		switch (Level)
		{
		case -2: return TEXT("ground");
		case -1: return TEXT("root");
		case 0: return TEXT("trunk");
		case 1: return TEXT("limb");
		case 2: return TEXT("bough");
		case 3: return TEXT("twig");
		}
		return TEXT("branch");
	}

	const TCHAR* LabelFor(const AWindSystem* Wind, float Ratio)
	{
		return Ratio >= 1.f ? TEXT("too big") : Ratio >= Wind->Tuning.RiskyRatio ? TEXT("risky") : TEXT("safe");
	}

	/** AWindSystem::GetExposure with the wind blowing toward Dir; bOpen: no bark upwind within the shelter distance. */
	float ExposureToward(const ATreeActor* Tree, const AWindSystem* Wind, const FVector& P, const FVector& N, const FVector& Dir, bool* bOpen = nullptr)
	{
		if (bOpen) *bOpen = true;
		if (Tree->FindKnotAt(P) != INDEX_NONE) return 0.f;
		const float Facing = FMath::Clamp(FVector::DotProduct(N, -Dir) * 0.5f + 0.5f, 0.f, 1.f);
		const FVector Start = P + N * 25.0;
		double HitT;
		if (Tree->GetField().March(Start, Start - Dir * Wind->Tuning.ShelterDistance, 5.0, HitT) && HitT < 1.0)
		{
			if (bOpen) *bOpen = false;
			return Facing * Wind->Tuning.ShelterFactor;
		}
		return Facing;
	}

	/** Where a point is: height, branch and its level, and the angle between the bark's normal and upwind. */
	FString Where(const ATreeActor* Tree, const FVector& P, const FVector& N, const FVector& Dir)
	{
		int32 Branch = INDEX_NONE;
		Tree->GetField().Distance(P, &Branch);
		const TArray<FTreeBranch>& Bs = Tree->GetSkeleton().Branches;
		const int32 Level = Bs.IsValidIndex(Branch) ? Bs[Branch].Level : -2;
		const float Facing = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(N, -Dir), -1.0, 1.0)));
		return FString::Printf(TEXT("height %.1f m, %s %d, facing %.0f deg from upwind"), P.Z / 100.0, WipeoutLevelName(Level), Branch, Facing);
	}

	struct FProfile
	{
		TArray<float> Dist; // cm from the nest, per route point
		float Length = 0.f;
	};
	TMap<int32, FProfile> Profiles; // today's lines, by number

	float DistAlong(const FProfile& Prof, const TArray<FTrailPoint>& Route, const FVector& P)
	{
		int32 Best = 0;
		double BestD = TNumericLimits<double>::Max();
		for (int32 k = 0; k < Route.Num(); ++k)
		{
			const double D = FVector::DistSquared(Route[k].Pos, P);
			if (D < BestD) { BestD = D; Best = k; }
		}
		return Prof.Dist.IsValidIndex(Best) ? Prof.Dist[Best] : 0.f;
	}

	struct FPass
	{
		bool bIn = false;
		float D0 = 0.f, D1 = 0.f;
		double T0 = 0.0;
		EWindPhase Phase0 = EWindPhase::Calm;
		float S0 = 0.f;
		float MaxNow = 0.f;   // force / hold reached in the stretch
		float MaxE = 0.f;
		float DAtMaxE = 0.f;
		FVector PAtMaxE = FVector::ZeroVector, NAtMaxE = FVector::UpVector;
		uint8 Phases = 0;
	};

	struct FTraced
	{
		TWeakObjectPtr<const AAntPawn> Ant;
		FString Who;
		int32 Id = 0;
		int32 Line = 0;
		float Length = 0.f;   // the line's route, cm
		double Start = 0.0;
		double NextSample = 0.0;
		float StartD = 0.f, LastD = 0.f;
		float Ratio = 0.f;    // the piece's risk ratio (the cut arc's label)
		bool bSeen = false;
		int32 Crossed = 0;
		double InTime = 0.0;
		float WorstNow = 0.f, WorstE = 0.f, WorstD = 0.f;
		FPass Pass;
	};
	TMap<uint32, FTraced> Traced; // by the pawn's unique id (a recruit's pawn lives for one trip)

	FString PhaseList(uint8 Bits)
	{
		FString S;
		for (int32 p = 0; p < 5; ++p)
		{
			if (!(Bits & (1 << p))) continue;
			if (!S.IsEmpty()) S += TEXT("+");
			S += PhaseName(static_cast<EWindPhase>(p));
		}
		return S;
	}

	void LogPass(const ATreeActor* Tree, const AWindSystem* Wind, FTraced& T, double SimTime, const TCHAR* Result)
	{
		FPass& P = T.Pass;
		if (!P.bIn) return;
		const double Dt = SimTime - P.T0;
		++T.Crossed;
		T.InTime += Dt;
		UE_LOG(LogLeafline, Log, TEXT("Wipeout pass: line %d %s %d: exposed stretch %.1f..%.1f m from the nest (route %.1f m), %.1f s in it, exposure up to %.2f at %.1f m (%s); wind entering %s %.2f, leaving %s %.2f, phases %s; worst force/hold %.2f (piece ratio %.2f); %s"),
			T.Line, *T.Who, T.Id, P.D0 / 100.f, P.D1 / 100.f, T.Length / 100.f, Dt, P.MaxE, P.DAtMaxE / 100.f,
			*Where(Tree, P.PAtMaxE, P.NAtMaxE, Wind->GetDirection()), PhaseName(P.Phase0), P.S0, PhaseName(Wind->GetPhase()), Wind->GetStrength(),
			*PhaseList(P.Phases), P.MaxNow, T.Ratio, Result);
		P = FPass();
	}
}

namespace WipeoutTrace
{
	bool IsOn()
	{
		return CVarWipeoutLog.GetValueOnGameThread() > 0;
	}

	void DayStart()
	{
		Profiles.Reset();
		Traced.Reset();
	}

	void LineLaid(const ATreeActor* Tree, const AWindSystem* Wind, float GripMul, int32 LineNumber, int32 Worker,
		const TArray<FTrailPoint>& Route, float TemplateSize, float DiameterCm)
	{
		if (!Tree || !Wind || Route.Num() < 2) return;
		FProfile& Prof = Profiles.FindOrAdd(LineNumber);
		Prof.Dist.SetNum(Route.Num());
		Prof.Dist[0] = 0.f;
		for (int32 k = 1; k < Route.Num(); ++k) Prof.Dist[k] = Prof.Dist[k - 1] + (float)FVector::Dist(Route[k - 1].Pos, Route[k].Pos);
		Prof.Length = Prof.Dist.Last();

		const float Ratio = Wind->PredictRiskRatio(DiameterCm, GripMul);
		const float Wander = Wind->Tuning.DirectionWanderDeg;
		const FVector Dirs[3] = {
			FRotator(0.f, Wind->GetBaseYaw(), 0.f).Vector(),
			FRotator(0.f, Wind->GetBaseYaw() - Wander, 0.f).Vector(),
			FRotator(0.f, Wind->GetBaseYaw() + Wander, 0.f).Vector() };
		// Per point: exposure in the base direction and the most of the three.
		TArray<float> E0, EMax;
		E0.SetNum(Route.Num());
		EMax.SetNum(Route.Num());
		int32 Worst = 0, Worst0 = 0;
		for (int32 k = 0; k < Route.Num(); ++k)
		{
			const FVector N = Route[k].Normal.GetSafeNormal();
			E0[k] = ExposureToward(Tree, Wind, Route[k].Pos, N, Dirs[0]);
			EMax[k] = FMath::Max3(E0[k], ExposureToward(Tree, Wind, Route[k].Pos, N, Dirs[1]), ExposureToward(Tree, Wind, Route[k].Pos, N, Dirs[2]));
			if (EMax[k] > EMax[Worst]) Worst = k;
			if (E0[k] > E0[Worst0]) Worst0 = k;
		}
		bool bOpen = true;
		ExposureToward(Tree, Wind, Route[Worst0].Pos, Route[Worst0].Normal.GetSafeNormal(), Dirs[0], &bOpen);
		const int32 Cut = Route.Num() - 1;
		UE_LOG(LogLeafline, Log, TEXT("Wipeout route: line %d (worker %d), %.1f m, template %.2f (%.0f cm), peak force %.3f, grip x%.2f: risk ratio %.2f (cut arc: %s); a full gust blows it off where exposure > %.2f. Worst exposure %.2f at %.1f m from the nest (%s, %s), %.2f with the wander; at the cut %.2f"),
			LineNumber, Worker, Prof.Length / 100.f, TemplateSize, DiameterCm, Wind->GetPeakForce(), GripMul, Ratio, LabelFor(Wind, Ratio),
			Ratio > 0.f ? 1.f / Ratio : 0.f, E0[Worst0], Prof.Dist[Worst0] / 100.f, *Where(Tree, Route[Worst0].Pos, Route[Worst0].Normal.GetSafeNormal(), Dirs[0]),
			bOpen ? TEXT("open") : TEXT("sheltered upwind"), EMax[Worst], E0[Cut]);

		// Stretches where a full gust blows the template piece off, in the base direction or with the wander either way
		// (gaps under 1 m joined).
		struct FStretch { int32 A, B; };
		TArray<FStretch> Stretches;
		for (int32 k = 0; k < Route.Num(); ++k)
		{
			if (EMax[k] * Ratio <= 1.f) continue;
			if (Stretches.Num() && Prof.Dist[k] - Prof.Dist[Stretches.Last().B] < 100.f) Stretches.Last().B = k;
			else Stretches.Add({ k, k });
		}
		float Total = 0.f;
		for (int32 s = 0; s < Stretches.Num(); ++s)
		{
			const FStretch& St = Stretches[s];
			int32 M = St.A;
			int32 Base = 0;
			for (int32 k = St.A; k <= St.B; ++k)
			{
				if (EMax[k] > EMax[M]) M = k;
				if (E0[k] * Ratio > 1.f) ++Base;
			}
			const float Len = Prof.Dist[St.B] - Prof.Dist[St.A];
			Total += Len;
			UE_LOG(LogLeafline, Log, TEXT("Wipeout route: line %d stretch %d: %.1f..%.1f m from the nest (%.1f m to the cut), %.1f m long, %d of %d points over in the base direction; exposure up to %.2f (base %.2f) at %.1f m (%s); heights %.1f..%.1f m"),
				LineNumber, s + 1, Prof.Dist[St.A] / 100.f, Prof.Dist[St.B] / 100.f, (Prof.Length - Prof.Dist[St.B]) / 100.f, Len / 100.f, Base, St.B - St.A + 1,
				EMax[M], E0[M], Prof.Dist[M] / 100.f, *Where(Tree, Route[M].Pos, Route[M].Normal.GetSafeNormal(), Dirs[0]),
				Route[St.A].Pos.Z / 100.0, Route[St.B].Pos.Z / 100.0);
		}
		UE_LOG(LogLeafline, Log, TEXT("Wipeout route: line %d: %d exposed stretches, %.1f m in all of %.1f m"), LineNumber, Stretches.Num(), Total / 100.f, Prof.Length / 100.f);
	}

	void Laden(const ATreeActor* Tree, const AWindSystem* Wind, float GripMul, const AAntPawn* Ant, const TCHAR* Who, int32 Id,
		int32 LineNumber, const TArray<FTrailPoint>& Route, double SimTime)
	{
		if (!Tree || !Wind || !Ant || Route.Num() < 2) return;
		const FProfile* Prof = Profiles.Find(LineNumber);
		if (!Prof || Prof->Dist.Num() != Route.Num()) return;
		FTraced& T = Traced.FindOrAdd(Ant->GetUniqueID());
		T.bSeen = true;
		const UAntMovementComponent* M = Ant->GetAntMovement();
		const FVector P = M->GetSurfacePosition();
		const FVector N = M->GetSurfaceNormal();
		if (!T.Ant.IsValid())
		{
			T.Ant = Ant;
			T.Who = Who;
			T.Id = Id;
			T.Line = LineNumber;
			T.Length = Prof->Length;
			T.Start = SimTime;
			T.NextSample = SimTime;
			T.Ratio = Wind->PredictRiskRatio(Ant->DiameterForSize(Ant->GetCarriedSize()), GripMul);
			T.StartD = DistAlong(*Prof, Route, P);
		}
		if (SimTime + 1e-9 < T.NextSample) return;
		T.NextSample = SimTime + SampleEvery;
		const float D = DistAlong(*Prof, Route, P);
		T.LastD = D;
		const float E = Wind->GetExposure(P, N);
		const float S = Wind->GetStrength();
		const float Now = S * E * T.Ratio; // force over hold, as the blow-off test computes it
		if (Now > T.WorstNow) { T.WorstNow = Now; T.WorstE = E; T.WorstD = D; }
		if (E * T.Ratio > 1.f)
		{
			FPass& Pass = T.Pass;
			if (!Pass.bIn)
			{
				Pass.bIn = true;
				Pass.D0 = D;
				Pass.T0 = SimTime;
				Pass.Phase0 = Wind->GetPhase();
				Pass.S0 = S;
			}
			Pass.D1 = D;
			Pass.MaxNow = FMath::Max(Pass.MaxNow, Now);
			Pass.Phases |= 1 << static_cast<int32>(Wind->GetPhase());
			if (E > Pass.MaxE)
			{
				Pass.MaxE = E;
				Pass.DAtMaxE = D;
				Pass.PAtMaxE = P;
				Pass.NAtMaxE = N;
			}
		}
		else if (T.Pass.bIn)
		{
			LogPass(Tree, Wind, T, SimTime, TEXT("passed"));
		}
	}

	void EndStep(const ATreeActor* Tree, const AWindSystem* Wind, double SimTime)
	{
		if (!Tree || !Wind) return;
		for (auto It = Traced.CreateIterator(); It; ++It)
		{
			FTraced& T = It.Value();
			if (T.bSeen)
			{
				T.bSeen = false;
				continue;
			}
			const AAntPawn* Ant = T.Ant.Get();
			bool bLost = false;
			float D = T.LastD, E = -1.f;
			if (Ant && !Ant->IsVanishing() && !Ant->IsCarrying())
			{
				const EAntState St = Ant->GetAntMovement()->GetState();
				bLost = St == EAntState::Falling || St == EAntState::WalkingHome;
				if (bLost)
				{
					// Blown off this step: where it stood (the blow-off moves nothing until the next step).
					const FVector P = Ant->GetAntMovement()->GetSurfacePosition();
					const FVector N = Ant->GetAntMovement()->GetSurfaceNormal();
					E = Wind->GetExposure(P, N); // D stays the last sample's (at most a tenth of a sim second old)
					if (!T.Pass.bIn)
					{
						// Lost between two samples: open the stretch here so the line below names it.
						T.Pass.bIn = true;
						T.Pass.D0 = T.Pass.D1 = D;
						T.Pass.T0 = SimTime;
						T.Pass.Phase0 = Wind->GetPhase();
						T.Pass.S0 = Wind->GetStrength();
						T.Pass.MaxE = E;
						T.Pass.DAtMaxE = D;
						T.Pass.PAtMaxE = P;
						T.Pass.NAtMaxE = N;
					}
					T.Pass.MaxNow = FMath::Max(T.Pass.MaxNow, Wind->GetStrength() * E * T.Ratio);
					T.Pass.Phases |= 1 << static_cast<int32>(Wind->GetPhase());
				}
			}
			const FString Result = bLost ? FString::Printf(TEXT("blown off at %.1f m (exposure %.2f, wind %s %.2f)"), D / 100.f, E, PhaseName(Wind->GetPhase()), Wind->GetStrength())
				: FString(TEXT("passed"));
			LogPass(Tree, Wind, T, SimTime, *Result);
			const double Laden = SimTime - T.Start;
			const float Covered = FMath::Abs(T.StartD - D);
			UE_LOG(LogLeafline, Log, TEXT("Wipeout trip: line %d %s %d: %s after %.1f s laden, %.1f m home from %.1f m (%.0f cm/s); piece ratio %.2f; crossed %d exposed stretches, %.1f s in them; worst force/hold %.2f at %.1f m (exposure %.2f)"),
				T.Line, *T.Who, T.Id, bLost ? *FString::Printf(TEXT("blown off at %.1f m"), D / 100.f) : TEXT("home"), Laden, Covered / 100.f, T.StartD / 100.f,
				Laden > 0.0 ? Covered / Laden : 0.0, T.Ratio, T.Crossed, T.InTime, T.WorstNow, T.WorstD / 100.f, T.WorstE);
			It.RemoveCurrent();
		}
	}
}

// Console commands for the line: recruits, patches, the harvest, and the unattended tests in docs/briefs/the-line.md.
#include "AntTreeGame.h"
#include "Algo/Reverse.h"
#include "Debug/LeafDebug.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Colony/LineSystem.h"
#include "Colony/NestActor.h"
#include "Colony/TrailNetwork.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Game/LeaflineGameInstance.h"
#include "Game/LeaflinePlayerController.h"
#include "Ant/AntCamera.h"
#include "HAL/IConsoleManager.h"
#include "Tree/TreeActor.h"
#include "Tree/TreeField.h"
#include "Tree/TreeSkeleton.h"
#include "World/DayDirector.h"
#include "World/FlySystem.h"
#include "World/WindSystem.h"
#include "World/BirdSystem.h"

namespace
{
	ALineSystem* LinesOf(UWorld* World) { return World ? ALineSystem::Get(World) : nullptr; }

	/** Leaves for test lines: cuttable, in the lowest leafy band (short trips), on the chosen side of the trunk. */
	TArray<int32> PickTestLeaves(UWorld* World, int32 Count, const FString& Side, int32 Seed)
	{
		TArray<int32> Out;
		ATreeActor* Tree = ATreeActor::Get(World);
		const AWindSystem* Wind = AWindSystem::Get(World);
		if (!Tree) return Out;
		const FLeafSet& Leaves = Tree->GetLeaves();
		const FVector Axis = Tree->GetSkeleton().TrunkBase;
		const float Low = Tree->Params.LowestLeafyHeight;
		const FVector Upwind = Wind ? -Wind->GetDirection().GetSafeNormal2D() : FVector::ForwardVector;
		// Leaves in the lowest leafy band, ranked by which way they face from the trunk; "exposed" takes the quarter
		// facing most into the wind, "sheltered" the quarter facing most away.
		TArray<TPair<double, int32>> Ranked;
		// "climb" (one tree per stage): the lowest leaves that still give a piece, lowest first and no two on one branch, as a
		// player takes the easy ones first and climbs as they run out.
		if (Side == TEXT("climb"))
		{
			// Ranked by the height where the leaf's bough starts (a twig's parent bough), then by the leaf's own height, so
			// the colony strips the lowest boughs one by one, as a player who sees boughs would.
			const FTreeSkeleton& Sk = Tree->GetSkeleton();
			auto BoughStartZ = [&Sk](int32 Branch)
			{
				int32 B = Branch;
				while (Sk.Branches.IsValidIndex(B) && Sk.Branches[B].Level > 2 && Sk.Branches[B].Parent != INDEX_NONE) B = Sk.Branches[B].Parent;
				return Sk.Branches.IsValidIndex(B) && Sk.Branches[B].Samples.Num() > 0 ? (float)Sk.Branches[B].Samples[0].Z : 0.f;
			};
			TArray<TPair<float, int32>> ByHeight;
			for (int32 i = 0; i < Leaves.Num(); ++i)
			{
				if (Leaves.PiecesLeft(i, 0.3f, 0.38f) > 0) ByHeight.Add({ BoughStartZ(Leaves.Get(i).Branch) * 4.f + (float)Leaves.Get(i).Base.Z, i });
			}
			ByHeight.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
			TSet<int32> Used;
			for (const TPair<float, int32>& H : ByHeight)
			{
				if (Out.Num() >= Count) break;
				const int32 Branch = Leaves.Get(H.Value).Branch;
				if (Used.Contains(Branch)) continue;
				Used.Add(Branch);
				Out.Add(H.Value);
			}
			UE_LOG(LogLeafline, Log, TEXT("Test leaves: %d live; climbing picks from %.1f m"), ByHeight.Num(), Out.Num() > 0 ? Leaves.Get(Out[0]).Base.Z / 100.f : 0.f);
			return Out;
		}
		const float Ceiling = Low + 1500.f;
		for (int32 i = 0; i < Leaves.Num(); ++i)
		{
			const FTreeLeaf& L = Leaves.Get(i);
			if (!L.CanCut() || L.Base.Z > Ceiling) continue;
			const FVector Out2D = (L.Base - Axis).GetSafeNormal2D();
			Ranked.Add({ FVector::DotProduct(Out2D, Upwind), i });
		}
		Ranked.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key > B.Key; });
		TArray<int32> Candidates;
		const int32 Quarter = FMath::Max(1, Ranked.Num() / 4);
		for (int32 k = 0; k < Ranked.Num(); ++k)
		{
			if (Side == TEXT("exposed") && k >= Quarter) break;
			if (Side == TEXT("sheltered") && k < Ranked.Num() - Quarter) continue;
			Candidates.Add(Ranked[k].Value);
		}
		UE_LOG(LogLeafline, Log, TEXT("Test leaves: %d in the low band, %d candidates on the %s side"), Ranked.Num(), Candidates.Num(), *Side);
		FRandomStream R(Seed);
		// Spread the picks: no two on the same branch.
		TSet<int32> Branches;
		for (int32 Try = 0; Try < 400 && Out.Num() < Count && Candidates.Num() > 0; ++Try)
		{
			const int32 Leaf = Candidates[R.RandRange(0, Candidates.Num() - 1)];
			const int32 Branch = Leaves.Get(Leaf).Branch;
			if (Branches.Contains(Branch)) continue;
			Branches.Add(Branch);
			Out.Add(Leaf);
		}
		return Out;
	}

	/**
	 * A test scout's walk: over the ground from the nest to the trunk, round and up the trunk to the leaf's limb, then
	 * along the top of each branch (limb, bough, twig) to the leaf's base. Guide points are projected onto the walking
	 * field and subdivided to at most 12 cm apart. Rough, but every point is on the bark, which is all a follower needs.
	 */
	bool BuildTestWalk(const ATreeActor* Tree, const FVector& NestLoc, int32 Leaf, TArray<FTrailPoint>& Out)
	{
		const FTreeField& F = Tree->GetField();
		const FTreeSkeleton& S = Tree->GetSkeleton();
		if (Leaf < 0 || Leaf >= Tree->GetLeaves().Num()) return false;
		const FTreeLeaf& TL = Tree->GetLeaves().Get(Leaf);
		auto Project = [&F](FVector P)
		{
			for (int32 k = 0; k < 6; ++k) P -= F.Gradient(P).GetSafeNormal() * F.Distance(P);
			return P;
		};
		TArray<int32> Chain;
		for (int32 b = TL.Branch; S.Branches.IsValidIndex(b); b = S.Branches[b].Parent) Chain.Insert(b, 0);
		if (Chain.Num() < 2 || S.Branches[Chain[0]].Level != 0) return false;
		TArray<FVector> Guides;
		const FVector NestPos = Project(NestLoc + FVector(0, 0, 20));
		Guides.Add(NestPos);
		// Up the trunk, turning round it from the nest's side to the side the next branch leaves from.
		const FTreeBranch& Trunk = S.Branches[Chain[0]];
		const FTreeBranch& First = S.Branches[Chain[1]];
		const float TEnd = First.ParentT;
		float R0;
		const FVector Foot = TreeSkeleton::SampleAt(Trunk, 0.f, &R0, nullptr);
		float TStart = 0.f;
		for (int32 k = 0; k < Trunk.Samples.Num(); ++k)
		{
			if (Trunk.Samples[k].Z > NestPos.Z + 60.0) { TStart = Trunk.SampleDist[k] / FMath::Max(Trunk.Length(), 1.f); break; }
		}
		const FVector AxisAtFoot = TreeSkeleton::SampleAt(Trunk, TStart, nullptr, nullptr);
		FVector DirFrom = (NestPos - AxisAtFoot).GetSafeNormal2D();
		const FVector AxisAtJoin = TreeSkeleton::SampleAt(Trunk, TEnd, nullptr, nullptr);
		const FVector ChildOut = First.Samples.Num() > 3 ? First.Samples[3] : First.Samples.Last();
		FVector DirTo = (ChildOut - AxisAtJoin).GetSafeNormal2D();
		if (DirFrom.IsNearlyZero()) DirFrom = FVector::ForwardVector;
		if (DirTo.IsNearlyZero()) DirTo = DirFrom;
		const float AFrom = FMath::Atan2(DirFrom.Y, DirFrom.X);
		float ATo = FMath::Atan2(DirTo.Y, DirTo.X);
		while (ATo - AFrom > PI) ATo -= 2.f * PI;
		while (ATo - AFrom < -PI) ATo += 2.f * PI;
		const int32 Steps = FMath::Max(8, FMath::CeilToInt((TEnd - TStart) * Trunk.Length() / 40.f));
		for (int32 k = 0; k <= Steps; ++k)
		{
			const float U = float(k) / Steps;
			float R;
			const FVector C = TreeSkeleton::SampleAt(Trunk, FMath::Lerp(TStart, TEnd, U), &R, nullptr);
			// Round the trunk near the ground, then straight up the side the branch leaves from.
			const float A = FMath::Lerp(AFrom, ATo, FMath::SmoothStep(0.f, 1.f, FMath::Min(U * 8.f, 1.f)));
			Guides.Add(Project(C + FVector(FMath::Cos(A), FMath::Sin(A), 0.0) * (R + 60.0)));
		}
		// Along the top of each branch to the next junction, and the last one to the leaf.
		for (int32 c = 1; c < Chain.Num(); ++c)
		{
			const FTreeBranch& B = S.Branches[Chain[c]];
			const float Len = FMath::Max(B.Length(), 1.f);
			float ParentR = 0.f;
			TreeSkeleton::SampleAt(S.Branches[Chain[c - 1]], B.ParentT, &ParentR, nullptr);
			const float S0 = FMath::Min(ParentR + 10.f, Len);
			const float S1 = c + 1 < Chain.Num() ? S.Branches[Chain[c + 1]].ParentT * Len : FMath::Clamp(TL.BranchS, S0, Len);
			const int32 N = FMath::Max(2, FMath::CeilToInt(FMath::Abs(S1 - S0) / 30.f));
			for (int32 k = 0; k <= N; ++k)
			{
				float R;
				FVector Tan;
				const FVector C = TreeSkeleton::SampleAt(B, FMath::Lerp(S0, S1, float(k) / N) / Len, &R, &Tan);
				FVector Top = FVector::UpVector - Tan * FVector::DotProduct(FVector::UpVector, Tan);
				if (Top.SizeSquared() < 1e-4) Top = FVector::ForwardVector - Tan * FVector::DotProduct(FVector::ForwardVector, Tan);
				Guides.Add(Project(C + Top.GetSafeNormal() * (R + 30.0)));
			}
		}
		Guides.Add(Project(TL.Base));
		// Subdivide long steps by projecting midpoints.
		Out.Reset();
		auto Emit = [&](const FVector& P) { Out.Add({ P, F.Gradient(P).GetSafeNormal() }); };
		Emit(Guides[0]);
		for (int32 g = 1; g < Guides.Num(); ++g)
		{
			const FVector A = Out.Last().Pos, B = Guides[g];
			const int32 N = FMath::Max(1, FMath::CeilToInt(FVector::Dist(A, B) / 12.0));
			for (int32 k = 1; k <= N; ++k) Emit(Project(FMath::Lerp(A, B, double(k) / N)));
		}
		return Out.Num() > 2;
	}

	/**
	 * Lays test lines at once: each scout's trail is a walk over the bark from the nest to a chosen leaf (the branch-
	 * graph approach, so recruits have a real route), then it cuts and is sent home. Returns lines laid.
	 */
	/** HeldOut: if given, the last scout cuts its piece but is not sent home (it stays out under control, so the shift goes on).
	 *  bRouteCut (AutoPlay's routecut, R1): each scout cuts the largest piece the route-aware cut arc labels safe in any gust
	 *  or safe on this trail (World/RouteRisk.h), judged on its own trail and its line's leaves, instead of Size. */
	int32 LayTestLines(UWorld* World, int32 Count, float Size, const FString& Side, int32 Seed, AAntPawn** HeldOut = nullptr, bool bRouteCut = false)
	{
		ADayDirector* D = ADayDirector::Get(World);
		ATreeActor* Tree = ATreeActor::Get(World);
		if (!D || !Tree || !D->GetNest() || !D->GetTrails()) return 0;
		const TArray<int32> Picks = PickTestLeaves(World, Count, Side, Seed);
		int32 Laid = 0;
		for (int32 PickIdx = 0; PickIdx < Picks.Num(); ++PickIdx)
		{
			const int32 Leaf = Picks[PickIdx];
			AAntPawn* Ant = D->DebugTakeNextScout();
			if (!Ant) break;
			TArray<FTrailPoint> Walk;
			if (!BuildTestWalk(Tree, D->GetNest()->GetActorLocation(), Leaf, Walk))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestLines: no test walk to leaf %d"), Leaf);
				continue;
			}
			for (const FTrailPoint& P : Walk) D->GetTrails()->AddPoint(Ant->GetPathIndex(), P.Pos, P.Normal);
			Ant->GetAntMovement()->TeleportTo(Walk.Last().Pos, Walk.Last().Pos - Walk[Walk.Num() - 2].Pos);
			float CutSize = Size;
			if (bRouteCut)
			{
				// Largest first, in hundredths, up to what the leaf allows: the first size the arc does not call too big.
				const float Cap = FMath::Min(Tree->LeafSizeCap(Leaf, Ant->Cut.LeafUsePerCut), 1.f);
				RouteRisk::FJudgement Chosen;
				for (int32 i = FMath::FloorToInt(Cap * 100.f + 1e-3f); i >= 1 && i / 100.f >= Ant->Cut.MinSize - 1e-4f; --i)
				{
					const RouteRisk::FJudgement J = Ant->JudgeRoute(Leaf, i / 100.f);
					if (J.bValid && J.Label != RouteRisk::ELabel::TooBig)
					{
						Chosen = J;
						break;
					}
				}
				const bool bFound = Chosen.bValid;
				if (!bFound) Chosen = Ant->JudgeRoute(Leaf, Ant->Cut.MinSize);
				CutSize = Chosen.bValid ? Chosen.Size : Ant->Cut.MinSize;
				UE_LOG(LogLeafline, Log, TEXT("AutoPlay: worker %d leaf %d route cut %.2f%s (the day's size was %.2f): %s"), Ant->GetWorkerIndex(), Leaf,
					CutSize, bFound ? TEXT("") : TEXT(", no size is safe on this trail: the smallest"), Size, *RouteRisk::Describe(Chosen));
			}
			if (!Ant->DebugCutLeaf(Leaf, CutSize))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestLines: could not cut leaf %d"), Leaf);
				continue;
			}
			if (HeldOut && PickIdx == Picks.Num() - 1)
			{
				*HeldOut = Ant;
				UE_LOG(LogLeafline, Log, TEXT("Leaf.TestLines: worker %d stays out at leaf %d with its piece"), Ant->GetWorkerIndex(), Leaf);
				continue;
			}
			D->SendHome(Ant);
			++Laid;
		}
		UE_LOG(LogLeafline, Log, TEXT("Leaf.TestLines: %d of %d lines laid (size %.2f, %s side)"), Laid, Count, Size, *Side);
		return Laid;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdRecruits(
		TEXT("Leaf.Recruits"),
		TEXT("Leaf.Recruits 0|1: the line's off switch (recruits, harvest, Brood row, milestone set). The pool follows from the next day."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ADayDirector* D = ADayDirector::Get(World);
			if (!D) return;
			D->SetRecruitsOn(Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !D->AreRecruitsOn());
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdStartDay(
		TEXT("Leaf.StartDay"),
		TEXT("Leaf.StartDay <day> [seed]: start that day now (seed from the day unless given), e.g. after Leaf.ResetSave for repeatable tests."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ADayDirector* D = ADayDirector::Get(World);
			if (!D || Args.Num() < 1) return;
			D->StartDay(FCString::Atoi(*Args[0]), Args.Num() > 1 ? FCString::Atoi(*Args[1]) : -1);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPool(
		TEXT("Leaf.Pool"),
		TEXT("Leaf.Pool <n>: force the recruit pool from the next day (-1: back to the Brood upgrade)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ALineSystem* L = LinesOf(World);
			if (!L) return;
			const int32 N = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : -1;
			L->SetPoolOverride(N);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.Pool %d (from the next day)"), N);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdHarvest(
		TEXT("Leaf.Harvest"),
		TEXT("Leaf.Harvest: end the shifts now (waiting scouts stay home, a scout with a piece is sent home) and go to the harvest."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ADayDirector* D = ADayDirector::Get(World)) D->ForceHarvest();
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdSkip(
		TEXT("Leaf.SkipHarvest"),
		TEXT("Leaf.SkipHarvest: skip the running harvest, as the confirm button does."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ADayDirector* D = ADayDirector::Get(World)) D->SkipHarvest();
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdAtSim(
		TEXT("Leaf.AtSim"),
		TEXT("Leaf.AtSim <seconds> <command...>: run a console command at that sim time of the day (fixed steps), for repeatable tests."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ALineSystem* L = LinesOf(World);
			if (!L || Args.Num() < 2) return;
			FString Cmd;
			for (int32 k = 1; k < Args.Num(); ++k) Cmd += (k > 1 ? TEXT(" ") : TEXT("")) + Args[k];
			L->ScheduleAtSim(FCString::Atod(*Args[0]), Cmd);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdCycle(
		TEXT("Leaf.Cycle"),
		TEXT("Leaf.Cycle: the cycle button (Tab): next worker during shifts, next view during the harvest."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ADayDirector* D = ADayDirector::Get(World)) D->CycleWorker();
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPatch(
		TEXT("Leaf.Patch"),
		TEXT("Leaf.Patch [leaf] [size]: log the patch around the leaf in reach (or the given leaf): leaves, pieces, richness."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ALineSystem* L = LinesOf(World);
			ATreeActor* Tree = ATreeActor::Get(World);
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
			if (!L || !Tree) return;
			int32 Leaf = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : INDEX_NONE;
			if (Leaf == INDEX_NONE && Ant)
			{
				Leaf = Ant->GetLeafInReach();
				if (Leaf == INDEX_NONE) Leaf = Tree->FindLeafNear(Ant->GetActorTransform().TransformPosition(Ant->MandibleOffset), Ant->Cut.Reach * 2.f);
			}
			const float Size = Args.Num() > 1 ? FCString::Atof(*Args[1]) : L->Tuning.PreviewTemplate;
			FPatchPreview P;
			if (Leaf == INDEX_NONE || !L->GetPatchPreview(Leaf, Size, P))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.Patch: no leaf in reach (give a leaf index)"));
				return;
			}
			FString List;
			for (int32 i : P.Leaves)
			{
				const FTreeLeaf& TL = Tree->GetLeaves().Get(i);
				List += FString::Printf(TEXT(" %d(br %d, %d pc, x%.2f)"), i, TL.Branch, Tree->GetLeaves().PiecesLeft(i, P.Template, Ant ? Ant->Cut.LeafUsePerCut : 0.38f), TL.Richness);
			}
			UE_LOG(LogLeafline, Log, TEXT("Leaf.Patch leaf %d at size %.2f: %d leaves, %d pieces, rich x%.2f:%s"),
				Leaf, P.Template, P.Leaves.Num(), P.Pieces, P.Richness, *List);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPatchSurvey(
		TEXT("Leaf.PatchSurvey"),
		TEXT("Leaf.PatchSurvey [samples]: patch sizes over random leaves at templates 0.3 / 0.6 / 1.0, and approach failures by reason."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ATreeActor* Tree = ATreeActor::Get(World)) Tree->LogPatchSurvey(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 40);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdLineInfo(
		TEXT("Leaf.LineInfo"),
		TEXT("Leaf.LineInfo: log every line (pieces home, lost, patch left, recruits on it) and the pool."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ALineSystem* L = LinesOf(World);
			if (!L) return;
			for (const FColonyLine& Line : L->GetLines())
			{
				UE_LOG(LogLeafline, Log, TEXT("Line %d (worker %d): %d home (%.1f), %d lost, patch %d of %d left (%d reserved), %d recruits, template %.2f, rich x%.2f"),
					Line.Number, Line.Worker, Line.PiecesHome, Line.MassHome, Line.PiecesLost, Line.PatchRemaining, Line.PatchTotal,
					Line.Reserved, Line.Assigned, Line.Template, Line.Richness);
			}
			UE_LOG(LogLeafline, Log, TEXT("Pool %d: %d out, %d idle, %d trips left, %d lost to wind, %d fallback cuts, speed x%.0f"),
				L->GetPoolSize(), L->NumOut(), L->NumIdle(), L->TripsLeft(), L->GetRecruitLosses(), L->GetFallbackCount(), L->GetSpeedFactor());
		}));

	/** Arc length of the point on a branch's centreline nearest P. */
	float NearestArc(const FTreeBranch& B, const FVector& P)
	{
		double BestD2 = TNumericLimits<double>::Max();
		float BestS = 0.f;
		for (int32 i = 0; i + 1 < B.Samples.Num(); ++i)
		{
			const FVector A = B.Samples[i], AB = B.Samples[i + 1] - A;
			const double L2 = AB.SizeSquared();
			const double T = L2 > 1e-6 ? FMath::Clamp(FVector::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
			const double D2 = FVector::DistSquared(P, A + AB * T);
			if (D2 < BestD2)
			{
				BestD2 = D2;
				BestS = FMath::Lerp(B.SampleDist[i], B.SampleDist[i + 1], (float)T);
			}
		}
		return BestS;
	}

	/**
	 * Short routes test (P2): a test walk to a leaf (BuildTestWalk) with wandering added, the kind a player does: a loop
	 * on the trunk that comes back to where it began, a trip a quarter of the way round the trunk and back 80 cm higher,
	 * an overshoot 7 m up the trunk past the limb and back down 70 cm to the side, and a dead end 4 m out along the limb
	 * past the bough it needs, back 70 cm round the limb. Every return but the loop's runs farther than 35 cm from the
	 * way out, so only short routes cut them. OutParts: metres added by each (loop, round, past, out).
	 */
	bool BuildWanderWalk(const ATreeActor* Tree, const TArray<FTrailPoint>& W, int32 Leaf, TArray<FTrailPoint>& Out, FVector4& OutParts, int32 Laps = 1)
	{
		const FTreeField& F = Tree->GetField();
		const FTreeSkeleton& S = Tree->GetSkeleton();
		const FTreeLeaf& TL = Tree->GetLeaves().Get(Leaf);
		TArray<int32> Chain;
		for (int32 b = TL.Branch; S.Branches.IsValidIndex(b); b = S.Branches[b].Parent) Chain.Insert(b, 0);
		if (Chain.Num() < 2 || W.Num() < 50) return false;
		auto Project = [&F](FVector P)
		{
			for (int32 k = 0; k < 6; ++k) P -= F.Gradient(P).GetSafeNormal() * F.Distance(P);
			return P;
		};
		// Which branch each walk point is on.
		TArray<int32> On;
		for (const FTrailPoint& P : W)
		{
			int32 B = INDEX_NONE;
			F.Distance(P.Pos, &B);
			On.Add(B);
		}
		const int32 TStart = On.IndexOfByKey(Chain[0]);
		const int32 Idx1 = On.IndexOfByKey(Chain[1]);
		if (TStart == INDEX_NONE || Idx1 == INDEX_NONE || Idx1 - TStart < 40) return false;
		const int32 TEnd = Idx1 - 1;
		int32 Idx2 = INDEX_NONE;
		if (Chain.Num() >= 3)
		{
			for (int32 i = Idx1; i < On.Num(); ++i) if (On[i] == Chain[2]) { Idx2 = i; break; }
		}
		const FTreeBranch& Trunk = S.Branches[Chain[0]];
		const FTreeBranch& Limb = S.Branches[Chain[1]];
		// A point round branch B at arc Sa, Theta radians round from Ref (radial), 30 cm out (projected afterwards).
		auto Round = [](const FTreeBranch& B, float Sa, const FVector& Ref, float Theta, float* OutR = nullptr)
		{
			const float Len = FMath::Max(B.Length(), 1.f);
			float R = 0.f;
			FVector Tan;
			const FVector C = TreeSkeleton::SampleAt(B, FMath::Clamp(Sa / Len, 0.f, 1.f), &R, &Tan);
			Tan = Tan.GetSafeNormal();
			FVector Radial = (Ref - Tan * FVector::DotProduct(Ref, Tan)).GetSafeNormal();
			if (Radial.IsNearlyZero()) Radial = FVector::CrossProduct(Tan, FVector::RightVector).GetSafeNormal();
			const FVector Rot = Radial * FMath::Cos(Theta) + FVector::CrossProduct(Tan, Radial) * FMath::Sin(Theta);
			if (OutR) *OutR = R;
			return C + Rot * (R + 30.0);
		};
		auto RadialAt = [](const FTreeBranch& B, const FVector& P)
		{
			const float Sa = NearestArc(B, P);
			const FVector C = TreeSkeleton::SampleAt(B, FMath::Clamp(Sa / FMath::Max(B.Length(), 1.f), 0.f, 1.f));
			return (P - C).GetSafeNormal();
		};
		// First index at or after From whose walk distance from point At is at least Gap.
		auto After = [&W](int32 At, int32 From, double Gap) -> int32
		{
			double Along = 0.0;
			for (int32 i = At + 1; i < W.Num(); ++i)
			{
				Along += FVector::Dist(W[i - 1].Pos, W[i].Pos);
				if (i >= From && Along >= Gap) return i;
			}
			return INDEX_NONE;
		};
		TArray<FVector> Guides;
		auto Copy = [&](int32 From, int32 To) { for (int32 i = From; i <= To; ++i) Guides.Add(W[i].Pos); };
		auto Len = [](const TArray<FVector>& G, int32 From)
		{
			double L = 0.0;
			for (int32 i = FMath::Max(From, 1); i < G.Num(); ++i) L += FVector::Dist(G[i - 1], G[i]);
			return L;
		};
		OutParts = FVector4(0, 0, 0, 0);
		int32 Next = 0;
		// 1. A loop of 2.5 m radius on the trunk, a third of the way up, back to where it began.
		const int32 A = TStart + (TEnd - TStart) * 3 / 10;
		{
			Copy(Next, A);
			const int32 Mark = Guides.Num() - 1;
			const FVector P = W[A].Pos, N = W[A].Normal;
			const float Sa = NearestArc(Trunk, P);
			FVector Up;
			TreeSkeleton::SampleAt(Trunk, Sa / FMath::Max(Trunk.Length(), 1.f), nullptr, &Up);
			Up = (Up - N * FVector::DotProduct(Up, N)).GetSafeNormal();
			const FVector Side = FVector::CrossProduct(N, Up).GetSafeNormal();
			for (int32 k = 1; k <= 24 * Laps; ++k)
			{
				const double T = 2.0 * PI * k / 24.0;
				Guides.Add(Project(P + N * 30.0 + Side * 250.0 * (1.0 - FMath::Cos(T)) + Up * 250.0 * FMath::Sin(T)));
			}
			OutParts.X = Len(Guides, Mark) / 100.0;
			Next = A + 1;
		}
		// 2. A quarter of the way round the trunk (10 m at most), back 80 cm higher.
		const int32 B = TStart + (TEnd - TStart) * 6 / 10;
		{
			Copy(Next, B);
			const int32 Mark = Guides.Num() - 1;
			const FVector Ref = RadialAt(Trunk, W[B].Pos);
			const float Sb = NearestArc(Trunk, W[B].Pos);
			float R = 0.f;
			Round(Trunk, Sb, Ref, 0.f, &R);
			const float ThetaMax = FMath::Min(1000.f / FMath::Max(R, 50.f), 0.5f * PI);
			const int32 Steps = FMath::Max(4, FMath::CeilToInt(ThetaMax * R / 40.f));
			for (int32 Lap = 0; Lap < Laps; ++Lap)
			{
				if (Lap > 0) for (int32 k = 1; k <= 2; ++k) Guides.Add(Project(Round(Trunk, Sb + 80.f - 40.f * k, Ref, 0.f))); // down again
				for (int32 k = 1; k <= Steps; ++k) Guides.Add(Project(Round(Trunk, Sb, Ref, ThetaMax * k / Steps)));
				for (int32 k = Steps; k >= 0; --k) Guides.Add(Project(Round(Trunk, Sb + 80.f, Ref, ThetaMax * k / Steps)));
			}
			int32 Resume = INDEX_NONE;
			for (int32 i = B + 1; i < TEnd - 20; ++i) if (FVector::Dist(W[i].Pos, Guides.Last()) < 15.0) { Resume = i; break; }
			if (Resume == INDEX_NONE) Resume = After(B, B + 1, 80.0);
			OutParts.Y = Len(Guides, Mark) / 100.0;
			Next = Resume != INDEX_NONE && Resume < TEnd - 10 ? Resume : B + 1;
		}
		// 3. Up the trunk 7 m past the limb, across 70 cm, and back down; onto the limb 70 cm out.
		{
			Copy(Next, TEnd);
			const int32 Mark = Guides.Num() - 1;
			const FVector Ref = RadialAt(Trunk, W[TEnd].Pos);
			const float St = NearestArc(Trunk, W[TEnd].Pos);
			float R = 0.f;
			Round(Trunk, St, Ref, 0.f, &R);
			const float Off = 70.f / FMath::Max(R + 30.f, 50.f);
			for (int32 Lap = 0; Lap < Laps; ++Lap)
			{
				if (Lap > 0) Guides.Add(Project(Round(Trunk, St + 700.f * 2.f / 18.f, Ref, 0.f))); // across again
				for (int32 k = Lap > 0 ? 3 : 1; k <= 18; ++k) Guides.Add(Project(Round(Trunk, St + 700.f * k / 18.f, Ref, 0.f)));
				for (int32 k = 1; k <= 3; ++k) Guides.Add(Project(Round(Trunk, St + 700.f, Ref, Off * k / 3.f)));
				for (int32 k = 17; k >= 2; --k) Guides.Add(Project(Round(Trunk, St + 700.f * k / 18.f, Ref, Off)));
			}
			const int32 Resume = After(TEnd, Idx1, 70.0);
			OutParts.Z = Len(Guides, Mark) / 100.0;
			Next = Resume != INDEX_NONE ? Resume : Idx1;
		}
		// 4. Out along the limb 4 m past the bough it needs, back 70 cm round the limb; onto the bough 70 cm out.
		if (Idx2 != INDEX_NONE && Idx2 - 1 > Next)
		{
			const int32 L = Idx2 - 1;
			const float Sl = NearestArc(Limb, W[L].Pos);
			if (Sl + 450.f < Limb.Length())
			{
				Copy(Next, L);
				const int32 Mark = Guides.Num() - 1;
				float R = 0.f;
				FVector Tan;
				TreeSkeleton::SampleAt(Limb, Sl / FMath::Max(Limb.Length(), 1.f), &R, &Tan);
				const FVector Top = FVector::UpVector - Tan.GetSafeNormal() * FVector::DotProduct(FVector::UpVector, Tan.GetSafeNormal());
				const float Off = FMath::Min(70.f / FMath::Max(R + 30.f, 30.f), 1.f);
				for (int32 Lap = 0; Lap < Laps; ++Lap)
				{
					if (Lap > 0) Guides.Add(Project(Round(Limb, Sl + 400.f / 14.f, Top, 0.f))); // across again
					for (int32 k = Lap > 0 ? 2 : 1; k <= 14; ++k) Guides.Add(Project(Round(Limb, Sl + 400.f * k / 14.f, Top, 0.f)));
					for (int32 k = 14; k >= 1; --k) Guides.Add(Project(Round(Limb, Sl + 400.f * k / 14.f, Top, Off)));
				}
				const int32 Resume = After(L, Idx2, 70.0);
				OutParts.W = Len(Guides, Mark) / 100.0;
				Next = Resume != INDEX_NONE ? Resume : Idx2;
			}
		}
		Copy(Next, W.Num() - 1);
		// Where the detours start (for Leaf.Goto and screenshots).
		auto At = [&W](int32 i) { return W.IsValidIndex(i) ? FString::Printf(TEXT("%.0f %.0f %.0f"), W[i].Pos.X, W[i].Pos.Y, W[i].Pos.Z) : FString(TEXT("-")); };
		UE_LOG(LogLeafline, Log, TEXT("Leaf.TestWander detours start at: loop %s; round the trunk %s; past the limb %s; out along the limb %s"),
			*At(A), *At(B), *At(TEnd), *At(Idx2 != INDEX_NONE ? Idx2 - 1 : INDEX_NONE));
		// Subdivide long steps by projecting midpoints, as BuildTestWalk does.
		Out.Reset();
		auto Emit = [&](const FVector& P) { Out.Add({ P, F.Gradient(P).GetSafeNormal() }); };
		Emit(Guides[0]);
		for (int32 g = 1; g < Guides.Num(); ++g)
		{
			const FVector PA = Out.Last().Pos, PB = Guides[g];
			const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Dist(PA, PB) / 12.0));
			for (int32 k = 1; k <= Steps; ++k) Emit(Project(FMath::Lerp(PA, PB, double(k) / Steps)));
		}
		return Out.Num() > W.Num();
	}

	/** Leaf.TestWander's check of a line route: every segment touching a point not on the scout's walk (a laid point),
	 *  sampled every 1 cm: no sample inside the wood or more than 3.5 cm off it (the walk's own points may sit at their own
	 *  height), and the nearest branch only ever passes to the same branch, its parent or a child (or ground and trunk). */
	void TestRouteSegments(const ATreeActor* Tree, const TArray<FTrailPoint>& Walk, const TArray<FTrailPoint>& Route,
		int32& OutLaid, int32& OutSegs, int32& OutWood, int32& OutAir, int32& OutGap)
	{
		const FTreeField& F = Tree->GetField();
		const FTreeSkeleton& Sk = Tree->GetSkeleton();
		TSet<FIntVector> OnWalk;
		auto Key = [](const FVector& P) { return FIntVector(FMath::RoundToInt(P.X * 10.0), FMath::RoundToInt(P.Y * 10.0), FMath::RoundToInt(P.Z * 10.0)); };
		for (const FTrailPoint& P : Walk) OnWalk.Add(Key(P.Pos));
		TArray<uint8> Laid;
		for (int32 i = 0; i < Route.Num(); ++i)
		{
			Laid.Add(i > 0 && i + 1 < Route.Num() && !OnWalk.Contains(Key(Route[i].Pos)) ? 1 : 0);
			OutLaid += Laid.Last();
		}
		for (int32 i = 1; i < Route.Num(); ++i)
		{
			if (!Laid[i - 1] && !Laid[i]) continue;
			++OutSegs;
			const FVector P0 = Route[i - 1].Pos, P1 = Route[i].Pos;
			int32 Branch = INDEX_NONE;
			const double D0 = F.Distance(P0, &Branch);
			const double D1 = F.Distance(P1);
			const double Low = FMath::Min(0.25, FMath::Min(D0, D1) - 0.25), High = FMath::Max(3.5, FMath::Max(D0, D1) + 2.0);
			const int32 N = FMath::Max(1, FMath::CeilToInt(FVector::Dist(P0, P1)));
			bool bWood = false, bAir = false, bGap = false;
			for (int32 j = 1; j <= N; ++j)
			{
				int32 Here = INDEX_NONE;
				const FVector X = FMath::Lerp(P0, P1, double(j) / N);
				const double Dj = F.Distance(X, &Here);
				bWood |= Dj < Low;
				bAir |= Dj > High;
				bGap |= !ATrailNetwork::BranchesJoined(Sk, F.GroundZ, Branch, Here, X);
				Branch = Here;
			}
			OutWood += bWood ? 1 : 0;
			OutAir += bAir ? 1 : 0;
			OutGap += bGap ? 1 : 0;
		}
	}

	double WalkLength(const TArray<FTrailPoint>& Pts)
	{
		double L = 0.0;
		for (int32 k = 1; k < Pts.Num(); ++k) L += FVector::Dist(Pts[k - 1].Pos, Pts[k].Pos);
		return L;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdRouteWalk(
		TEXT("Leaf.RouteWalk"),
		TEXT("Leaf.RouteWalk <climb|exposed|sheltered|leaf index> [size] [seed]: R1 shots and checks. The next scout lays a test walk from the nest to a leaf (climb: the lowest left; exposed or sheltered: the low band's windward or lee quarter) as its own trail, stands at the leaf and holds the cut until the piece reaches size (default: to the leaf's cap); logs how the route-aware arc judges sizes 0.1 to 1.0 there. Leaf.RouteWalk size <s> lets the held cut grow on to s; Leaf.RouteWalk stop lets go."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() > 0 && Args[0].Equals(TEXT("stop"), ESearchCase::IgnoreCase))
			{
				LeafDebug::HoldCut = 0.f;
				LeafDebug::CutStopAt = -1.f;
				UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteWalk: cut released"));
				return;
			}
			if (Args.Num() > 1 && Args[0].Equals(TEXT("size"), ESearchCase::IgnoreCase))
			{
				// The held cut grows on to this size (it never shrinks).
				LeafDebug::CutStopAt = FCString::Atof(*Args[1]);
				UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteWalk: the cut grows on to %.2f"), LeafDebug::CutStopAt);
				return;
			}
			const FString Which = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("climb"));
			const float Size = Args.Num() > 1 ? FCString::Atof(*Args[1]) : -1.f;
			const int32 Seed = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 7;
			ADayDirector* D = ADayDirector::Get(World);
			ATreeActor* Tree = ATreeActor::Get(World);
			if (!D || !Tree || !D->GetNest() || !D->GetTrails())
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.RouteWalk: needs a running shift"));
				return;
			}
			int32 Leaf = INDEX_NONE;
			if (Which.IsNumeric()) Leaf = FCString::Atoi(*Which);
			else
			{
				const TArray<int32> Picks = PickTestLeaves(World, 1, Which, Seed);
				if (Picks.Num() > 0) Leaf = Picks[0];
			}
			TArray<FTrailPoint> Walk;
			if (Leaf == INDEX_NONE || !BuildTestWalk(Tree, D->GetNest()->GetActorLocation(), Leaf, Walk))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.RouteWalk: no test walk to a leaf (%s)"), *Which);
				return;
			}
			AAntPawn* Ant = D->DebugTakeNextScout();
			if (!Ant)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.RouteWalk: no scout to send"));
				return;
			}
			for (const FTrailPoint& P : Walk) D->GetTrails()->AddPoint(Ant->GetPathIndex(), P.Pos, P.Normal);
			Ant->GetAntMovement()->TeleportTo(Walk.Last().Pos, Walk.Last().Pos - Walk[Walk.Num() - 2].Pos);
			if (ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()))
			{
				if (PC->GetAntCamera()) PC->GetAntCamera()->SetTarget(PC->GetAnt(), false);
			}
			UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteWalk: worker %d at leaf %d (%.1f m up), walk %.1f m, %d points; holding the cut%s"),
				Ant->GetWorkerIndex(), Leaf, Tree->GetLeaves().Get(Leaf).Base.Z / 100.0, WalkLength(Walk) / 100.0, Walk.Num(),
				Size > 0.f ? *FString::Printf(TEXT(" to size %.2f"), Size) : TEXT(""));
			for (int32 k = 1; k <= 10; ++k)
			{
				const RouteRisk::FJudgement J = Ant->JudgeRoute(Leaf, k / 10.f);
				UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteWalk: %s; the arc reads \"%s\" (with bRouteRiskAmber off: \"%s\")"), *RouteRisk::Describe(J),
					*RouteRisk::LabelText(J, true), *RouteRisk::LabelText(J, false));
			}
			LeafDebug::CutStopAt = Size;
			LeafDebug::HoldCut = 3600.f;
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRouteRiskCheck(
		TEXT("Leaf.RouteRiskCheck"),
		TEXT("Leaf.RouteRiskCheck [climb|exposed|sheltered|leaf] [seed]: R1's scripted checks on a test walk to a leaf (fixes 1 and 2, Codex review 28 Nov). (1) At every other walk point the real exposure (AWindSystem::GetExposure's facing and shelter ray, knots left out) for wind directions every 0.1 degree across the wander band never exceeds the label's bound; also counts points the old five-ray test called sheltered although a direction between its rays is open. (2) At every walk point the worst facing over the band at the normals of 24 bark points within the corridor (projected as a follower would be) never exceeds the bound, nor at 12 such points round each step's chord the step's value. Logs PASS or FAIL with the worst excess."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const FString Which = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("climb"));
			const int32 Seed = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 7;
			ADayDirector* D = ADayDirector::Get(World);
			ATreeActor* Tree = ATreeActor::Get(World);
			const AWindSystem* Wind = AWindSystem::Get(World);
			if (!D || !Tree || !Wind || !D->GetNest())
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.RouteRiskCheck: needs a running day"));
				return;
			}
			int32 Leaf = Which.IsNumeric() ? FCString::Atoi(*Which) : INDEX_NONE;
			if (Leaf == INDEX_NONE)
			{
				const TArray<int32> Picks = PickTestLeaves(World, 1, Which, Seed);
				if (Picks.Num() > 0) Leaf = Picks[0];
			}
			TArray<FTrailPoint> Walk;
			if (Leaf == INDEX_NONE || !BuildTestWalk(Tree, D->GetNest()->GetActorLocation(), Leaf, Walk))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.RouteRiskCheck: no test walk (%s)"), *Which);
				return;
			}
			const FTreeField& F = Tree->GetField();
			const float Corridor = D->CleanCut.RouteCorridor;
			RouteRisk::SetJunctions(D->CleanCut.bRouteRiskJunctions);
			const float Wander = Wind->Tuning.DirectionWanderDeg;
			const double T0 = FPlatformTime::Seconds();
			// (1) The shelter gap: the band every 0.1 degree, the real exposure without knots.
			int32 Points1 = 0, Gaps = 0, Sheltered = 0;
			double Worst1 = -1.0;
			FVector Worst1At = FVector::ZeroVector;
			for (int32 i = 0; i < Walk.Num(); i += 2)
			{
				const FVector P = Walk[i].Pos, N = Walk[i].Normal.GetSafeNormal();
				const float Bound = RouteRisk::Exposure(*Wind, Tree, P, N, Corridor).E;
				const FVector Start = P + N * 25.0;
				auto IsOpen = [&](float Yaw)
				{
					double HitT = 1.0;
					const FVector Dir = FRotator(0.f, Yaw, 0.f).Vector();
					return !(F.March(Start, Start - Dir * Wind->Tuning.ShelterDistance, 5.0, HitT) && HitT < 1.0);
				};
				bool bFiveSheltered = true;
				for (float O : { 0.f, -Wander, Wander, -0.5f * Wander, 0.5f * Wander }) bFiveSheltered &= !IsOpen(Wind->GetBaseYaw() + O);
				bool bAnyOpen = false;
				double MaxReal = 0.0;
				for (int32 k = 0; k <= FMath::CeilToInt(Wander * 20.f); ++k)
				{
					const float Yaw = Wind->GetBaseYaw() - Wander + k * 0.1f;
					const FVector Dir = FRotator(0.f, Yaw, 0.f).Vector();
					const double Facing = FMath::Clamp(FVector::DotProduct(N, -Dir) * 0.5 + 0.5, 0.0, 1.0);
					const bool bOpen = IsOpen(Yaw);
					bAnyOpen |= bOpen;
					MaxReal = FMath::Max(MaxReal, Facing * (bOpen ? 1.0 : Wind->Tuning.ShelterFactor));
				}
				Sheltered += bFiveSheltered ? 1 : 0;
				Gaps += (bFiveSheltered && bAnyOpen) ? 1 : 0;
				if (MaxReal - Bound > Worst1)
				{
					Worst1 = MaxReal - Bound;
					Worst1At = P;
				}
				++Points1;
			}
			// (2) The corridor: 24 bark points within it round every walk point, projected as a follower would be.
			FRandomStream Rand(Seed * 31 + 7);
			int32 Points2 = 0, Samples2 = 0, StepSamples2 = 0;
			double Worst2 = -1.0;
			FVector Worst2At = FVector::ZeroVector;
			int32 Worst2Point = INDEX_NONE;
			for (int32 i = 0; i < Walk.Num(); ++i)
			{
				const FVector P = Walk[i].Pos, N = Walk[i].Normal.GetSafeNormal();
				const float Bound = RouteRisk::Exposure(*Wind, Tree, P, N, Corridor).E;
				const FVector T1 = FVector::CrossProduct(N, FMath::Abs(N.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
				const FVector T2 = FVector::CrossProduct(N, T1);
				for (int32 s = 0; s < 24; ++s)
				{
					const double A = Rand.FRandRange(0.f, 2.f * PI), Rr = Corridor * FMath::Sqrt(Rand.GetFraction());
					FVector Q = P + (T1 * FMath::Cos(A) + T2 * FMath::Sin(A)) * Rr, Nq;
					if (!F.Project(Q, Nq, 1.5)) continue;
					++Samples2;
					const double Excess = RouteRisk::BandFacing(*Wind, Nq) - Bound;
					if (Excess > Worst2)
					{
						Worst2 = Excess;
						Worst2At = Q;
						Worst2Point = i;
					}
				}
				++Points2;
				// And the step to the next point: bark points within the corridor of the chord, against the step's value.
				if (i + 1 < Walk.Num())
				{
					const RouteRisk::FPoint EA = RouteRisk::Exposure(*Wind, Tree, P, N, Corridor);
					const RouteRisk::FPoint EB = RouteRisk::Exposure(*Wind, Tree, Walk[i + 1].Pos, Walk[i + 1].Normal, Corridor);
					const float StepBound = FMath::Max(FMath::Max(EA.E, EB.E), FMath::Max(
						RouteRisk::Between(*Wind, EA, N, EB, Walk[i + 1].Normal), RouteRisk::Chord(*Wind, Tree, Walk[i], Walk[i + 1], Corridor)));
					for (int32 s = 0; s < 12; ++s)
					{
						const double Tt = Rand.GetFraction();
						const FVector C = FMath::Lerp(P, Walk[i + 1].Pos, Tt);
						const FVector Nc = FMath::Lerp(N, Walk[i + 1].Normal.GetSafeNormal(), Tt).GetSafeNormal();
						const FVector C1 = FVector::CrossProduct(Nc, FMath::Abs(Nc.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
						const FVector C2 = FVector::CrossProduct(Nc, C1);
						const double A = Rand.FRandRange(0.f, 2.f * PI), Rr = Corridor * FMath::Sqrt(Rand.GetFraction());
						FVector Q = C + (C1 * FMath::Cos(A) + C2 * FMath::Sin(A)) * Rr, Nq;
						if (!F.Project(Q, Nq, 1.5)) continue;
						++StepSamples2;
						const double Excess = RouteRisk::BandFacing(*Wind, Nq) - StepBound;
						if (Excess > Worst2)
						{
							Worst2 = Excess;
							Worst2At = Q;
							Worst2Point = -(i + 2); // the step from point i
						}
					}
				}
			}
			const bool bPass1 = Worst1 <= 1e-4, bPass2 = Worst2 <= 1e-4;
			if (!bPass2 && Worst2Point != INDEX_NONE)
			{
				const int32 Pi = Worst2Point >= 0 ? Worst2Point : -(Worst2Point + 2);
				UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteRiskCheck (2) worst at walk point %d%s: %s"), Pi, Worst2Point >= 0 ? TEXT("") : TEXT(" (its step to the next)"),
					*RouteRisk::DescribeJunction(*Wind, *Tree, Walk[Pi].Pos, Walk[Pi].Normal, Corridor, Worst2At));
			}
			UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteRiskCheck (1) shelter gap: leaf %d, %d walk points, %d sheltered by the old five rays, %d of them open between its rays; worst real exposure minus the bound %.4f at %s: %s"),
				Leaf, Points1, Sheltered, Gaps, Worst1, *Worst1At.ToCompactString(), bPass1 ? TEXT("PASS") : TEXT("FAIL"));
			UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteRiskCheck (2) corridor %.0f cm: %d walk points, %d bark points within it round the points and %d round the steps between them; worst facing minus the bound %.4f at %s: %s (%.0f ms)"),
				Corridor, Points2, Samples2, StepSamples2, Worst2, *Worst2At.ToCompactString(), bPass2 ? TEXT("PASS") : TEXT("FAIL"), (FPlatformTime::Seconds() - T0) * 1000.0);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRouteForkCheck(
		TEXT("Leaf.RouteForkCheck"),
		TEXT("Leaf.RouteForkCheck [forks per size] [seed]: R1's scripted fork set (re-review high 2). For limbs, boughs and twigs (three sizes), the forks most on the windward side (the child leaving its parent toward the wind) and as many on the lee side; across each, routes from the parent onto the child on three sides of it. Each route is judged as the label judges it (the junction rule on, and off to compare), and a follower walks it as UAntMovementComponent::TickFollowStep does (toward the moving target, projected onto the bark, keeping its last normal when a projection fails; three start offsets, two speeds, two frame steps). The strict monitor's test: the follower's worst facing over the whole wind band never above the route's judged maximum where that is under 1 (a piece could read 1 or 2 there). Logs each route and PASS or FAIL."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const int32 PerSize = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 1, 20) : 4;
			const int32 Seed = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 7;
			ADayDirector* D = ADayDirector::Get(World);
			ATreeActor* Tree = ATreeActor::Get(World);
			const AWindSystem* Wind = AWindSystem::Get(World);
			if (!D || !Tree || !Wind)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.RouteForkCheck: needs a running day"));
				return;
			}
			const double T0 = FPlatformTime::Seconds();
			const FTreeField& F = Tree->GetField();
			const FTreeSkeleton& S = Tree->GetSkeleton();
			const float Corridor = D->CleanCut.RouteCorridor;
			const bool bJunctionsWas = D->CleanCut.bRouteRiskJunctions;
			const double Ride = 1.5;
			const FVector Upwind = -FRotator(0.f, Wind->GetBaseYaw(), 0.f).Vector();
			FRandomStream Rand(Seed);
			auto Nearest = [](const FTreeBranch& B, const FVector& P, int32& OutSeg, double& OutT)
			{
				double Best = TNumericLimits<double>::Max();
				FVector Q = B.Samples[0];
				OutSeg = 0;
				OutT = 0.0;
				for (int32 k = 0; k + 1 < B.Samples.Num(); ++k)
				{
					const FVector A = B.Samples[k], AB = B.Samples[k + 1] - A;
					const double L2 = AB.SizeSquared();
					const double T = L2 > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
					const FVector X = A + AB * T;
					const double D2 = FVector::DistSquared(P, X);
					if (D2 < Best)
					{
						Best = D2;
						Q = X;
						OutSeg = k;
						OutT = T;
					}
				}
				return Q;
			};
			auto RadiusAt = [](const FTreeBranch& B, int32 Seg, double T) { return FMath::Lerp((double)B.SampleRadius[Seg], (double)B.SampleRadius[FMath::Min(Seg + 1, B.SampleRadius.Num() - 1)], T); };
			auto Stand = [&F, Ride](FVector P, FTrailPoint& Out)
			{
				FVector N;
				if (!F.Project(P, N, Ride)) return false;
				Out = { P, N };
				return true;
			};
			auto StepTo = [](const FVector& From, const FVector& To, double MaxD)
			{
				const FVector Dl = To - From;
				const double L = Dl.Size();
				return L <= MaxD || L < 1e-6 ? To : From + Dl * (MaxD / L);
			};
			int32 Routes = 0, Amber = 0, Fails = 0, OldFails = 0, Sims = 0;
			for (const int32 Level : { 1, 2, 3 })
			{
				struct FFork { int32 Branch; FVector J; FVector U; double Score; };
				TArray<FFork> Forks;
				for (int32 c = 0; c < S.Branches.Num(); ++c)
				{
					const FTreeBranch& B = S.Branches[c];
					if (B.Level != Level || B.bStub || B.Samples.Num() < 4 || !S.Branches.IsValidIndex(B.Parent) || B.Parent == c) continue;
					const FTreeBranch& Par = S.Branches[B.Parent];
					if (Par.Samples.Num() < 2) continue;
					// Where the child's axis leaves the parent: the fillet centre, or the first sample outside the parent's surface.
					FVector J = B.FilletCenter;
					if (B.FilletK <= 0.f)
					{
						J = B.Samples.Last();
						for (int32 i = 1; i < B.Samples.Num(); ++i)
						{
							if (F.BranchDistance(B.Parent, B.Samples[i]) >= 0.0)
							{
								J = B.Samples[i];
								break;
							}
						}
					}
					int32 Sg; double Tt;
					const FVector Qp = Nearest(Par, J, Sg, Tt);
					const FVector U = (J - Qp).GetSafeNormal();
					if (U.IsNearlyZero()) continue;
					const double H = FVector2D(U.X, U.Y).Size();
					const double Score = H > 0.2 ? FVector::DotProduct(FVector(U.X, U.Y, 0.0).GetSafeNormal(), Upwind) : 0.0;
					Forks.Add({ c, J, U, Score });
				}
				Forks.Sort([](const FFork& A, const FFork& B) { return A.Score > B.Score; });
				TArray<FFork> Chosen;
				for (int32 i = 0; i < FMath::Min(PerSize, Forks.Num()); ++i) Chosen.Add(Forks[i]);
				for (int32 i = 0; i < FMath::Min(PerSize, Forks.Num() - PerSize); ++i) Chosen.Add(Forks[Forks.Num() - 1 - i]);
				for (const FFork& Fk : Chosen)
				{
					const FTreeBranch& B = S.Branches[Fk.Branch];
					const FTreeBranch& Par = S.Branches[B.Parent];
					int32 SgP; double TP;
					const FVector Qp = Nearest(Par, Fk.J, SgP, TP);
					const FVector Tp = (Par.Samples[SgP + 1] - Par.Samples[SgP]).GetSafeNormal();
					const double Rp = RadiusAt(Par, SgP, TP);
					int32 SgC; double TC;
					Nearest(B, Fk.J, SgC, TC);
					const FVector Tc = (B.Samples[FMath::Min(SgC + 1, B.Samples.Num() - 1)] - B.Samples[SgC]).GetSafeNormal();
					const double Rc = RadiusAt(B, SgC, TC);
					for (const double Phi : { -50.0, 0.0, 50.0 })
					{
						// A walk up the parent, across the fork and out along the child, on the side Phi degrees round from the
						// child's: a start well below the fork on the parent, the fork itself, an end well out on the child.
						const FVector DirP = Fk.U.RotateAngleAxis(Phi, Tp);
						const FVector Start = Qp - Tp * (2.0 * (Rp + Rc) + 40.0) + DirP * (Rp + 5.0);
						const FVector UC = (Fk.U - Tc * FVector::DotProduct(Fk.U, Tc)).GetSafeNormal();
						const FVector DirC = (UC.IsNearlyZero() ? FVector::UpVector : UC).RotateAngleAxis(Phi, Tc);
						int32 SgE; double TE;
						const FVector EndAxis = Fk.J + Tc * (3.0 * Rc + 40.0);
						const FVector EndQ = Nearest(B, EndAxis, SgE, TE);
						const FVector End = EndQ + DirC * (RadiusAt(B, SgE, TE) + 5.0);
						const FVector Mid = Fk.J + DirP * 5.0;
						TArray<FTrailPoint> Route;
						for (const TPair<FVector, FVector>& Leg : { TPair<FVector, FVector>(Start, Mid), TPair<FVector, FVector>(Mid, End) })
						{
							const int32 NS = FMath::Max(2, FMath::CeilToInt(FVector::Dist(Leg.Key, Leg.Value) / 3.0));
							for (int32 s = 0; s <= NS; ++s)
							{
								FTrailPoint Pt;
								if (!Stand(FMath::Lerp(Leg.Key, Leg.Value, double(s) / NS), Pt)) continue;
								if (Route.Num() && FVector::DistSquared(Route.Last().Pos, Pt.Pos) < 1.0) continue;
								Route.Add(Pt);
							}
						}
						if (Route.Num() < 10) continue;
						++Routes;
						RouteRisk::SetJunctions(true);
						int32 ZoneBefore = 0, LeeBefore = 0;
						RouteRisk::TakeJunctionCounts(ZoneBefore, LeeBefore);
						const float JudgedOn = RouteRisk::RouteMax(*Wind, Tree, Route, 0, Route.Num() - 1, Corridor);
						int32 ZonePts = 0, ZoneLee = 0;
						RouteRisk::TakeJunctionCounts(ZonePts, ZoneLee);
						RouteRisk::SetJunctions(false);
						const float JudgedOff = RouteRisk::RouteMax(*Wind, Tree, Route, 0, Route.Num() - 1, Corridor);
						RouteRisk::SetJunctions(bJunctionsWas);
						// Followers: the tracking of TickFollowStep, in both directions along the route.
						float Worst = 0.f;
						FVector WorstAt = FVector::ZeroVector;
						int32 ProjFails = 0;
						for (const int32 Dir : { 1, -1 })
						{
							TArray<FTrailPoint> R = Route;
							if (Dir < 0) Algo::Reverse(R);
							const FVector Side = FVector::CrossProduct(R[0].Normal, (R[1].Pos - R[0].Pos).GetSafeNormal()).GetSafeNormal();
							for (const double Off : { -2.5, 0.0, 2.5 })
								for (const double Speed : { 90.0, 200.0 })
									for (const double Dt : { 1.0 / 60.0, 1.0 / 15.0 })
									{
										++Sims;
										FVector Pos = R[0].Pos + Side * Off, N = R[0].Normal;
										FVector PN;
										if (F.Project(Pos, PN, Ride)) N = PN;
										else Pos = R[0].Pos;
										int32 Idx = 0;
										double Frac = 0.0;
										for (int32 Step = 0; Step < 20000; ++Step)
										{
											double Rem = Speed * Dt;
											while (Rem > 0.0 && Idx + 1 < R.Num())
											{
												const double SegLen = FMath::Max(FVector::Dist(R[Idx].Pos, R[Idx + 1].Pos), 0.01);
												const double Left = SegLen * (1.0 - Frac);
												if (Rem < Left) { Frac += Rem / SegLen; Rem = 0.0; }
												else { Rem -= Left; ++Idx; Frac = 0.0; }
											}
											const FVector Target = Idx + 1 < R.Num() ? FMath::Lerp(R[Idx].Pos, R[Idx + 1].Pos, Frac) : R.Last().Pos;
											const FVector Prev = Pos;
											Pos = StepTo(Pos, Target, Speed * 2.0 * Dt + 1.0);
											FVector NN;
											if (F.Project(Pos, NN, Ride)) N = NN;
											else
											{
												++ProjFails;
												Pos = Prev;
											}
											const float Fc = RouteRisk::BandFacing(*Wind, N);
											if (Fc > Worst)
											{
												Worst = Fc;
												WorstAt = Pos;
											}
											if (Idx + 1 >= R.Num() && FVector::Dist(Pos, R.Last().Pos) < 2.0) break;
										}
									}
						}
						const bool bAmberable = JudgedOn < 1.f - 1e-4f;
						const bool bFail = bAmberable && Worst > JudgedOn + 0.002f;
						const bool bOldFail = JudgedOff < 1.f - 1e-4f && Worst > JudgedOff + 0.002f;
						Amber += bAmberable ? 1 : 0;
						Fails += bFail ? 1 : 0;
						OldFails += bOldFail ? 1 : 0;
						UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteForkCheck: %s %d (base radius %.1f cm) off branch %d, %s side (score %.2f), %+.0f degrees round: %d points (%d in junction zones, %d of them out of the band's reach); judged %.3f (junction rule off: %.3f); followers' worst facing %.3f at %s (%d projection fails): %s%s"),
							Level == 1 ? TEXT("limb") : Level == 2 ? TEXT("bough") : TEXT("twig"), Fk.Branch, B.SampleRadius.Num() ? B.SampleRadius[0] : 0.f, B.Parent,
							Fk.Score >= 0.0 ? TEXT("windward") : TEXT("lee"), Fk.Score, Phi, Route.Num(), ZonePts, ZoneLee, JudgedOn, JudgedOff, Worst,
							*WorstAt.ToCompactString(), ProjFails, bFail ? TEXT("FAIL (a label 1 or 2 piece could meet more)") : (bAmberable ? TEXT("pass") : TEXT("pass (red for any piece too big for open bark)")),
							bOldFail ? TEXT("; the corridor alone would have failed here") : TEXT(""));
					}
				}
			}
			UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteForkCheck: %d routes across forks (limbs, boughs, twigs), %d followers walked; %d routes could read 1 or 2, %d of them with a follower meeting more: %s; without the junction rule %d routes would have failed (%.0f ms)"),
				Routes, Sims, Amber, Fails, Fails == 0 && Routes > 0 ? TEXT("PASS") : TEXT("FAIL"), OldFails, (FPlatformTime::Seconds() - T0) * 1000.0);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRouteRiskPartial(
		TEXT("Leaf.RouteRiskPartial"),
		TEXT("Leaf.RouteRiskPartial [size]: R1's crash case (re-review high, 28 Nov). The controlled scout's arc is judged from nothing with a budget so small that each call judges one more route point, at a size (default 1, the largest) whose route ratio goes over 1 early: the provisional judgements that already prove the piece too big tint from the points judged so far only (before the fix they read past them). Logs how many did; PASS if some did and the whole route was judged."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
			AAntPawn* Ant = PC ? PC->GetAnt() : nullptr;
			ATreeActor* Tree = ATreeActor::Get(World);
			if (!Ant || !Tree)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.RouteRiskPartial: needs a controlled scout"));
				return;
			}
			int32 Leaf = Ant->GetCuttingLeaf();
			if (Leaf == INDEX_NONE) Leaf = Tree->FindLeafNear(Ant->GetActorLocation(), 40.f);
			if (Leaf == INDEX_NONE)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.RouteRiskPartial: no leaf at the scout"));
				return;
			}
			const float Size = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 1.f;
			Ant->ResetRouteJudgement();
			int32 Calls = 0, Proven = 0, MaxStretches = 0;
			for (; Calls < 50000; ++Calls)
			{
				const RouteRisk::FJudgement J = Ant->JudgeRoute(Leaf, Size, false, false, 1e-6);
				if (J.bProvisional && J.Label == RouteRisk::ELabel::TooBig && J.TrailMax * J.Ratio >= 1.f)
				{
					++Proven;
					MaxStretches = FMath::Max(MaxStretches, J.TintStretches.Num());
				}
				const RouteRisk::FCutCache& C = Ant->GetRouteCache();
				if (C.Route.Num() >= 2 && C.RouteDone >= C.Route.Num()) break;
			}
			const RouteRisk::FCutCache& C = Ant->GetRouteCache();
			const bool bAll = C.Route.Num() >= 2 && C.RouteDone >= C.Route.Num();
			UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteRiskPartial: leaf %d size %.2f: %d calls judged the %d route points one by one; %d provisional judgements already proved the piece too big and tinted from the points judged so far (up to %d stretches): %s"),
				Leaf, Size, Calls + 1, C.Route.Num(), Proven, MaxStretches, Proven > 0 && bAll ? TEXT("PASS") : TEXT("FAIL (the case did not run)"));
			Ant->ResetRouteJudgement();
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRouteAfterAll(
		TEXT("Leaf.RouteAfterAll"),
		TEXT("Leaf.RouteAfterAll: R1 shots and checks. Marks the newest line whose scout is still carrying its piece home as committed worse than its arc showed, so the send-home line shows \"Too big for the <colour> trail after all\" in the view the player has."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ALineSystem* LS = ALineSystem::Get(World);
			const bool bOk = LS && LS->DebugMarkWorse(INDEX_NONE);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteAfterAll: %s"), bOk ? TEXT("the newest line in flight marked worse at commit") : TEXT("no line in flight"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdRouteView(
		TEXT("Leaf.RouteView"),
		TEXT("Leaf.RouteView [metres] [up metres] | off: R1 shots. Holds the game camera on the middle of the longest drawn trail stretch the controlled scout's cut arc tints, from that far off the bark along its normal (default 3) and that far above (default 0), aimed so the stretch shows above the arc; off gives the camera back."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
			AAntCamera* AntCam = PC ? PC->GetAntCamera() : nullptr;
			AAntPawn* Ant = PC ? PC->GetAnt() : nullptr;
			ADayDirector* D = ADayDirector::Get(World);
			if (!AntCam || !Ant || !D || !D->GetTrails()) return;
			if (Args.Num() > 0 && Args[0].Equals(TEXT("off"), ESearchCase::IgnoreCase))
			{
				AntCam->EndExternalDrive();
				UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteView off"));
				return;
			}
			if (!Ant->IsCutting())
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.RouteView: the controlled ant is not cutting"));
				return;
			}
			const RouteRisk::FJudgement J = Ant->JudgeRoute(Ant->GetCuttingLeaf(), Ant->GetCutSize());
			if (!J.bValid || J.TintFirst == INDEX_NONE || J.TrailPath == INDEX_NONE)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.RouteView: nothing tinted (%s)"), *RouteRisk::Describe(J));
				return;
			}
			const TArray<FTrailPoint>& Pts = D->GetTrails()->GetPoints(J.TrailPath);
			// The longest tinted stretch the ribbon draws (it skips steps over 60 cm, which test walks have at junctions).
			int32 First = J.TintFirst, Last = J.TintLast;
			double BestLen = -1.0;
			for (const FIntPoint& St : J.TintStretches)
			{
				double Len = 0.0;
				for (int32 i = St.X; i < St.Y; ++i)
				{
					const double Step = FVector::Dist(Pts[i].Pos, Pts[i + 1].Pos);
					if (Step <= 60.0) Len += Step;
				}
				if (Len > BestLen) { BestLen = Len; First = St.X; Last = St.Y; }
			}
			const FTrailPoint& Mid = Pts[(First + Last) / 2];
			const double Off = (Args.Num() > 0 ? FCString::Atod(*Args[0]) : 3.0) * 100.0;
			const double Up = (Args.Num() > 1 ? FCString::Atod(*Args[1]) : 0.0) * 100.0;
			const FVector CamPos = Mid.Pos + Mid.Normal * Off + FVector::UpVector * Up;
			AntCam->BeginExternalDrive();
			// Aimed 12 degrees below the stretch, so it shows in the upper part of the screen, clear of the cut arc in the middle.
			FRotator Aim = (Mid.Pos - CamPos).Rotation();
			Aim.Pitch -= 12.f;
			AntCam->DriveExternal(FTransform(Aim, CamPos), 70.f, Mid.Pos);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.RouteView: camera %.0f cm off the stretch's middle (point %d of %d to %d, %.1f m high)"),
				Off, (First + Last) / 2, First, Last, Mid.Pos.Z / 100.0);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdTestWander(
		TEXT("Leaf.TestWander"),
		TEXT("Leaf.TestWander [metres] [size] [seed] [laps]: short routes test. The next scout lays a wandering walk (a loop, a trip round the trunk, past the limb and back, out along the limb and back, each laps times at the same place) to a leaf whose direct walk is about that long (default 45 m), cuts it and is sent home. Logs the walk, the loops-only route, the line's short route and a check of every laid segment of it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const float Target = (Args.Num() > 0 ? FCString::Atof(*Args[0]) : 45.f) * 100.f;
			const float Size = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.5f;
			const int32 Seed = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 7;
			const int32 Laps = Args.Num() > 3 ? FMath::Clamp(FCString::Atoi(*Args[3]), 1, 10) : 1;
			// P2/R1's frame test: "hold" stands the scout at the leaf and holds the cut (the arc and its search run, as in play)
			// up to size; Leaf.RouteWalk stop lets go, Leaf.SendHome sends it.
			const bool bHold = Args.Num() > 4 && Args[4].Equals(TEXT("hold"), ESearchCase::IgnoreCase);
			ADayDirector* D = ADayDirector::Get(World);
			ATreeActor* Tree = ATreeActor::Get(World);
			if (!D || !Tree || !D->GetNest() || !D->GetTrails())
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestWander: needs a running day"));
				return;
			}
			const FLeafSet& Leaves = Tree->GetLeaves();
			const FTreeSkeleton& Sk = Tree->GetSkeleton();
			const FVector NestLoc = D->GetNest()->GetActorLocation();
			// Leaves with pieces and a limb and a bough under them, ranked by a rough walk length (nest to trunk, up, out);
			// the 40 nearest the target (shuffled by the seed among near ties) get a real test walk.
			TArray<TPair<double, int32>> Ranked;
			FRandomStream R(Seed);
			for (int32 i = 0; i < Leaves.Num(); ++i)
			{
				const FTreeLeaf& L = Leaves.Get(i);
				if (!L.CanCut() || Leaves.PiecesLeft(i, Size, 0.38f) < 1) continue;
				int32 Depth = 0;
				for (int32 b = L.Branch; Sk.Branches.IsValidIndex(b); b = Sk.Branches[b].Parent) ++Depth;
				if (Depth < 3) continue;
				const double Est = FVector::Dist2D(NestLoc, Sk.TrunkBase) + (L.Base.Z - NestLoc.Z) + FVector::Dist2D(L.Base, Sk.TrunkBase);
				Ranked.Add({ FMath::Abs(Est - Target) + R.FRandRange(0.f, 300.f), i });
			}
			Ranked.Sort([](const TPair<double, int32>& X, const TPair<double, int32>& Y) { return X.Key < Y.Key; });
			int32 Best = INDEX_NONE, Tried = 0, Walked = 0;
			double BestErr = TNumericLimits<double>::Max();
			TArray<FTrailPoint> Direct;
			for (int32 k = 0; k < Ranked.Num() && Tried < 40; ++k, ++Tried)
			{
				const int32 Leaf = Ranked[k].Value;
				TArray<FTrailPoint> Walk;
				if (!BuildTestWalk(Tree, NestLoc, Leaf, Walk)) continue;
				++Walked;
				const double Err = FMath::Abs(WalkLength(Walk) - Target);
				if (Err < BestErr)
				{
					BestErr = Err;
					Best = Leaf;
					Direct = MoveTemp(Walk);
				}
			}
			if (Best == INDEX_NONE)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestWander: no test walk to a leaf near %.0f m (%d candidates, %d tried)"), Target / 100.f, Ranked.Num(), Tried);
				return;
			}
			UE_LOG(LogLeafline, Log, TEXT("Leaf.TestWander: %d candidate leaves, %d tried, %d walks built; nearest %.0f m off the target"), Ranked.Num(), Tried, Walked, BestErr / 100.0);
			TArray<FTrailPoint> Wander;
			FVector4 Parts;
			if (!BuildWanderWalk(Tree, Direct, Best, Wander, Parts, Laps))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestWander: could not add wandering to the walk to leaf %d"), Best);
				return;
			}
			AAntPawn* Ant = D->DebugTakeNextScout();
			if (!Ant)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestWander: no scout to send"));
				return;
			}
			for (const FTrailPoint& P : Wander) D->GetTrails()->AddPoint(Ant->GetPathIndex(), P.Pos, P.Normal);
			Ant->GetAntMovement()->TeleportTo(Wander.Last().Pos, Wander.Last().Pos - Wander[Wander.Num() - 2].Pos);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.TestWander: worker %d to leaf %d (%.1f m up, %.1f m from the nest in a straight line): direct walk %.1f m, wandering walk %.1f m (%d laps: loop %.1f, round the trunk %.1f, past the limb %.1f, out along the limb %.1f m), %d points"),
				Ant->GetWorkerIndex(), Best, (Leaves.Get(Best).Base.Z - NestLoc.Z) / 100.0, FVector::Dist(Leaves.Get(Best).Base, NestLoc) / 100.0,
				WalkLength(Direct) / 100.0, WalkLength(Wander) / 100.0, Laps,
				Parts.X, Parts.Y, Parts.Z, Parts.W, Wander.Num());
			if (bHold)
			{
				if (ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()))
				{
					if (PC->GetAntCamera()) PC->GetAntCamera()->SetTarget(PC->GetAnt(), false);
				}
				// The walk was laid at once: judge its points now, as play judges them while the scout lays them, so the cut's
				// first frame holds only what play has there (the route search).
				if (const AWindSystem* W = AWindSystem::Get(World))
				{
					const double J0 = FPlatformTime::Seconds();
					const bool bJ = RouteRisk::AreJunctionsOn();
					RouteRisk::SetJunctions(D->CleanCut.bRouteRiskJunctions && D->CleanCut.bRouteRiskAmber);
					RouteRisk::GetPath(*D->GetTrails(), Ant->GetPathIndex(), *W, Tree, D->CleanCut.RouteCorridor);
					RouteRisk::SetJunctions(bJ);
					UE_LOG(LogLeafline, Log, TEXT("Leaf.TestWander: the walk's points judged before the cut (%.0f ms)"), (FPlatformTime::Seconds() - J0) * 1000.0);
				}
				// The cut starts with Leaf.Hold cut, a frame or more later: this frame is long (the walk was built in it).
				LeafDebug::CutStopAt = Size;
				UE_LOG(LogLeafline, Log, TEXT("Leaf.TestWander: at leaf %d, ready to hold the cut to size %.2f (Leaf.Hold cut)"), Best, Size);
				return;
			}
			if (!Ant->DebugCutLeaf(Best, Size))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestWander: could not cut leaf %d"), Best);
				return;
			}
			const FAntCutRecord Cut = Ant->GetLastCut();
			const int32 WalkPath = Ant->GetPathIndex();
			const double T0 = FPlatformTime::Seconds();
			D->SendHome(Ant);
			const double SendMs = (FPlatformTime::Seconds() - T0) * 1000.0;
			// For comparison (not on the send-home path any more): the loops-only route the switch-off rule would give.
			TArray<FTrailPoint> LoopsOnly;
			D->GetTrails()->BuildReturnRoute(Cut.Pos, Cut.Normal, WalkPath, 100.f,
				[Tree](const FVector& A, const FVector& B) { return Tree->StaysOnBark(A, B); }, LoopsOnly);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.TestWander: send home took %.1f ms; loops-only route %.1f m"), SendMs, WalkLength(LoopsOnly) / 100.0);
			// Check the line's route: every segment that touches a laid point (one not on the scout's walk), every 1 cm.
			const ALineSystem* LS = ALineSystem::Get(World);
			if (LS && LS->GetLines().Num() > 0 && LS->GetLines().Last().Worker == Ant->GetWorkerIndex())
			{
				const TArray<FTrailPoint>& Route = LS->GetLines().Last().Route;
				int32 Laid = 0, Segs = 0, Wood = 0, Air = 0, Gap = 0;
				TestRouteSegments(Tree, D->GetTrails()->GetPoints(WalkPath), Route, Laid, Segs, Wood, Air, Gap);
				UE_LOG(LogLeafline, Log, TEXT("Leaf.TestWander: line route check: %d points laid off the walk, %d segments touching them checked every 1 cm: %d into the wood, %d off the bark, %d across unjoined branches"),
					Laid, Segs, Wood, Air, Gap);
			}
		}));

	// --- Short routes: scripted checks of the strict shortcut test on made-up branches (Leaf.ShortcutCheck) ---

	/** A straight branch for a made-up skeleton: samples every 10 cm from From to To, one radius. */
	FTreeBranch MakeBranch(const FVector& From, const FVector& To, float Radius, int32 Level, int32 Parent, float ParentT)
	{
		FTreeBranch B;
		const double Len = FVector::Dist(From, To);
		const int32 N = FMath::Max(2, FMath::CeilToInt(Len / 10.0));
		for (int32 i = 0; i <= N; ++i)
		{
			B.Samples.Add(FMath::Lerp(From, To, double(i) / N));
			B.SampleRadius.Add(Radius);
			B.SampleDist.Add(float(Len * i / N));
			B.Bounds += B.Samples.Last();
		}
		B.Bounds = B.Bounds.ExpandBy(Radius + 1.0);
		B.Level = Level;
		B.Parent = Parent;
		B.ParentT = ParentT;
		B.BlendK = FMath::Min(0.3f * Radius, 30.f);
		return B;
	}

	struct FShortcutCase
	{
		const TCHAR* Name;
		FTrailPoint A, B;
		bool bExpectOk;
	};

	FAutoConsoleCommandWithWorldAndArgs CmdShortcutCheck(
		TEXT("Leaf.ShortcutCheck"),
		TEXT("Leaf.ShortcutCheck: short routes' strict shortcut test (ATrailNetwork::CheckShortcut) on made-up branches 50 m up: two 14 cm twigs side by side with a 6 cm and a 2 cm gap, a thin twig tip grazing the step over a bough (child of the bough, and unrelated), a twig running alongside its parent bough 4 cm off it far from its junction, a step cutting the corner of a 45 degree junction (all refused), and two that must pass (along a plain bough; across a junction onto the twig that carries straight on); plus the branch rule alone. Logs each verdict, its reason and PASS or FAIL against the expectation."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld*)
		{
			const double Z = 5000.0, H = 1.5;
			FTreeSkeleton Sk;
			Sk.Branches.Add(MakeBranch(FVector(-3000, 0, 0), FVector(-3000, 0, 8000), 100.f, 0, INDEX_NONE, 0.f)); // 0 trunk, far off
			// Two twigs side by side (siblings on the trunk), 14 cm radius: a 6 cm gap (1, 2) and a 2 cm gap (1, 3).
			Sk.Branches.Add(MakeBranch(FVector(0, 0, Z), FVector(300, 0, Z), 14.f, 3, 0, 0.6f));   // 1
			Sk.Branches.Add(MakeBranch(FVector(0, 34, Z), FVector(300, 34, Z), 14.f, 3, 0, 0.6f)); // 2: 6 cm from 1
			Sk.Branches.Add(MakeBranch(FVector(0, -30, Z), FVector(300, -30, Z), 14.f, 3, 0, 0.6f)); // 3: 2 cm from 1
			// A bough with a thin twig whose tip hangs 1 cm over its top (4: bough, 5: its twig), and the same with an
			// unrelated twig (6: bough, 7: twig on the trunk).
			Sk.Branches.Add(MakeBranch(FVector(0, 300, Z), FVector(300, 300, Z), 40.f, 2, 0, 0.62f));            // 4
			Sk.Branches.Add(MakeBranch(FVector(100, 300, Z + 43), FVector(100, 300, Z + 103), 2.f, 3, 4, 0.33f)); // 5
			Sk.Branches.Add(MakeBranch(FVector(0, 500, Z), FVector(300, 500, Z), 40.f, 2, 0, 0.64f));            // 6
			Sk.Branches.Add(MakeBranch(FVector(100, 500, Z + 43), FVector(100, 500, Z + 103), 2.f, 3, 0, 0.66f)); // 7
			// A plain bough (8), and a bough (9) with a twig (10) leaving it at 45 degrees upward.
			Sk.Branches.Add(MakeBranch(FVector(0, 700, Z), FVector(300, 700, Z), 40.f, 2, 0, 0.68f)); // 8
			Sk.Branches.Add(MakeBranch(FVector(0, 900, Z), FVector(400, 900, Z), 40.f, 2, 0, 0.7f));  // 9
			const FVector TwigDir = FVector(1, 0, 1).GetSafeNormal();
			Sk.Branches.Add(MakeBranch(FVector(150, 900, Z), FVector(150, 900, Z) + TwigDir * 300.0, 14.f, 3, 9, 0.375f)); // 10
			// A bough (11) and a twig (12) leaving it at its start and drifting slowly away beside it: 3 m out the two are
			// still only 4 cm apart (and their tops level), far from the junction.
			Sk.Branches.Add(MakeBranch(FVector(0, 1100, Z), FVector(400, 1100, Z), 40.f, 2, 0, 0.72f)); // 11
			Sk.Branches.Add(MakeBranch(FVector(0, 1100, Z), FVector(400, 1100 + 51.8 * 4.0 / 3.0, Z + 26.0 * 4.0 / 3.0), 14.f, 3, 11, 0.f)); // 12
			// A bough (13) and the twig (14) that carries straight on from its end: a junction a walk crosses without a bend.
			Sk.Branches.Add(MakeBranch(FVector(0, 1300, Z), FVector(200, 1300, Z), 40.f, 2, 0, 0.74f));  // 13
			Sk.Branches.Add(MakeBranch(FVector(200, 1300, Z), FVector(400, 1300, Z), 40.f, 3, 13, 1.f)); // 14
			// Round 3. Two 4 cm sibling twigs 3 cm apart (16, 17) on a bough far off (15).
			Sk.Branches.Add(MakeBranch(FVector(-600, 1700, Z - 300), FVector(-300, 1700, Z - 300), 20.f, 2, 0, 0.76f)); // 15
			Sk.Branches.Add(MakeBranch(FVector(0, 1700, Z), FVector(200, 1700, Z), 4.f, 3, 15, 0.5f));                // 16
			Sk.Branches.Add(MakeBranch(FVector(0, 1711, Z), FVector(200, 1711, Z), 4.f, 3, 15, 0.6f));                // 17
			// A thin 3 cm twig a scout rounds (18).
			Sk.Branches.Add(MakeBranch(FVector(0, 1900, Z), FVector(200, 1900, Z), 3.f, 3, 0, 0.78f));                // 18
			// A 4 cm parent (19) and its 4 cm child (20) leaving at 20 degrees: 25 cm out they are 1.1 cm apart.
			const FVector ChildDir = FVector(FMath::Cos(FMath::DegreesToRadians(20.0)), FMath::Sin(FMath::DegreesToRadians(20.0)), 0.0);
			Sk.Branches.Add(MakeBranch(FVector(0, 2100, Z), FVector(300, 2100, Z), 4.f, 2, 0, 0.8f));                 // 19
			Sk.Branches.Add(MakeBranch(FVector(0, 2100, Z), FVector(0, 2100, Z) + ChildDir * 300.0, 4.f, 3, 19, 0.f)); // 20
			// A 4 cm twig for the bark-level chord (21).
			Sk.Branches.Add(MakeBranch(FVector(0, 2300, Z), FVector(200, 2300, Z), 4.f, 3, 0, 0.82f));                // 21
			// Last round, H2: two unblended 4 cm branches meeting at 75 degrees (22, and its child 23).
			const FVector Dir75 = FVector(FMath::Cos(FMath::DegreesToRadians(75.0)), FMath::Sin(FMath::DegreesToRadians(75.0)), 0.0);
			Sk.Branches.Add(MakeBranch(FVector(0, 2500, Z), FVector(300, 2500, Z), 4.f, 2, 0, 0.84f));                // 22
			Sk.Branches.Last().BlendK = 0.f;
			Sk.Branches.Add(MakeBranch(FVector(150, 2500, Z), FVector(150, 2500, Z) + Dir75 * 200.0, 4.f, 3, 22, 0.5f)); // 23
			Sk.Branches.Last().BlendK = 0.f;
			FTreeField F;
			F.GroundZ = 0.0;
			F.Build(Sk, false);
			const FVector Up = FVector::UpVector;
			const FVector TwigTop = FVector(-1, 0, 1).GetSafeNormal();
			const FVector T12a = FVector(330, 1100 + 51.8 * 330.0 / 300.0, Z + 26.0 * 330.0 / 300.0 + 14.0 + H), T12n = Up;
			// The branch rule on its own: joined only where the twig leaves the bough, never two that are merely close.
			const bool bJoinNear = ATrailNetwork::BranchesJoined(Sk, 0.0, 11, 12, FVector(207, 1100 + 51.8 * 207.0 / 300.0, Z + 26.0 * 207.0 / 300.0 + 5.0));
			const bool bJoinFar = ATrailNetwork::BranchesJoined(Sk, 0.0, 11, 12, FVector(300, 1128, Z + 40));
			const bool bJoinSiblings = ATrailNetwork::BranchesJoined(Sk, 0.0, 1, 2, FVector(100, 17, Z + 14));
			UE_LOG(LogLeafline, Log, TEXT("Leaf.ShortcutCheck branch rule: bough and its twig at their junction ring %s (expected joined), 3 m out %s (expected not), two sibling twigs side by side %s (expected not): %s"),
				bJoinNear ? TEXT("joined") : TEXT("not joined"), bJoinFar ? TEXT("joined") : TEXT("not joined"), bJoinSiblings ? TEXT("joined") : TEXT("not joined"),
				bJoinNear && !bJoinFar && !bJoinSiblings ? TEXT("PASS") : TEXT("FAIL"));
			const TArray<FShortcutCase> Cases = {
				{ TEXT("two twigs, 6 cm gap"), { FVector(50, 0, Z + 14 + H), Up }, { FVector(170, 34, Z + 14 + H), Up }, false },
				{ TEXT("two twigs, 2 cm gap"), { FVector(50, 0, Z + 14 + H), Up }, { FVector(170, -30, Z + 14 + H), Up }, false },
				{ TEXT("twig tip grazing the step (twig on this bough)"), { FVector(40, 300, Z + 40 + H), Up }, { FVector(160, 300, Z + 40 + H), Up }, false },
				{ TEXT("twig tip grazing the step (unrelated twig)"), { FVector(40, 500, Z + 40 + H), Up }, { FVector(160, 500, Z + 40 + H), Up }, false },
				{ TEXT("bough to its twig where they run close, far from the junction"), { FVector(250, 1100, Z + 40 + H), Up }, { T12a, T12n }, false },
				{ TEXT("along a plain bough"), { FVector(40, 700, Z + 40 + H), Up }, { FVector(180, 700, Z + 40 + H), Up }, true },
				{ TEXT("across the junction onto the twig that carries straight on"), { FVector(120, 1300, Z + 40 + H), Up }, { FVector(280, 1300, Z + 40 + H), Up }, true },
				{ TEXT("over a 45 degree junction onto its twig (cuts the corner)"), { FVector(60, 900, Z + 40 + H), Up },
					{ FVector(150, 900, Z) + TwigDir * 120.0 + TwigTop * (14.0 + H), TwigTop }, false },
				// Round 3, high 3: a 4 cm parent and child 1.1 cm apart 25 cm from the child's start (inside the old junction
				// radius, outside the ring), top to top and flank to flank.
				{ TEXT("4 cm parent to child across a 1.1 cm gap, top to top"), { FVector(25, 2100, Z + 4 + H), Up },
					{ FVector(0, 2100, Z) + ChildDir * (25.0 / ChildDir.X) + FVector(0, 0, 4 + H), Up }, false },
				{ TEXT("4 cm parent to child across a 1.1 cm gap, flank to flank"),
					{ FVector(25, 2100, Z) + FVector(0, FMath::Sin(PI / 3), FMath::Cos(PI / 3)) * (4 + H), FVector(0, FMath::Sin(PI / 3), FMath::Cos(PI / 3)) },
					{ FVector(0, 2100, Z) + ChildDir * (25.0 / ChildDir.X) + FVector(-ChildDir.Y, ChildDir.X, 0) * (-(4 + H) * FMath::Sin(PI / 3)) + FVector(0, 0, (4 + H) * FMath::Cos(PI / 3)),
						(FVector(ChildDir.Y, -ChildDir.X, 0) * FMath::Sin(PI / 3) + FVector(0, 0, FMath::Cos(PI / 3))).GetSafeNormal() }, false },
				// Last round, H2: top to top over the crease of two unblended 4 cm branches meeting at 75 degrees, 19 and 31 cm.
				{ TEXT("75 degree unblended junction, 19 cm top to top"), { FVector(140, 2500, Z + 4 + H), Up },
					{ FVector(150, 2500, Z) + Dir75 * 14.0 + FVector(0, 0, 4 + H), Up }, false },
				{ TEXT("75 degree unblended junction, 31 cm top to top"), { FVector(130, 2500, Z + 4 + H), Up },
					{ FVector(150, 2500, Z) + Dir75 * 19.0 + FVector(0, 0, 4 + H), Up }, false },
				// ... and a 2.5 cm chord between two bark-level points (a scripted walk lies on the bark) on a 4 cm twig, which
				// dips 0.2 cm into the wood.
				{ TEXT("2.5 cm bark-level chord on a 4 cm twig"),
					{ FVector(100, 2300, Z) + FVector(0, -FMath::Sin(FMath::DegreesToRadians(18.21)), FMath::Cos(FMath::DegreesToRadians(18.21))) * 4.0,
						FVector(0, -FMath::Sin(FMath::DegreesToRadians(18.21)), FMath::Cos(FMath::DegreesToRadians(18.21))) },
					{ FVector(100, 2300, Z) + FVector(0, FMath::Sin(FMath::DegreesToRadians(18.21)), FMath::Cos(FMath::DegreesToRadians(18.21))) * 4.0,
						FVector(0, FMath::Sin(FMath::DegreesToRadians(18.21)), FMath::Cos(FMath::DegreesToRadians(18.21))) }, false },
			};
			int32 Good = 0;
			for (const FShortcutCase& Case : Cases)
			{
				const TCHAR* Why = TEXT("");
				TArray<FTrailPoint> Laid;
				double L = 0.0, Above = 0.0;
				const bool bOk = ATrailNetwork::CheckShortcut(F, Sk, Case.A, Case.B, &Laid, &L, &Why, &Above);
				const bool bAsExpected = bOk == Case.bExpectOk;
				Good += bAsExpected ? 1 : 0;
				UE_LOG(LogLeafline, Log, TEXT("Leaf.ShortcutCheck %s: %s (%s; %.0f cm straight, %.2f cm above the trail at most where checked%s), expected %s: %s"), Case.Name,
					bOk ? TEXT("accepted") : TEXT("refused"), Why, FVector::Dist(Case.A.Pos, Case.B.Pos), Above,
					bOk ? *FString::Printf(TEXT(", %.0f cm laid in %d points"), L, Laid.Num()) : TEXT(""),
					Case.bExpectOk ? TEXT("accepted") : TEXT("refused"), bAsExpected ? TEXT("PASS") : TEXT("FAIL"));
			}
			int32 Total = Cases.Num();
			auto Report = [&](const TCHAR* Name, bool bPass, const FString& What)
			{
				++Total;
				Good += bPass ? 1 : 0;
				UE_LOG(LogLeafline, Log, TEXT("Leaf.ShortcutCheck %s: %s: %s"), Name, *What, bPass ? TEXT("PASS") : TEXT("FAIL"));
			};
			// High 1: a scout walked twig 17 (samples 20 cm apart, a low frame rate) and the flank of its sibling 16, 3 cm
			// away, and cut on 17's top between two samples. The nearest sample facing the same way is on 16; the start must
			// still be on 17, with a checked stretch to the cut.
			{
				TArray<FTrailPoint> Walk;
				const FVector Flank = FVector(0, FMath::Sin(PI / 3), FMath::Cos(PI / 3));
				for (int32 x = 0; x <= 200; x += 10) Walk.Add({ FVector(x, 1700, Z) + Flank * (4 + H), Flank }); // on 16
				const int32 OnB = Walk.Num();
				for (int32 x = 10; x <= 190; x += 20) Walk.Add({ FVector(x, 1711, Z + 4 + H), Up });            // on 17
				const FVector Cut(100, 1711, Z + 4 + H);
				int32 Nearest = INDEX_NONE;
				double Best = TNumericLimits<double>::Max();
				for (int32 i = 0; i < Walk.Num(); ++i)
				{
					const double D2 = FVector::DistSquared(Walk[i].Pos, Cut);
					if (FVector::DotProduct(Walk[i].Normal, Up) >= 0.3 && D2 < Best) { Best = D2; Nearest = i; }
				}
				TArray<FTrailPoint> Connector;
				const int32 Start = ATrailNetwork::PlanShortStart(F, Sk, Walk, Cut, Up, Connector);
				Report(TEXT("cut between samples beside a sibling twig"), Start >= OnB && Nearest < OnB,
					FString::Printf(TEXT("nearest same-facing sample %d (on %s, %.1f cm), start %d (on %s, %.1f cm, %d laid points to the cut)"),
						Nearest, Nearest >= OnB ? TEXT("the cut's twig") : TEXT("the sibling"), FMath::Sqrt(Best), Start,
						Start == INDEX_NONE ? TEXT("none") : (Start >= OnB ? TEXT("the cut's twig") : TEXT("the sibling")),
						Start == INDEX_NONE ? 0.0 : FVector::Dist(Walk[Start].Pos, Cut), Connector.Num()));
			}
			// High 2: a scout rounded the thin twig 18 between samples (its samples near the cut are on the side and the
			// underside, facing away) and cut on the top; yesterday's trail runs along the top right there. Nothing of its own
			// qualifies, so the route must be its raw walk: every point its own (yesterday's trail is never an input).
			{
				TArray<FTrailPoint> Walk, Yesterday;
				for (int32 x = 0; x <= 40; x += 10) Walk.Add({ FVector(x, 1900, Z + 3 + H), Up });
				for (int32 k = 1; k <= 6; ++k)
				{
					const double A = PI * k / 6.0; // from the top round the side to the underside
					const FVector N(0, FMath::Sin(A), FMath::Cos(A));
					Walk.Add({ FVector(40 + 5 * k, 1900, Z) + N * (3 + H), N });
				}
				for (int32 x = 75; x <= 120; x += 10) Walk.Add({ FVector(x, 1900, Z - 3 - H), -Up });
				for (int32 x = 60; x <= 160; x += 10) Yesterday.Add({ FVector(x, 1900, Z + 3 + H), Up });
				const FVector Cut(100, 1900, Z + 3 + H);
				TArray<FTrailPoint> Connector, Raw;
				const int32 Start = ATrailNetwork::PlanShortStart(F, Sk, Walk, Cut, Up, Connector);
				ATrailNetwork::RawWalkRoute(F, Sk, Walk, Cut, Up, Raw);
				int32 Own = 0, FromYesterday = 0;
				for (const FTrailPoint& R : Raw)
				{
					Own += Walk.ContainsByPredicate([&R](const FTrailPoint& W) { return W.Pos.Equals(R.Pos, 0.01); }) ? 1 : 0;
					FromYesterday += Yesterday.ContainsByPredicate([&R](const FTrailPoint& Y) { return Y.Pos.Equals(R.Pos, 0.01); }) ? 1 : 0;
				}
				const bool bEndsAtCut = Raw.Num() > 0 && Raw.Last().Pos.Equals(Cut, 0.01);
				Report(TEXT("twig-rounding cut with its samples facing away, beside yesterday's trail"),
					Start == INDEX_NONE && FromYesterday == 0 && Own + (bEndsAtCut ? 1 : 0) == Raw.Num(),
					FString::Printf(TEXT("start %d (none expected), raw walk of %d points: %d its own, %d from yesterday's trail, %s"),
						Start, Raw.Num(), Own, FromYesterday, bEndsAtCut ? TEXT("ends at the cut") : TEXT("ends on its walk short of the cut")));
				// With the cut recorded in the walk (as a cut now does), the start is the cut itself.
				Walk.Add({ Cut, Up });
				const int32 Start2 = ATrailNetwork::PlanShortStart(F, Sk, Walk, Cut, Up, Connector);
				Report(TEXT("the same with the cut recorded in the walk"), Start2 == Walk.Num() - 1,
					FString::Printf(TEXT("start %d (the cut's sample is %d)"), Start2, Walk.Num() - 1));
			}
			UE_LOG(LogLeafline, Log, TEXT("Leaf.ShortcutCheck: %d of %d as expected"), Good, Total);
		}));

	// --- Short routes: two scouts on opposite sides of the trunk (Leaf.TestSides) ---

	/** Exposure and side of the tree along a route, by 5 m height band: mean exposure (the wind map's 0..1), the mean
	 *  heading round the trunk (degrees, 0 = +X), and how many points. */
	FString SideProfile(const ATreeActor* Tree, const AWindSystem* Wind, const TArray<FTrailPoint>& Route, double BaseZ)
	{
		struct FBand { double Exp = 0.0, Sx = 0.0, Sy = 0.0; int32 N = 0; };
		TMap<int32, FBand> Bands;
		const FVector Axis = Tree->GetSkeleton().TrunkBase;
		for (const FTrailPoint& P : Route)
		{
			FBand& B = Bands.FindOrAdd(FMath::FloorToInt((P.Pos.Z - BaseZ) / 500.0));
			B.Exp += Wind ? Wind->GetExposure(P.Pos, P.Normal) : 0.0;
			const FVector Out = (P.Pos - Axis).GetSafeNormal2D();
			B.Sx += Out.X;
			B.Sy += Out.Y;
			++B.N;
		}
		Bands.KeySort([](int32 A, int32 B) { return A < B; });
		FString Text;
		for (const TPair<int32, FBand>& It : Bands)
		{
			const FBand& B = It.Value;
			const double Heading = FMath::RadiansToDegrees(FMath::Atan2(B.Sy, B.Sx));
			Text += FString::Printf(TEXT(" [%d-%d m: exposure %.2f, heading %.0f, %d pts]"), It.Key * 5, It.Key * 5 + 5, B.Exp / FMath::Max(B.N, 1),
				Heading < 0.0 ? Heading + 360.0 : Heading, B.N);
		}
		return Text;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdTestSides(
		TEXT("Leaf.TestSides"),
		TEXT("Leaf.TestSides [seed]: short routes test. Scout 1 walks straight to a leaf on the windward side, scout 2 wanders (Leaf.TestWander's detours) to one on the lee side; both walks start together at the nest. Both cut and are sent home. Logs, for line 2: route points taken from another trail (must be 0), and the exposure and heading round the trunk by 5 m band of its route and of the loops-only route (the switch-off rule)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const int32 Seed = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 7;
			ADayDirector* D = ADayDirector::Get(World);
			ATreeActor* Tree = ATreeActor::Get(World);
			const AWindSystem* Wind = AWindSystem::Get(World);
			ALineSystem* LS = ALineSystem::Get(World);
			if (!D || !Tree || !D->GetNest() || !D->GetTrails() || !LS)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestSides: needs a running day"));
				return;
			}
			const FVector NestLoc = D->GetNest()->GetActorLocation();
			const FTreeSkeleton& Sk = Tree->GetSkeleton();
			// Leaves with pieces and a limb and a bough under them, in the lowest 20 m of such leaves, ranked by how squarely
			// they face into the wind (scout 1) or away from it (scout 2); the two at least 120 degrees apart round the trunk.
			const FLeafSet& Leaves = Tree->GetLeaves();
			const FVector Upwind = Wind ? -Wind->GetDirection().GetSafeNormal2D() : FVector::ForwardVector;
			const FVector Axis = Sk.TrunkBase;
			TArray<int32> Cands;
			double MinZ = TNumericLimits<double>::Max();
			for (int32 i = 0; i < Leaves.Num(); ++i)
			{
				const FTreeLeaf& L = Leaves.Get(i);
				if (!L.CanCut() || Leaves.PiecesLeft(i, 0.5f, 0.38f) < 1) continue;
				int32 Depth = 0;
				for (int32 b = L.Branch; Sk.Branches.IsValidIndex(b); b = Sk.Branches[b].Parent) ++Depth;
				if (Depth < 3) continue;
				Cands.Add(i);
				MinZ = FMath::Min(MinZ, (double)L.Base.Z);
			}
			TArray<TPair<double, int32>> Windward, Lee;
			for (const int32 i : Cands)
			{
				const FTreeLeaf& L = Leaves.Get(i);
				if (L.Base.Z > MinZ + 2000.0) continue;
				const double Facing = FVector::DotProduct((L.Base - Axis).GetSafeNormal2D(), Upwind);
				const double Low = (L.Base.Z - MinZ) / 2000.0 * 0.3 + FRandomStream(Seed * 7919 + i).FRandRange(0.f, 0.05f);
				Windward.Add({ Facing - Low, i });
				Lee.Add({ -Facing - Low, i });
			}
			auto ByScore = [](const TPair<double, int32>& X, const TPair<double, int32>& Y) { return X.Key > Y.Key; };
			Windward.Sort(ByScore);
			Lee.Sort(ByScore);
			int32 L1 = INDEX_NONE, L2 = INDEX_NONE;
			TArray<FTrailPoint> W1, Direct2, W2;
			FVector4 Parts;
			for (int32 k = 0; k < FMath::Min(Windward.Num(), 20) && L1 == INDEX_NONE; ++k)
			{
				if (BuildTestWalk(Tree, NestLoc, Windward[k].Value, W1)) L1 = Windward[k].Value;
			}
			for (int32 k = 0; k < FMath::Min(Lee.Num(), 30) && L1 != INDEX_NONE && L2 == INDEX_NONE; ++k)
			{
				const int32 Leaf = Lee[k].Value;
				const FVector H1 = (Leaves.Get(L1).Base - Axis).GetSafeNormal2D(), H2 = (Leaves.Get(Leaf).Base - Axis).GetSafeNormal2D();
				if (FVector::DotProduct(H1, H2) > FMath::Cos(FMath::DegreesToRadians(120.f))) continue;
				if (BuildTestWalk(Tree, NestLoc, Leaf, Direct2) && BuildWanderWalk(Tree, Direct2, Leaf, W2, Parts)) L2 = Leaf;
			}
			if (L1 == INDEX_NONE || L2 == INDEX_NONE)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestSides: no pair of leaves on opposite sides with walks (%d candidates)"), Cands.Num());
				return;
			}
			{
				const FVector H1 = (Leaves.Get(L1).Base - Axis).GetSafeNormal2D(), H2 = (Leaves.Get(L2).Base - Axis).GetSafeNormal2D();
				UE_LOG(LogLeafline, Log, TEXT("Leaf.TestSides: leaf %d windward (heading %.0f, %.1f m up), leaf %d lee (heading %.0f, %.1f m up), %.0f degrees apart round the trunk; wind from heading %.0f"),
					L1, FMath::RadiansToDegrees(FMath::Atan2(H1.Y, H1.X)), (Leaves.Get(L1).Base.Z - NestLoc.Z) / 100.0,
					L2, FMath::RadiansToDegrees(FMath::Atan2(H2.Y, H2.X)), (Leaves.Get(L2).Base.Z - NestLoc.Z) / 100.0,
					FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(H1, H2), -1.0, 1.0))),
					FMath::RadiansToDegrees(FMath::Atan2(Upwind.Y, Upwind.X)));
			}
			int32 Path1 = INDEX_NONE, Path2 = INDEX_NONE;
			int32 Worker2 = INDEX_NONE;
			FAntCutRecord Cut2;
			for (int32 k = 0; k < 2; ++k)
			{
				const int32 Leaf = k == 0 ? L1 : L2;
				const TArray<FTrailPoint>& W = k == 0 ? W1 : W2;
				AAntPawn* Ant = D->DebugTakeNextScout();
				if (!Ant)
				{
					UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestSides: no scout to send"));
					return;
				}
				for (const FTrailPoint& P : W) D->GetTrails()->AddPoint(Ant->GetPathIndex(), P.Pos, P.Normal);
				Ant->GetAntMovement()->TeleportTo(W.Last().Pos, W.Last().Pos - W[W.Num() - 2].Pos);
				if (!Ant->DebugCutLeaf(Leaf, 0.5f))
				{
					UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestSides: could not cut leaf %d"), Leaf);
					return;
				}
				(k == 0 ? Path1 : Path2) = Ant->GetPathIndex();
				if (k == 1)
				{
					Worker2 = Ant->GetWorkerIndex();
					Cut2 = Ant->GetLastCut();
				}
				UE_LOG(LogLeafline, Log, TEXT("Leaf.TestSides: scout %d (worker %d) to leaf %d on the %s side, walk %.1f m"), k + 1,
					Ant->GetWorkerIndex(), Leaf, k == 0 ? TEXT("windward") : TEXT("lee"), WalkLength(W) / 100.0);
				D->SendHome(Ant);
			}
			const FColonyLine* Line2 = nullptr;
			for (const FColonyLine& L : LS->GetLines()) if (L.Worker == Worker2) Line2 = &L;
			if (!Line2)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestSides: line 2 was not laid"));
				return;
			}
			// Route points that are another trail's points and not this scout's (the walks share their first metres).
			auto Key = [](const FVector& P) { return FIntVector(FMath::RoundToInt(P.X * 10.0), FMath::RoundToInt(P.Y * 10.0), FMath::RoundToInt(P.Z * 10.0)); };
			TSet<FIntVector> Own, Other;
			for (const FTrailPoint& P : D->GetTrails()->GetPoints(Path2)) Own.Add(Key(P.Pos));
			for (int32 p = 0; p < D->GetTrails()->NumPaths(); ++p)
			{
				if (p == Path2) continue;
				// The line's own trail (AddRoutePath copies its route) is not another trail.
				const TArray<FTrailPoint>& Pp = D->GetTrails()->GetPoints(p);
				if (D->GetTrails()->IsRoutePath(p) && Pp.Num() == Line2->Route.Num() && Pp.Num() > 0
					&& Pp[0].Pos.Equals(Line2->Route[0].Pos, 0.01) && Pp.Last().Pos.Equals(Line2->Route.Last().Pos, 0.01))
				{
					continue;
				}
				for (const FTrailPoint& P : D->GetTrails()->GetPoints(p)) Other.Add(Key(P.Pos));
			}
			int32 Taken = 0, OnOwn = 0;
			for (const FTrailPoint& P : Line2->Route)
			{
				const FIntVector K = Key(P.Pos);
				OnOwn += Own.Contains(K) ? 1 : 0;
				Taken += !Own.Contains(K) && Other.Contains(K) ? 1 : 0;
			}
			TArray<FTrailPoint> LoopsOnly;
			D->GetTrails()->BuildReturnRoute(Cut2.Pos, Cut2.Normal, Path2, 100.f,
				[Tree](const FVector& A, const FVector& B) { return Tree->StaysOnBark(A, B); }, LoopsOnly);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.TestSides: line %d (scout 2): %d route points, %d on its own walk, %d taken from another trail; %.1f m (loops-only %.1f m)"),
				Line2->Number, Line2->Route.Num(), OnOwn, Taken, WalkLength(Line2->Route) / 100.0, WalkLength(LoopsOnly) / 100.0);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.TestSides: line route profile:%s"), *SideProfile(Tree, Wind, Line2->Route, NestLoc.Z));
			UE_LOG(LogLeafline, Log, TEXT("Leaf.TestSides: loops-only profile:%s"), *SideProfile(Tree, Wind, LoopsOnly, NestLoc.Z));
			UE_LOG(LogLeafline, Log, TEXT("Leaf.TestSides: scout 1 walk profile:%s"), *SideProfile(Tree, Wind, W1, NestLoc.Z));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdConfirm(
		TEXT("Leaf.Confirm"),
		TEXT("Leaf.Confirm: the confirm button on the screen showing now (title, move card, recap, nest), as AutoPlay presses it (tests that move trees)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ADayDirector* D = ADayDirector::Get(World))
			{
				const EDayPhase Was = D->GetPhase();
				D->MenuConfirm();
				UE_LOG(LogLeafline, Log, TEXT("Leaf.Confirm: %s to %s"), *UEnum::GetValueAsString(Was), *UEnum::GetValueAsString(D->GetPhase()));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdTestCircle(
		TEXT("Leaf.TestCircle"),
		TEXT("Leaf.TestCircle [laps] [frame cm] [max radius cm] [seed]: a scout walks to a leaf on a thin twig (radius at most max radius, default 5 cm), circles the twig laps times (default 3; 0: half a turn down to its underside, 30 cm along it, half a turn back up, no loop) as a player sprinting round it would (positions every frame cm, default 6.7: 400 cm/s at 60 fps), its trail recorded by the game's own rule (AAntPawn::ShouldRecordPoint and, by turn, AppendSteppedPoints; FDayTuning::bRecordTurns), cuts and is sent home: recruits then follow its line round the twig. Logs the recorded points round the twig and how many recorded steps pass through the wood (with Leaf.FollowDiag 1 the followers are checked)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const int32 Laps = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 0, 20) : 3;
			const double FrameStep = Args.Num() > 1 ? FMath::Max(0.5, FCString::Atod(*Args[1])) : 6.7;
			const double MaxR = Args.Num() > 2 ? FMath::Max(1.0, FCString::Atod(*Args[2])) : 5.0;
			const int32 Seed = Args.Num() > 3 ? FCString::Atoi(*Args[3]) : 7;
			ADayDirector* D = ADayDirector::Get(World);
			ATreeActor* Tree = ATreeActor::Get(World);
			if (!D || !Tree || !D->GetNest() || !D->GetTrails())
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestCircle: needs a running day"));
				return;
			}
			const FTreeField& F = Tree->GetField();
			const FTreeSkeleton& Sk = Tree->GetSkeleton();
			const FLeafSet& Leaves = Tree->GetLeaves();
			const FVector NestLoc = D->GetNest()->GetActorLocation();
			constexpr double H = 1.5;
			// Leaves with pieces on a twig thin enough near them, lowest first (a short walk), shuffled a little by the seed.
			TArray<TPair<double, int32>> Ranked;
			FRandomStream R(Seed);
			for (int32 i = 0; i < Leaves.Num(); ++i)
			{
				const FTreeLeaf& L = Leaves.Get(i);
				if (!L.CanCut() || Leaves.PiecesLeft(i, 0.5f, 0.38f) < 1 || !Sk.Branches.IsValidIndex(L.Branch)) continue;
				const FTreeBranch& B = Sk.Branches[L.Branch];
				const float Sa = NearestArc(B, L.Base);
				float Rad = 0.f;
				TreeSkeleton::SampleAt(B, FMath::Clamp(Sa / FMath::Max(B.Length(), 1.f), 0.f, 1.f), &Rad);
				if (Rad > MaxR || Rad < 2.0) continue;
				Ranked.Add({ L.Base.Z + R.FRandRange(0.f, 300.f), i });
			}
			Ranked.Sort([](const TPair<double, int32>& X, const TPair<double, int32>& Y) { return X.Key < Y.Key; });
			int32 Leaf = INDEX_NONE;
			TArray<FTrailPoint> Walk;
			for (int32 k = 0; k < FMath::Min(Ranked.Num(), 30) && Leaf == INDEX_NONE; ++k)
			{
				if (BuildTestWalk(Tree, NestLoc, Ranked[k].Value, Walk) && Walk.Num() > 20) Leaf = Ranked[k].Value;
			}
			if (Leaf == INDEX_NONE)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestCircle: no leaf on a twig of at most %.1f cm with a test walk (%d candidates)"), MaxR, Ranked.Num());
				return;
			}
			// Where to circle: the walk's last point on the leaf's twig at least 25 cm before the leaf.
			const FTreeBranch& Twig = Sk.Branches[Leaves.Get(Leaf).Branch];
			int32 At = INDEX_NONE;
			double Back = 0.0;
			for (int32 i = Walk.Num() - 1; i > 0; --i)
			{
				Back += FVector::Dist(Walk[i].Pos, Walk[i - 1].Pos);
				int32 Br = INDEX_NONE;
				F.Distance(Walk[i - 1].Pos, &Br);
				if (Back >= 25.0 && Br == Leaves.Get(Leaf).Branch) { At = i - 1; break; }
			}
			if (At == INDEX_NONE) At = FMath::Max(Walk.Num() - 4, 0);
			const float Sc = NearestArc(Twig, Walk[At].Pos);
			const float TwigLen = FMath::Max(Twig.Length(), 1.f);
			FVector Tan;
			float Rad = 0.f;
			const FVector C0 = TreeSkeleton::SampleAt(Twig, FMath::Clamp(Sc / TwigLen, 0.f, 1.f), &Rad, &Tan);
			Tan = Tan.GetSafeNormal();
			FVector Ref = Walk[At].Pos - C0;
			Ref = (Ref - Tan * FVector::DotProduct(Ref, Tan)).GetSafeNormal();
			if (Ref.IsNearlyZero()) Ref = FVector::CrossProduct(Tan, FVector::RightVector).GetSafeNormal();
			// The scout's path round the twig at its ride height, in 0.5 cm steps, through keyframes (cm along the twig,
			// angle round it): laps turns 3 cm along the twig per turn, or (laps 0) half a turn down to the underside over
			// 5 cm, 30 cm along it, half a turn back up over 5 cm. Then its positions every FrameStep of that path (one per
			// frame), each recorded or not by the game's rule.
			TArray<FVector2D> Keys;
			if (Laps > 0) Keys = { FVector2D(0, 0), FVector2D(3.0 * Laps, 2.0 * PI * Laps) };
			else Keys = { FVector2D(0, 0), FVector2D(5, PI), FVector2D(35, PI), FVector2D(40, 2.0 * PI) };
			TArray<FTrailPoint> Path;
			for (int32 kf = 1; kf < Keys.Num(); ++kf)
			{
				const FVector2D K0 = Keys[kf - 1], K1 = Keys[kf];
				const double SegLen = FMath::Sqrt(FMath::Square(K1.X - K0.X) + FMath::Square((Rad + H) * (K1.Y - K0.Y)));
				const int32 Fine = FMath::Max(1, FMath::CeilToInt(SegLen / 0.5));
				for (int32 k = (kf == 1 ? 0 : 1); k <= Fine; ++k)
				{
					const double T = double(k) / Fine;
					const double A = FMath::Lerp(K0.Y, K1.Y, T);
					const float Sk2 = FMath::Clamp(Sc + float(FMath::Lerp(K0.X, K1.X, T)), 0.f, TwigLen);
					float Rk = 0.f;
					FVector Tk;
					const FVector Ck = TreeSkeleton::SampleAt(Twig, Sk2 / TwigLen, &Rk, &Tk);
					Tk = Tk.GetSafeNormal();
					FVector Rr = (Ref - Tk * FVector::DotProduct(Ref, Tk)).GetSafeNormal();
					const FVector Dir = Rr * FMath::Cos(A) + FVector::CrossProduct(Tk, Rr) * FMath::Sin(A);
					FVector Q = Ck + Dir * (Rk + H), N;
					if (!F.Project(Q, N, H)) continue;
					Path.Add({ Q, N });
				}
			}
			const float EndS = Sc + float(Keys.Last().X);
			const float Spacing = D->Tuning.PathSpacing;
			const bool bTurns = D->Tuning.bRecordTurns;
			const float TurnDeg = D->Tuning.RecordTurnDegrees;
			TArray<FTrailPoint> Recorded;
			FVector LastPos = Walk[At].Pos, LastN = Walk[At].Normal;
			double Along = 0.0, NextFrame = FrameStep;
			for (int32 k = 1; k < Path.Num(); ++k)
			{
				Along += FVector::Dist(Path[k - 1].Pos, Path[k].Pos);
				if (Along < NextFrame && k + 1 < Path.Num()) continue;
				NextFrame += FrameStep;
				if (AAntPawn::ShouldRecordPoint(Path[k].Pos, Path[k].Normal, LastPos, LastN, Spacing, bTurns, TurnDeg))
				{
					// By turn, the step from the last point in pieces that stay off the wood, as UpdateRecording lays it.
					if (bTurns) AAntPawn::AppendSteppedPoints(F, LastPos, Path[k], H, Recorded);
					else Recorded.Add(Path[k]);
					LastPos = Path[k].Pos;
					LastN = Path[k].Normal;
				}
			}
			// The recorded steps round the twig that pass through the wood (checked every 0.5 cm).
			int32 Through = 0;
			double Deepest = 0.0, MaxTurn = 0.0;
			// (From the first recorded point on: the scripted walk's own point lies on the bark, not at the trail's height.)
			const TArray<FTrailPoint>& Round = Recorded;
			for (int32 k = 1; k < Round.Num(); ++k)
			{
				const int32 N = FMath::Max(1, FMath::CeilToInt(FVector::Dist(Round[k - 1].Pos, Round[k].Pos) / 0.5));
				double Min = 1.0e9;
				for (int32 j = 1; j < N; ++j) Min = FMath::Min(Min, F.Distance(FMath::Lerp(Round[k - 1].Pos, Round[k].Pos, double(j) / N)));
				if (Min < 0.0)
				{
					++Through;
					Deepest = FMath::Min(Deepest, Min);
				}
				MaxTurn = FMath::Max(MaxTurn, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Round[k - 1].Normal, Round[k].Normal), -1.0, 1.0))));
			}
			TArray<FTrailPoint> Full;
			Full.Append(Walk.GetData(), At + 1);
			Full.Append(Recorded);
			// The walk goes on from its first point past where the circling ended along the twig.
			int32 Resume = At + 1;
			for (int32 i = At + 1; i < Walk.Num(); ++i)
			{
				if (NearestArc(Twig, Walk[i].Pos) >= EndS + 2.f) { Resume = i; break; }
			}
			for (int32 i = Resume; i < Walk.Num(); ++i) Full.Add(Walk[i]);
			AAntPawn* Ant = D->DebugTakeNextScout();
			if (!Ant)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestCircle: no scout to send"));
				return;
			}
			for (const FTrailPoint& P : Full) D->GetTrails()->AddPoint(Ant->GetPathIndex(), P.Pos, P.Normal);
			Ant->GetAntMovement()->TeleportTo(Full.Last().Pos, Full.Last().Pos - Full[Full.Num() - 2].Pos);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.TestCircle: worker %d circles a %.1f cm twig (branch %d) %d times at %s, frames every %.1f cm, recording by turn %s: %d points recorded round it, %d recorded steps through the wood (deepest %.2f cm), the largest turn between recorded points %.0f degrees; then to leaf %d (%.1f m up)"),
				Ant->GetWorkerIndex(), Rad, Leaves.Get(Leaf).Branch, Laps, *Walk[At].Pos.ToCompactString(), FrameStep, bTurns ? TEXT("on") : TEXT("off"),
				Recorded.Num(), Through, Deepest, MaxTurn, Leaf, (Leaves.Get(Leaf).Base.Z - NestLoc.Z) / 100.0);
			if (!Ant->DebugCutLeaf(Leaf, 0.5f))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TestCircle: could not cut leaf %d"), Leaf);
				return;
			}
			D->SendHome(Ant);
			const ALineSystem* LS = ALineSystem::Get(World);
			if (LS && LS->GetLines().Num() > 0 && LS->GetLines().Last().Worker == Ant->GetWorkerIndex())
			{
				const TArray<FTrailPoint>& Route = LS->GetLines().Last().Route;
				int32 RouteThrough = 0;
				for (int32 k = 1; k < Route.Num(); ++k)
				{
					const int32 N = FMath::Max(1, FMath::CeilToInt(FVector::Dist(Route[k - 1].Pos, Route[k].Pos) / 0.5));
					for (int32 j = 1; j < N; ++j)
					{
						if (F.Distance(FMath::Lerp(Route[k - 1].Pos, Route[k].Pos, double(j) / N)) < -1.0) { ++RouteThrough; break; }
					}
				}
				UE_LOG(LogLeafline, Log, TEXT("Leaf.TestCircle: line %d route, %d points, %.1f m: %d steps more than 1 cm into the wood"), LS->GetLines().Last().Number,
					Route.Num(), WalkLength(Route) / 100.0, RouteThrough);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdTestLines(
		TEXT("Leaf.TestLines"),
		TEXT("Leaf.TestLines <count> [size] [exposed|sheltered|any] [seed]: scouts lay lines at once to leaves in the lowest leafy band (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const int32 Count = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 3;
			const float Size = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.5f;
			const FString Side = Args.Num() > 2 ? Args[2].ToLower() : FString(TEXT("any"));
			const int32 Seed = Args.Num() > 3 ? FCString::Atoi(*Args[3]) : 7;
			LayTestLines(World, Count, Size, Side, Seed);
		}));

	// Unattended days: scripted scouts lay random lines, the harvest is skipped, menus are confirmed. Every day must end.
	struct FAutoPlay
	{
		TWeakObjectPtr<UWorld> World;
		int32 DaysLeft = 0;
		int32 DaysDone = 0;
		int32 LinesPerDay = 3;
		bool bSkip = true;
		bool bGusts = true;
		bool bBuy = false;
		bool bQuit = false;
		/** Read the save again before each new day and regrow the tree from it (the launch path). */
		bool bReload = false;
		/** Leaf.TreeReport at the start of each day. */
		bool bReport = false;
		/** give<N>: haul added at the start of each day (reaches the milestones quickly; saved at day end like any haul). */
		float GivePerDay = 0.f;
		/** hold<S> (the bird's tests): the last scout stays out with its piece for S sim seconds of shift at HoldSpeed, with
		 *  the other lines already worked, before it is sent home and the harvest starts. 0: the shift ends at once. */
		float HoldSeconds = 0.f;
		float HoldSpeed = 8.f;
		/** holdgrip: the held scout grips through the hold (a player who grips when the bird dives or a gust comes). */
		bool bHoldGrip = false;
		/** holdgrip50: the held scout grips at the bird's call on every other dive at it (the first, third, ...), from the
		 *  call to just after the pass (released at a sim time, so runs repeat), and stands still on the others: the bird's
		 *  "held by gripping" outcome gets a number (overseer, 27 Nov). */
		bool bHoldGripHalf = false;
		int32 HeldDives = 0;
		FDelegateHandle BirdPicked;
		TWeakObjectPtr<ABirdSystem> BirdBound;
		/** safecut: the scouts cut the largest piece the cut arc calls safe today (LargestSafeCut) instead of a random size, as a
		 *  careful player does; the recruits copy it. The random draws stay, so the leaves picked are the same. */
		bool bSafeCut = false;
		/** routecut (R1): each scout cuts the largest piece the route-aware cut arc labels safe in any gust or safe on this
		 *  trail (judged on its own trail and its line's leaves), as a careful player who uses shelter does. */
		bool bRouteCut = false;
		/** notbigcut (R1's comparison): the largest piece under ratio 1, the one the old arc does not call too big (and the
		 *  route-aware arc labels safe in any gust), whatever the trail. */
		bool bNotBigCut = false;
		double HoldUntil = -1.0;
		TWeakObjectPtr<AAntPawn> Held;
		int32 LaidOnDay = -1;
		double DayStart = 0.0;
		double LastGust = 0.0;
		double HarvestSince = -1.0;
		double RunStart = 0.0;
		FTSTicker::FDelegateHandle Handle;
	};
	FAutoPlay Auto;

	/**
	 * The largest piece (size 0..1, in 0.01 steps) the cut arc shows as safe today: its risk at a full gust on fully exposed
	 * bark, as the HUD computes it (AWindSystem::PredictRiskRatio with the colony's Grip), stays under the wind's RiskyRatio,
	 * where the arc turns amber. At least the ant's smallest cut. OutRatio: that size's risk.
	 */
	float LargestSafeCut(UWorld* World, const AAntPawn* Ant, float& OutRatio, float Below = -1.f)
	{
		const AWindSystem* Wind = AWindSystem::Get(World);
		const ULeaflineGameInstance* GI = World ? Cast<ULeaflineGameInstance>(World->GetGameInstance()) : nullptr;
		OutRatio = 0.f;
		if (!Wind || !Ant) return -1.f;
		const float Grip = GI ? GI->GetGripMultiplier() : 1.f;
		float Best = Ant->Cut.MinSize;
		for (int32 i = 100; i >= 1; --i)
		{
			const float S = i / 100.f;
			if (Wind->PredictRiskRatio(Ant->DiameterForSize(S), Grip) < (Below > 0.f ? Below : Wind->Tuning.RiskyRatio))
			{
				Best = FMath::Max(S, Ant->Cut.MinSize);
				break;
			}
		}
		OutRatio = Wind->PredictRiskRatio(Ant->DiameterForSize(Best), Grip);
		return Best;
	}

	/** holdgrip50: the bird has picked its target (from the fixed step; only debug input and a scheduled release here). */
	void OnAutoBirdPicked(ABirdSystem* Bird, AAntPawn* Ant, float SecondsToPass)
	{
		if (!Auto.bHoldGripHalf || !Ant || Ant != Auto.Held.Get() || Auto.HoldUntil < 0.0) return;
		ALineSystem* L = Auto.World.IsValid() ? ALineSystem::Get(Auto.World.Get()) : nullptr;
		const int32 K = ++Auto.HeldDives;
		if ((K % 2) == 1 && L)
		{
			LeafDebug::HoldGrip = 600.f; // released by the scheduled command, half a sim second after the pass
			Ant->DebugGripNow(true);     // in this fixed step (review item 6), not on the next player tick
			L->ScheduleAtSim(L->GetSimTime() + SecondsToPass + 0.5, TEXT("Leaf.Hold grip 0"));
			UE_LOG(LogLeafline, Log, TEXT("AutoPlay: worker %d grips at the bird's call (dive %d at it), until 0.5 s after the pass"), Ant->GetWorkerIndex(), K);
		}
		else
		{
			UE_LOG(LogLeafline, Log, TEXT("AutoPlay: worker %d does not grip (dive %d at it)"), Ant->GetWorkerIndex(), K);
		}
	}

	bool AutoTick(float)
	{
		UWorld* World = Auto.World.Get();
		ADayDirector* D = World ? ADayDirector::Get(World) : nullptr;
		if (!D || Auto.DaysLeft <= 0)
		{
			Auto.Handle.Reset();
			return false;
		}
		const double Now = FPlatformTime::Seconds();
		switch (D->GetPhase())
		{
		case EDayPhase::Title:
		case EDayPhase::Move:
			D->MenuConfirm();
			break;
		case EDayPhase::Shift:
			if (Auto.LaidOnDay != D->GetDay())
			{
				Auto.LaidOnDay = D->GetDay();
				Auto.DayStart = Now;
				Auto.HarvestSince = -1.0;
				FRandomStream R(D->GetSeed() + 31 * D->GetDay());
				float Size = R.FRandRange(0.3f, 0.95f);
				const TCHAR* Sides[] = { TEXT("any"), TEXT("exposed"), TEXT("sheltered") };
				// Same draw order as the old one-line call compiled to (MSVC evaluated the arguments right to left).
				const int32 PickSeed = R.RandRange(1, 100000);
				const int32 SideIndex = R.RandRange(0, 2);
				if (Auto.bSafeCut || Auto.bNotBigCut)
				{
					APlayerController* PC = World->GetFirstPlayerController();
					const AWindSystem* Wind = AWindSystem::Get(World);
					float Ratio = 0.f;
					const float Safe = LargestSafeCut(World, PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr, Ratio, Auto.bNotBigCut ? 1.f : -1.f);
					if (Safe > 0.f && Wind)
					{
						UE_LOG(LogLeafline, Log, TEXT("AutoPlay: day %d safe cut %.2f (risk %.2f at a full gust, %s from %.2f; peak force %.2f; the random size was %.2f)"),
							D->GetDay(), Safe, Ratio, Auto.bNotBigCut ? TEXT("too big") : TEXT("amber"), Auto.bNotBigCut ? 1.f : Wind->Tuning.RiskyRatio, Wind->GetPeakForce(), Size);
						Size = Safe;
					}
					else
					{
						UE_LOG(LogLeafline, Warning, TEXT("AutoPlay: day %d no ant or wind for the safe cut; random size %.2f"), D->GetDay(), Size);
					}
				}
				{
					// How the cut arc would label the day's size (the economy reports split the haul by it): its ratio at a full
					// gust on fully exposed bark with the colony's Grip, too big from 1, risky from the wind's RiskyRatio.
					APlayerController* PC = World->GetFirstPlayerController();
					const AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
					const AWindSystem* Wind = AWindSystem::Get(World);
					const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(World->GetGameInstance());
					if (Ant && Wind)
					{
						const float Arc = Wind->PredictRiskRatio(Ant->DiameterForSize(Size), GI ? GI->GetGripMultiplier() : 1.f);
						UE_LOG(LogLeafline, Log, TEXT("AutoPlay: day %d cut size %.2f, arc %.3f (%s)"), D->GetDay(), Size, Arc,
							Arc >= 1.f ? TEXT("too big") : (Arc >= Wind->Tuning.RiskyRatio ? TEXT("risky") : TEXT("safe")));
					}
				}
				if (Auto.GivePerDay > 0.f)
				{
					if (ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(World->GetGameInstance())) GI->AddHaul(Auto.GivePerDay);
				}
				if (Auto.bReport)
				{
					if (ATreeActor* Tree = ATreeActor::Get(World)) Tree->LogTreeReport(FString::Printf(TEXT("day %d tree %d day %d"), D->GetDay(), D->GetStage() + 1, D->GetDayOnTree()));
				}
				AAntPawn* HeldAnt = nullptr;
				LayTestLines(World, Auto.LinesPerDay, Size, D->IsOneTree() ? FString(TEXT("climb")) : FString(Sides[SideIndex]), PickSeed,
					Auto.HoldSeconds > 0.f ? &HeldAnt : nullptr, Auto.bRouteCut);
				ALineSystem* HL = LinesOf(World);
				Auto.HoldUntil = -1.0;
				Auto.Held = HeldAnt;
				if (HeldAnt && HL)
				{
					// The end of the hold is scheduled at a sim time (as Leaf.AtSim does), so two runs end it at the same step.
					Auto.HoldUntil = HL->GetSimTime() + Auto.HoldSeconds;
					HL->SetSpeedFactor(Auto.HoldSpeed);
					if (Auto.bHoldGrip)
					{
						LeafDebug::HoldGrip = Auto.HoldSeconds / FMath::Max(Auto.HoldSpeed, 1.f) + 60.f;
						HL->ScheduleAtSim(Auto.HoldUntil, TEXT("Leaf.Hold grip 0"));
					}
					HL->ScheduleAtSim(Auto.HoldUntil, TEXT("Leaf.SendHome"));
					HL->ScheduleAtSim(Auto.HoldUntil, TEXT("Leaf.Harvest"));
					UE_LOG(LogLeafline, Log, TEXT("AutoPlay: worker %d holds the shift open for %.0f sim s at x%.0f%s"), HeldAnt->GetWorkerIndex(), Auto.HoldSeconds,
						Auto.HoldSpeed, Auto.bHoldGrip ? TEXT(", gripping") : TEXT(""));
				}
				else
				{
					D->ForceHarvest();
				}
			}
			else if (Auto.HoldUntil >= 0.0)
			{
				// Holding: the scheduled Leaf.SendHome and Leaf.Harvest end it (and the shift with it).
			}
			else if (Auto.bSkip && Now - Auto.DayStart > 2.0)
			{
				// No recruit work, so no harvest to skip: the scouts walking home (on the line system's clock) are
				// fast-forwarded the same way. EndDay sets the speed back to 1.
				bool bAnyOut = false;
				for (int32 w = 0; w < D->NumWorkers(); ++w)
				{
					const EWorkerState WS = D->GetWorkerState(w);
					bAnyOut |= WS == EWorkerState::Waiting || WS == EWorkerState::Out;
				}
				ALineSystem* L = LinesOf(World);
				if (!bAnyOut && L && L->GetSpeedFactor() < L->Tuning.SkipSpeed) L->SetSpeedFactor(L->Tuning.SkipSpeed);
			}
			break;
		case EDayPhase::Harvest:
			if (Auto.HarvestSince < 0.0) Auto.HarvestSince = Now;
			if (Auto.bSkip && Now - Auto.HarvestSince > 2.0) D->SkipHarvest();
			if (Auto.bGusts && Now - Auto.LastGust > 25.0 && !Auto.bSkip)
			{
				Auto.LastGust = Now;
				if (AWindSystem* W = AWindSystem::Get(World)) W->TriggerGust(1.f);
			}
			break;
		case EDayPhase::Recap:
			UE_LOG(LogLeafline, Log, TEXT("AutoPlay: day %d ended normally after %.0f s"), D->GetDay(), Now - Auto.DayStart);
			++Auto.DaysDone;
			if (--Auto.DaysLeft <= 0)
			{
				UE_LOG(LogLeafline, Log, TEXT("AutoPlay: done, %d days ended, %.0f s in all"), Auto.DaysDone, Now - Auto.RunStart);
				Auto.Handle.Reset();
				if (Auto.bQuit && !GIsEditor) FPlatformMisc::RequestExit(false);
				return false;
			}
			D->MenuConfirm();
			break;
		case EDayPhase::EndCard:
			UE_LOG(LogLeafline, Log, TEXT("AutoPlay: end card after %d days, %.0f s"), Auto.DaysDone, Now - Auto.RunStart);
			D->MenuConfirm();
			break;
		case EDayPhase::Nest:
			if (Auto.bBuy)
			{
				// Buy whatever is affordable, cheapest first, then start the next day.
				ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(World->GetGameInstance());
				for (bool bBought = true; GI && bBought;)
				{
					bBought = false;
					int32 Best = INDEX_NONE;
					// Brood first while recruits are on, to level 2 (a player who keeps the line buys recruits early), then the
					// cheapest affordable upgrade.
					const int32 Brood = static_cast<int32>(ELeaflineUpgrade::Brood);
					const bool bBroodFirst = D->IsNestRowVisible(Brood) && GI->CanAfford(Brood) && GI->GetUpgradeLevel(Brood) < 2;
					if (bBroodFirst) Best = Brood;
					for (int32 u = 0; u < LeaflineUpgrades::Count && !bBroodFirst; ++u)
					{
						// Puffballs (N2): AutoPlay never bursts one, so it never buys them (its runs stay comparable).
						if (u == static_cast<int32>(ELeaflineUpgrade::Puffballs)) continue;
						// O2b (overseer): Sunday's run reports the economy with and without Guards (Leaf.Tune flies bAutoPlayBuysGuards).
						if (u == static_cast<int32>(ELeaflineUpgrade::Guards))
						{
							const AFlySystem* Flies = AFlySystem::Get(D);
							if (Flies && !Flies->Tuning.bAutoPlayBuysGuards) continue;
						}
						if (!D->IsNestRowVisible(u) || !GI->CanAfford(u)) continue;
						if (Best == INDEX_NONE || GI->GetUpgradeCost(u) < GI->GetUpgradeCost(Best)) Best = u;
					}
					if (Best != INDEX_NONE && GI->Buy(Best))
					{
						bBought = true;
						UE_LOG(LogLeafline, Log, TEXT("AutoPlay: bought %s level %d"), LeaflineUpgrades::Get(Best)->Name, GI->GetUpgradeLevel(Best));
					}
				}
			}
			if (Auto.bReload)
			{
				if (ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(World->GetGameInstance())) GI->ReloadFromDisk();
				D->DebugForceRegrow();
			}
			D->SetNestSelection(LeaflineUpgrades::Count);
			D->MenuConfirm();
			break;
		default:
			break;
		}
		if (D->GetPhase() != EDayPhase::Nest && D->GetPhase() != EDayPhase::Recap && Auto.LaidOnDay == D->GetDay() && Now - Auto.DayStart > 900.0)
		{
			UE_LOG(LogLeafline, Error, TEXT("AutoPlay: day %d has not ended after %.0f s (phase %s)"), D->GetDay(), Now - Auto.DayStart,
				*UEnum::GetValueAsString(D->GetPhase()));
			Auto.DayStart = Now; // report again in 15 minutes rather than every tick
		}
		return true;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdAutoPlay(
		TEXT("Leaf.AutoPlay"),
		TEXT("Leaf.AutoPlay <days> [lines] [watch|skip] [buy] [reload] [report] [give<N>] [hold<S>] [holdgrip|holdgrip50] [safecut] [notbigcut] [routecut] [quit]: unattended days with scripted scouts and random lines (with one tree on, the lowest leaves left); logs whether every day ends; reload reads the save and regrows the tree before each day; report logs Leaf.TreeReport each morning; hold<S> keeps the last scout out with its piece for S sim seconds of shift (x8) before the harvest (the bird's tests), holdgrip has it grip meanwhile, holdgrip50 grip from the bird's call to just after the pass on every other dive at it; safecut cuts the largest piece the cut arc calls safe instead of a random size; notbigcut the largest the arc does not call too big (ratio under 1); routecut has each scout cut the largest piece the route-aware arc (R1) labels safe in any gust or safe on this trail; quit exits a standalone game when done. 0 stops."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			Auto.World = World;
			Auto.DaysLeft = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 20;
			Auto.LinesPerDay = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 3;
			Auto.bSkip = !(Args.Num() > 2 && Args[2].ToLower() == TEXT("watch"));
			Auto.bBuy = false;
			Auto.bQuit = false;
			Auto.bReload = false;
			Auto.bReport = false;
			Auto.GivePerDay = 0.f;
			Auto.HoldSeconds = 0.f;
			Auto.HoldUntil = -1.0;
			Auto.bHoldGrip = false;
			Auto.bHoldGripHalf = false;
			Auto.HeldDives = 0;
			Auto.bSafeCut = false;
			Auto.bRouteCut = false;
			Auto.bNotBigCut = false;
			for (int32 k = 2; k < Args.Num(); ++k)
			{
				if (Args[k].ToLower() == TEXT("holdgrip50")) Auto.bHoldGripHalf = true;
				else if (Args[k].ToLower() == TEXT("holdgrip")) Auto.bHoldGrip = true;
				else if (Args[k].ToLower().StartsWith(TEXT("hold"))) Auto.HoldSeconds = FMath::Max(FCString::Atof(*Args[k].Mid(4)), 0.f);
				Auto.bBuy |= Args[k].ToLower() == TEXT("buy");
				Auto.bQuit |= Args[k].ToLower() == TEXT("quit");
				Auto.bReload |= Args[k].ToLower() == TEXT("reload");
				Auto.bReport |= Args[k].ToLower() == TEXT("report");
				Auto.bSafeCut |= Args[k].ToLower() == TEXT("safecut");
				Auto.bRouteCut |= Args[k].ToLower() == TEXT("routecut");
				Auto.bNotBigCut |= Args[k].ToLower() == TEXT("notbigcut");
				if (Args[k].ToLower().StartsWith(TEXT("give"))) Auto.GivePerDay = FCString::Atof(*Args[k].Mid(4));
			}
			Auto.DaysDone = 0;
			Auto.LaidOnDay = -1;
			Auto.RunStart = FPlatformTime::Seconds();
			if (Auto.bHoldGripHalf)
			{
				ABirdSystem* Bird = ABirdSystem::Get(World);
				if (Bird && Auto.BirdBound.Get() != Bird)
				{
					Auto.BirdPicked = Bird->OnTargetPicked.AddStatic(&OnAutoBirdPicked);
					Auto.BirdBound = Bird;
				}
			}
			if (!Auto.Handle.IsValid() && Auto.DaysLeft > 0)
			{
				Auto.Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&AutoTick), 0.25f);
			}
			UE_LOG(LogLeafline, Log, TEXT("Leaf.AutoPlay: %d days, %d lines a day, harvest %s%s%s"), Auto.DaysLeft, Auto.LinesPerDay,
				Auto.bSkip ? TEXT("skipped") : TEXT("watched"), Auto.bBuy ? TEXT(", buying upgrades") : TEXT(""), Auto.bSafeCut ? TEXT(", safe cuts") : (Auto.bNotBigCut ? TEXT(", not-too-big cuts") : (Auto.bRouteCut ? TEXT(", route cuts") : TEXT(""))));
		}));
}

// Shelter knots (N1, docs/briefs/gameoff-new-features.md): Leaf.Knots, Leaf.GoKnot, Leaf.KnotView.
#include "AntTreeGame.h"
#include "Tree/TreeActor.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Ant/AntCamera.h"
#include "Game/LeaflinePlayerController.h"
#include "World/WindSystem.h"
#include "World/DayDirector.h"
#include "UI/KnotSight.h"
#include "Game/LeaflineGameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
	/** Leaf.KnotView holds the game camera (external drive, as Leaf.Shot does: the game's own exposure and lens). */
	bool GKnotViewOn = false;
	/** The knot the last Leaf.GoKnot went to (Leaf.GoKnot last: beside the same knot, whatever the wind did since). */
	int32 GLastKnot = INDEX_NONE;

	const TCHAR* LevelName(int32 Level)
	{
		return Level == 0 ? TEXT("trunk") : Level == 1 ? TEXT("limb") : TEXT("branch");
	}

	/** A point on the bark Offset from the knot's centre in its surface plane, projected onto the walking field. */
	bool KnotPoint(const ATreeActor& Tree, const FTreeKnot& K, const FVector& Offset, FVector& OutP, FVector& OutN)
	{
		OutP = K.Center + Offset + K.Normal * 30.0;
		return Tree.GetField().Project(OutP, OutN, 0.0);
	}

	/** Exposure 1 m beside the knot (across the branch), the way an ant there would get it. */
	float ExposureBeside(const ATreeActor& Tree, const AWindSystem& Wind, const FTreeKnot& K, double Beside)
	{
		FVector P, N;
		if (!KnotPoint(Tree, K, K.Side * Beside, P, N)) return -1.f;
		return Wind.GetExposure(P, N);
	}

	void KnotsCmd(UWorld* World, const TArray<FString>& Args)
	{
		ATreeActor* Tree = ATreeActor::Get(World);
		const bool bOn = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !ATreeActor::AreKnotsOn(Tree ? Tree->Params : FTreeParams());
		// The switch holds for every tree grown from now on (also when given at launch, before the first tree).
		ATreeActor::SetKnotsOverride(bOn ? 1 : 0);
		if (!Tree)
		{
			UE_LOG(LogLeafline, Log, TEXT("Leaf.Knots %d: no tree yet; knots %s on every tree grown from now on"), bOn ? 1 : 0, bOn ? TEXT("on") : TEXT("off"));
			return;
		}
		Tree->RebuildKnots();
		UE_LOG(LogLeafline, Log, TEXT("Leaf.Knots %d: %d knots on today's tree (placed again; the tree, its leaves and the day are unchanged)"),
			bOn ? 1 : 0, Tree->GetKnots().Num());
	}

	/** Leaf.KnotDents [0|1] [depth cm] [rim cm]: the knots' dents in the walking field (step 2) on or off, optionally their
	 *  size; the knots are placed again (where they were) and the dents put in at once. */
	void KnotDentsCmd(UWorld* World, const TArray<FString>& Args)
	{
		ATreeActor* Tree = ATreeActor::Get(World);
		const bool bOn = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !ATreeActor::AreKnotDentsOn(Tree ? Tree->Params : FTreeParams());
		ATreeActor::SetKnotDentsOverride(bOn ? 1 : 0);
		const bool bForce = Args.ContainsByPredicate([](const FString& A) { return A.Equals(TEXT("force"), ESearchCase::IgnoreCase); });
		ATreeActor::SetKnotDentsForce(bOn && bForce);
		if (!Tree)
		{
			UE_LOG(LogLeafline, Log, TEXT("Leaf.KnotDents %d: no tree yet; dents %s on every tree grown from now on"), bOn ? 1 : 0, bOn ? TEXT("on") : TEXT("off"));
			return;
		}
		if (Args.Num() > 1 && Args[1].IsNumeric()) Tree->Params.KnotDentDepth = FMath::Clamp(FCString::Atof(*Args[1]), 0.f, 20.f);
		if (Args.Num() > 2 && Args[2].IsNumeric()) Tree->Params.KnotDentRim = FMath::Clamp(FCString::Atof(*Args[2]), 0.f, 10.f);
		Tree->RebuildKnots();
		UE_LOG(LogLeafline, Log, TEXT("Leaf.KnotDents %d: dents %s on %d knots (%.0f cm deep, rim %.1f cm)"), bOn ? 1 : 0,
			Tree->AreKnotDentsActive() ? TEXT("in the walking field") : TEXT("not in the field"), Tree->GetKnots().Num(),
			Tree->Params.KnotDentDepth, Tree->Params.KnotDentRim);
	}

	/** Leaf.GoKnot [n|windward|list] [beside cm] [below cm] [min m]: the controlled ant to a knot, or beside / below it. */
	void GoKnotCmd(UWorld* World, const TArray<FString>& Args)
	{
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		AAntPawn* Ant = PC ? PC->GetAnt() : nullptr;
		ATreeActor* Tree = ATreeActor::Get(World);
		const AWindSystem* Wind = AWindSystem::Get(World);
		if (!Ant || !Ant->GetAntMovement() || !Tree)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.GoKnot: needs a running game with an ant"));
			return;
		}
		const TArray<FTreeKnot>& Knots = Tree->GetKnots();
		if (Knots.Num() == 0)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.GoKnot: no knots on this tree (Leaf.Knots 1)"));
			return;
		}
		const double Beside = Args.Num() > 1 ? FCString::Atod(*Args[1]) : 0.0;
		const double Below = Args.Num() > 2 ? FCString::Atod(*Args[2]) : 0.0;
		int32 Index = INDEX_NONE;
		const double MinZ = Args.Num() > 3 ? FCString::Atod(*Args[3]) * 100.0 : -1.0e9;
		if (Args.Num() > 0 && Args[0].Equals(TEXT("where"), ESearchCase::IgnoreCase))
		{
			// Where the ant is now, without moving it: the nearest knot, inside or not, and the exposure here.
			const FVector P = Ant->GetAntMovement()->GetSurfacePosition();
			double Dist = -1.0;
			const int32 Near = Tree->FindNearestKnot(P, 1.0e9, &Dist);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.GoKnot where: nearest knot %d, %.0f cm from its centre, %s the hollow, exposure %.2f, drift %.0f cm/s"),
				Near, Dist, Tree->FindKnotAt(P) != INDEX_NONE ? TEXT("inside") : TEXT("outside"),
				Wind ? Wind->GetExposure(P, Ant->GetAntMovement()->GetSurfaceNormal()) : -1.f, Ant->GetAntMovement()->GetWindPush().Size());
			return;
		}
		if (Args.Num() > 0 && Args[0].Equals(TEXT("list"), ESearchCase::IgnoreCase))
		{
			for (int32 i = 0; i < Knots.Num(); ++i)
			{
				const FTreeKnot& K = Knots[i];
				const int32 Level = Tree->GetSkeleton().Branches.IsValidIndex(K.Branch) ? Tree->GetSkeleton().Branches[K.Branch].Level : -2;
				UE_LOG(LogLeafline, Log, TEXT("Knot %d: %s (branch %d), %.1f m up, facing yaw %.0f, pitch %.0f; exposure 1 m beside %.2f"),
					i, LevelName(Level), K.Branch, K.Center.Z / 100.0, FMath::RadiansToDegrees(FMath::Atan2(K.Normal.Y, K.Normal.X)),
					FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(K.Normal.Z, -1.0, 1.0))), Wind ? ExposureBeside(*Tree, *Wind, K, 100.0) : -1.f);
			}
			return;
		}
		if (Args.Num() > 0 && Args[0].Equals(TEXT("windward"), ESearchCase::IgnoreCase))
		{
			// The knot whose bark 1 m beside it is exposed to today's wind (the gust test: in it safe, beside it not): the
			// lowest of those within 5 % of the most exposed (low trunk knots: a clear way in for the bird, seen from below),
			// at least MinZ up.
			TArray<float> BesideExp;
			float Best = -1.f;
			for (int32 i = 0; i < Knots.Num() && Wind; ++i)
			{
				BesideExp.Add(Knots[i].Center.Z >= MinZ ? ExposureBeside(*Tree, *Wind, Knots[i], 100.0) : -1.f);
				Best = FMath::Max(Best, BesideExp.Last());
			}
			for (int32 i = 0; i < BesideExp.Num(); ++i)
			{
				if (Best > 0.f && BesideExp[i] >= 0.95f * Best) { Index = i; break; } // lowest first
			}
		}
		else if (Args.Num() > 0 && Args[0].IsNumeric())
		{
			Index = FCString::Atoi(*Args[0]);
		}
		else if (Args.Num() > 0 && Args[0].Equals(TEXT("last"), ESearchCase::IgnoreCase))
		{
			Index = GLastKnot;
		}
		else
		{
			Index = Tree->FindNearestKnot(Ant->GetAntMovement()->GetSurfacePosition(), 1.0e9);
		}
		if (!Knots.IsValidIndex(Index))
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.GoKnot: no knot %s (the tree has %d, 0 is the lowest)"), Args.Num() > 0 ? *Args[0] : TEXT(""), Knots.Num());
			return;
		}
		GLastKnot = Index;
		const FTreeKnot& K = Knots[Index];
		const FVector Target = K.Center + K.Side * Beside - K.Along * Below + K.Normal * 30.0;
		// Facing the knot from beside or below it; along the branch when standing in it.
		FVector Facing = K.Center - (K.Center + K.Side * Beside - K.Along * Below);
		Facing = Facing.SizeSquared() > 1.0 ? Facing.GetSafeNormal() : K.Along;
		Ant->GetAntMovement()->TeleportTo(Target, Facing);
		if (PC->GetAntCamera()) PC->GetAntCamera()->SetTarget(Ant, false);
		const FVector AntP = Ant->GetAntMovement()->GetSurfacePosition();
		const FVector AntN = Ant->GetAntMovement()->GetSurfaceNormal();
		const bool bIn = Tree->FindKnotAt(AntP) == Index;
		const int32 Level = Tree->GetSkeleton().Branches.IsValidIndex(K.Branch) ? Tree->GetSkeleton().Branches[K.Branch].Level : -2;
		UE_LOG(LogLeafline, Log, TEXT("Leaf.GoKnot: knot %d of %d on the %s (branch %d) at %s, %.1f m up; the ant is %.0f cm from its centre, %s the hollow, exposure %.2f (1 m beside the knot: %.2f)"),
			Index, Knots.Num(), LevelName(Level), K.Branch, *K.Center.ToCompactString(), K.Center.Z / 100.0, FVector::Dist(AntP, K.Center),
			bIn ? TEXT("inside") : TEXT("outside"), Wind ? Wind->GetExposure(AntP, AntN) : -1.f,
			Wind ? ExposureBeside(*Tree, *Wind, K, 100.0) : -1.f);
	}

	/** Leaf.KnotView <n> [back cm] [out cm] [fov] | off: a fixed camera looking at a knot (screenshots). */
	void KnotViewCmd(UWorld* World, const TArray<FString>& Args)
	{
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		AAntCamera* AntCam = PC ? PC->GetAntCamera() : nullptr;
		ATreeActor* Tree = ATreeActor::Get(World);
		if (!AntCam || !Tree || Args.Num() == 0 || Args[0].Equals(TEXT("off"), ESearchCase::IgnoreCase))
		{
			// Back to the ant.
			if (AntCam && GKnotViewOn) AntCam->EndExternalDrive();
			GKnotViewOn = false;
			return;
		}
		const TArray<FTreeKnot>& Knots = Tree->GetKnots();
		// A number, or "near": the knot nearest the controlled ant (after Leaf.GoKnot).
		const int32 Index = Args[0].IsNumeric() ? FCString::Atoi(*Args[0])
			: (PC->GetAnt() && PC->GetAnt()->GetAntMovement() ? Tree->FindNearestKnot(PC->GetAnt()->GetAntMovement()->GetSurfacePosition(), 1.0e9) : INDEX_NONE);
		if (!Knots.IsValidIndex(Index))
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.KnotView: no knot %d (the tree has %d)"), Index, Knots.Num());
			return;
		}
		const FTreeKnot& K = Knots[Index];
		const double Back = Args.Num() > 1 ? FCString::Atod(*Args[1]) : 100.0;
		const double Out = Args.Num() > 2 ? FCString::Atod(*Args[2]) : 170.0;
		const float Fov = Args.Num() > 3 ? FCString::Atof(*Args[3]) : 60.f;
		// Down the branch by Back and out from the bark by Out, looking at the knot's centre.
		const FVector CamPos = K.Center - K.Along * Back + K.Normal * Out;
		AntCam->BeginExternalDrive();
		AntCam->DriveExternal(FTransform((K.Center - CamPos).Rotation(), CamPos), Fov, K.Center);
		GKnotViewOn = true;
		UE_LOG(LogLeafline, Log, TEXT("Leaf.KnotView: knot %d from %.0f cm (%.0f down the branch, %.0f off the bark), fov %.0f"),
			Index, FVector::Dist(CamPos, K.Center), Back, Out, Fov);
	}

	/** Leaf.KnotSight [behind <n|trunk|any> [below cm]]: F6 tests. No argument: the on-screen test now. behind <n>: the ant on the far side of
	 *  knot n's branch, at its height, facing along the branch. */
	void KnotSightCmd(UWorld* World, const TArray<FString>& Args)
	{
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		AAntPawn* Ant = PC ? PC->GetAnt() : nullptr;
		ATreeActor* Tree = ATreeActor::Get(World);
		const ADayDirector* D = ADayDirector::Get(World);
		if (!Ant || !Ant->GetAntMovement() || !Tree || !D)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.KnotSight: needs a running day with an ant"));
			return;
		}
		const TArray<FTreeKnot>& Knots = Tree->GetKnots();
		if (Args.Num() >= 2 && Args[0].Equals(TEXT("behind"), ESearchCase::IgnoreCase))
		{
			// Straight through the wood from the hollow to where the field turns positive again: the far side's bark.
			const FTreeField& F = Tree->GetField();
			auto FarSide = [&](const FTreeKnot& K)
			{
				bool bInWood = false;
				for (double T = 5.0; T < 3000.0; T += 5.0)
				{
					if (F.Distance(K.Center - K.Normal * T) < 0.0) bInWood = true;
					else if (bInWood) return T;
				}
				return -1.0;
			};
			// A number, or "trunk" / "any": the lowest knot (on the trunk / anywhere) whose far side is within 5 m.
			int32 Index = Args[1].IsNumeric() ? FCString::Atoi(*Args[1]) : INDEX_NONE;
			if (!Args[1].IsNumeric())
			{
				const bool bTrunk = Args[1].Equals(TEXT("trunk"), ESearchCase::IgnoreCase);
				const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
				for (int32 i = 0; i < Knots.Num() && Index == INDEX_NONE; ++i)
				{
					if (bTrunk && !(Br.IsValidIndex(Knots[i].Branch) && Br[Knots[i].Branch].Level == 0)) continue;
					const double T = FarSide(Knots[i]);
					if (T > 0.0 && T + 30.0 <= 500.0) Index = i;
				}
			}
			if (!Knots.IsValidIndex(Index))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.KnotSight behind: no knot %s (the tree has %d)"), *Args[1], Knots.Num());
				return;
			}
			const FTreeKnot& K = Knots[Index];
			const double Exit = FarSide(K);
			if (Exit < 0.0)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.KnotSight behind: no far side found for knot %d"), Index);
				return;
			}
			// Optionally that far down the branch on the far side, facing up it: the knot ahead in the view, the wood between.
			const double Below = Args.Num() > 2 ? FCString::Atod(*Args[2]) : 0.0;
			Ant->GetAntMovement()->TeleportTo(K.Center - K.Normal * (Exit + 30.0) - K.Along * Below, K.Along);
			if (PC->GetAntCamera()) PC->GetAntCamera()->SetTarget(Ant, false);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.KnotSight behind: the ant on the far side of knot %d's branch, %.0f cm through the wood, %.0f cm down the branch, %.1f m from the knot"),
				Index, Exit, Below, FVector::Dist(Ant->GetAntMovement()->GetSurfacePosition(), K.Center) / 100.0);
			return;
		}
		const LeafKnotSight::FResult R = LeafKnotSight::Find(Tree, PC, Ant->GetAntMovement()->GetSurfacePosition(), D->Tuning.KnotSightRange,
			D->Tuning.KnotSightFacing);
		const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(World->GetGameInstance());
		UE_LOG(LogLeafline, Log, TEXT("Leaf.KnotSight: %s; first sight %s; bKnotFirstSight %s"), *LeafKnotSight::Describe(R),
			GI && GI->HasSeenKnotSight() ? TEXT("met in this save") : TEXT("not met yet"), D->Tuning.bKnotFirstSight ? TEXT("on") : TEXT("off"));
	}

	FAutoConsoleCommandWithWorldAndArgs CmdKnots(
		TEXT("Leaf.Knots"),
		TEXT("Leaf.Knots [0|1]: shelter knots on today's tree (hollows in the bark where an ant's exposure is 0: no gust, no bird) on or off (FTreeParams::bKnots); placed again at once, the tree and the day unchanged; no argument toggles."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { KnotsCmd(World, Args); }));

	FAutoConsoleCommandWithWorldAndArgs CmdKnotDents(
		TEXT("Leaf.KnotDents"),
		TEXT("Leaf.KnotDents [0|1] [depth cm] [rim cm]: step 2, a real dent in the walking field at each knot (FTreeParams::bKnotDents, on by default) on or off, optionally its depth (8) and rim height (2.5); shown by M_TreeBark5 (without it the dents stay off, unless 'force' is given: tests only, the mesh then hides an ant in a dent); no argument toggles."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { KnotDentsCmd(World, Args); }));

	FAutoConsoleCommandWithWorldAndArgs CmdGoKnot(
		TEXT("Leaf.GoKnot"),
		TEXT("Leaf.GoKnot [n|windward|last|list|where] [beside cm] [below cm] [min m]: put the ant in knot n (0 the lowest; none: the nearest; windward: the lowest of the knots most exposed 1 m beside them, at least min m up; last: the knot of the previous Leaf.GoKnot; where: log the nearest knot and the exposure without moving), or that far beside it across the branch and below it along the branch; logs the exposure there and 1 m beside; list logs every knot."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { GoKnotCmd(World, Args); }));

	FAutoConsoleCommandWithWorldAndArgs CmdKnotView(
		TEXT("Leaf.KnotView"),
		TEXT("Leaf.KnotView <n|near> [back cm] [out cm] [fov] | off: a fixed camera looking at knot n (near: the one nearest the ant) from back cm down its branch and out cm off the bark (default 100 and 170: about 2 m), for screenshots; off returns to the ant."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { KnotViewCmd(World, Args); }));

	FAutoConsoleCommandWithWorldAndArgs CmdKnotSight(
		TEXT("Leaf.KnotSight"),
		TEXT("Leaf.KnotSight [behind <n|trunk|any>]: F6 tests. No argument: log the on-screen test (FDayTuning::bKnotFirstSight) for the controlled ant and camera now, and whether the save has met a knot. behind <n> [below cm]: put the ant on the far side of knot n's branch at its height (or that far down the branch), facing up the branch (the knot hidden by the wood); trunk / any: the lowest knot on the trunk / anywhere whose far side is within 5 m."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { KnotSightCmd(World, Args); }));
}

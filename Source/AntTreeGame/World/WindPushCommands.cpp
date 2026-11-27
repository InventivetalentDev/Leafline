// Console commands for P3: wind you can feel without a piece, and the screen-edge warnings (UI/EdgeVignette.*).
#include "AntTreeGame.h"
#include "World/WindSystem.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Ant/AntCamera.h"
#include "Tree/TreeActor.h"
#include "Game/LeaflinePlayerController.h"
#include "World/DayDirector.h"
#include "UI/EdgeVignette.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "HAL/IConsoleManager.h"

namespace
{
	FAutoConsoleCommandWithWorldAndArgs CmdVignette(
		TEXT("Leaf.Vignette"),
		TEXT("Leaf.Vignette [0|1]: the screen-edge warnings (a streaked darkening on the side the wind comes from during a gust, a wing shadow at the top when the bird dives at your ant) on or off; no argument toggles. Same as Leaf.Tune wind bVignette."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AWindSystem* Wind = AWindSystem::Get(World);
			if (!Wind) return;
			Wind->Tuning.bVignette = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !Wind->Tuning.bVignette;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.Vignette %d"), Wind->Tuning.bVignette ? 1 : 0);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdWindSpot(
		TEXT("Leaf.WindSpot"),
		TEXT("Leaf.WindSpot <deg> [height cm]: put your ant on the trunk this many degrees round from its windward side (0 windward, 90 the flank, 180 lee), at a height above the trunk's base (default 1500), and log the exposure (wind push tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
			AAntPawn* Ant = PC ? PC->GetAnt() : nullptr;
			ATreeActor* Tree = ATreeActor::Get(World);
			const AWindSystem* Wind = AWindSystem::Get(World);
			if (!Ant || !Tree || !Wind || Args.Num() < 1) return;
			const float Deg = FCString::Atof(*Args[0]);
			const float Height = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1500.f;
			const FVector Axis = Tree->GetSkeleton().TrunkBase + FVector(0.0, 0.0, Height);
			const FVector Side = FRotator(0.f, Deg, 0.f).RotateVector(-Wind->GetDirection());
			// From just outside the trunk, so the trunk (not a limb or the ground) is nearest.
			UAntMovementComponent* M = Ant->GetAntMovement();
			M->TeleportTo(Axis + Side * 1100.0, FVector::UpVector);
			if (PC->GetAntCamera()) PC->GetAntCamera()->SetTarget(Ant, false);
			int32 Branch = INDEX_NONE;
			Tree->GetField().Distance(M->GetSurfacePosition(), &Branch);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.WindSpot %.0f deg at %.0f cm: exposure %.2f, branch %d"), Deg, Height,
				Wind->GetExposure(M->GetSurfacePosition(), M->GetSurfaceNormal()), Branch);
		}));

	/** Leaf.WindTwig: a thin, level twig across the wind, open to it; the ant on its flank, the camera along it. */
	void WindTwig(UWorld* World, const TArray<FString>& Args)
	{
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		AAntPawn* Ant = PC ? PC->GetAnt() : nullptr;
		ATreeActor* Tree = ATreeActor::Get(World);
		const AWindSystem* Wind = AWindSystem::Get(World);
		if (!Ant || !Tree || !Wind || !Ant->GetAntMovement()) return;
		const float Radius = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 4.f;
		const float SideDeg = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 60.f;
		const float Pitch = Args.Num() > 2 ? FCString::Atof(*Args[2]) : -15.f;
		const FVector WindDir = Wind->GetDirection().GetSafeNormal();
		const TArray<FTreeBranch>& Branches = Tree->GetSkeleton().Branches;
		struct FCand { int32 B; int32 I; float Score; };
		TArray<FCand> Cands;
		for (int32 b = 0; b < Branches.Num(); ++b)
		{
			const FTreeBranch& Br = Branches[b];
			const int32 N = Br.Samples.Num();
			if (Br.Level < 1 || N < 8) continue;
			for (int32 i = N / 4; i <= (3 * N) / 4; i += 2)
			{
				const float R = Br.SampleRadius[i];
				if (FMath::Abs(R - Radius) > FMath::Max(1.5f, 0.3f * Radius)) continue;
				const FVector Axis = (Br.Samples[i + 1] - Br.Samples[i - 1]).GetSafeNormal();
				// Level (the wind runs round it, not along) and square across the wind.
				const float Score = FMath::Abs(R - Radius) / FMath::Max(Radius, 1.f) + 3.f * FMath::Abs((float)FVector::DotProduct(Axis, WindDir))
					+ 2.f * FMath::Abs((float)Axis.Z);
				if (Score < 1.2f) Cands.Add({ b, i, Score });
			}
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Score < B.Score; });
		UAntMovementComponent* M = Ant->GetAntMovement();
		for (int32 c = 0; c < FMath::Min(Cands.Num(), 200); ++c)
		{
			const FTreeBranch& Br = Branches[Cands[c].B];
			const int32 i = Cands[c].I;
			const FVector Axis = (Br.Samples[i + 1] - Br.Samples[i - 1]).GetSafeNormal();
			// The point SideDeg round from the twig's windward line, toward its top.
			const FVector Windward = (-WindDir - Axis * FVector::DotProduct(-WindDir, Axis)).GetSafeNormal();
			FVector Top = FVector::UpVector - Axis * Axis.Z;
			Top = (Top - Windward * FVector::DotProduct(Top, Windward)).GetSafeNormal();
			if (Windward.IsNearlyZero() || Top.IsNearlyZero()) continue;
			const float A = FMath::DegreesToRadians(SideDeg);
			const FVector N = Windward * FMath::Cos(A) + Top * FMath::Sin(A);
			const FVector P = Br.Samples[i] + N * Br.SampleRadius[i];
			// Open to the wind on that face (no limb upwind) and on the face of this twig, not a neighbour's.
			if (Wind->GetExposure(P, N) < 0.6f * (FMath::Cos(A) * 0.5f + 0.5f)) continue;
			int32 Nearest = INDEX_NONE;
			Tree->GetField().Distance(P + N * 2.0, &Nearest);
			if (Nearest != Cands[c].B) continue;
			M->TeleportTo(P + N * 3.0, Axis);
			int32 Branch = INDEX_NONE;
			Tree->GetField().Distance(M->GetSurfacePosition(), &Branch);
			if (PC->GetAntCamera())
			{
				PC->GetAntCamera()->SetTarget(Ant, false);
				// Behind the ant, looking along the twig toward its tip: screen right and left run round the twig.
				PC->GetAntCamera()->DebugAimDirection(Axis, Pitch);
			}
			UE_LOG(LogLeafline, Log, TEXT("Leaf.WindTwig: branch %d (level %d, sample %d of %d), radius %.1f cm, axis %.0f deg off square across the wind and %.0f deg off level, %.0f deg round from windward, exposure %.2f, on branch %d"),
				Cands[c].B, Br.Level, i, Br.Samples.Num(), Br.SampleRadius[i],
				FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FMath::Abs((float)FVector::DotProduct(Axis, WindDir)), 0.f, 1.f))),
				FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FMath::Abs((float)Axis.Z), 0.f, 1.f))), SideDeg,
				Wind->GetExposure(M->GetSurfacePosition(), M->GetSurfaceNormal()), Branch);
			return;
		}
		UE_LOG(LogLeafline, Warning, TEXT("Leaf.WindTwig: no open, level twig of about %.1f cm across the wind (%d near it)"), Radius, Cands.Num());
	}

	FAutoConsoleCommandWithWorldAndArgs CmdWindTwig(
		TEXT("Leaf.WindTwig"),
		TEXT("Leaf.WindTwig [radius cm] [deg] [pitch]: put your ant on a level twig of about that radius (default 4) across the wind and open to it, this many degrees round from its windward line toward its top (default 60), the camera behind it along the twig, so screen left and right run round the twig (wind push tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { WindTwig(World, Args); }));

	/** Leaf.PushWatch: one worker's movement every 0.1 s. */
	struct FPushWatch
	{
		TWeakObjectPtr<AAntPawn> Ant;
		FVector StartPos = FVector::ZeroVector;
		FVector LastPos = FVector::ZeroVector;
		int32 Left = 0;
		int32 Label = -1;
		FTimerHandle Timer;
	};
	FPushWatch GPushWatch;

	void PushWatchTick(TWeakObjectPtr<UWorld> WeakWorld)
	{
		UWorld* World = WeakWorld.Get();
		AAntPawn* Ant = GPushWatch.Ant.Get();
		const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
		if (!World || !M || --GPushWatch.Left < 0)
		{
			if (World) World->GetTimerManager().ClearTimer(GPushWatch.Timer);
			return;
		}
		const FVector P = M->GetSurfacePosition();
		UE_LOG(LogLeafline, Log, TEXT("PushWatch worker %d: moved %.2f cm in the last 0.1 s, %.2f cm since the watch began; drift %.1f cm/s, %s, %s"),
			GPushWatch.Label, FVector::Dist(P, GPushWatch.LastPos), FVector::Dist(P, GPushWatch.StartPos), M->GetWindPush().Size(),
			*UEnum::GetValueAsString(M->GetState()), Ant->IsPlayerControlled() ? TEXT("controlled") : TEXT("left to itself"));
		GPushWatch.LastPos = P;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdPushWatch(
		TEXT("Leaf.PushWatch"),
		TEXT("Leaf.PushWatch <worker|-1> [seconds]: log how far that worker (-1: the controlled ant) moves and its wind drift every 0.1 s for a while (default 2 s), e.g. across a worker switch (wind push tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 1) return;
			const int32 Index = FCString::Atoi(*Args[0]);
			AAntPawn* Ant = nullptr;
			if (Index < 0)
			{
				const ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(World->GetFirstPlayerController());
				Ant = PC ? PC->GetAnt() : nullptr;
			}
			else if (const ADayDirector* D = ADayDirector::Get(World))
			{
				Ant = D->GetWorkerPawn(Index);
			}
			if (!Ant || !Ant->GetAntMovement())
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.PushWatch: no worker %d"), Index);
				return;
			}
			World->GetTimerManager().ClearTimer(GPushWatch.Timer);
			GPushWatch.Ant = Ant;
			GPushWatch.Label = Index < 0 ? Ant->GetWorkerIndex() : Index;
			GPushWatch.StartPos = GPushWatch.LastPos = Ant->GetAntMovement()->GetSurfacePosition();
			const float Seconds = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 2.f;
			GPushWatch.Left = FMath::Max(FMath::RoundToInt(Seconds * 10.f), 1);
			TWeakObjectPtr<UWorld> WeakWorld(World);
			World->GetTimerManager().SetTimer(GPushWatch.Timer, FTimerDelegate::CreateLambda([WeakWorld]() { PushWatchTick(WeakWorld); }), 0.1f, true);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PushWatch worker %d for %.1f s: drift now %.1f cm/s"), GPushWatch.Label, Seconds, Ant->GetAntMovement()->GetWindPush().Size());
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdVignetteStat(
		TEXT("Leaf.VignetteStat"),
		TEXT("Leaf.VignetteStat [seconds]: log the screen-edge warnings' game-thread cost (average and worst frame) and triangles over the next seconds (default 10)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			const float Seconds = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 10.f;
			LeafVignette::StartStat(Seconds);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.VignetteStat %.1f"), Seconds);
		}));
}

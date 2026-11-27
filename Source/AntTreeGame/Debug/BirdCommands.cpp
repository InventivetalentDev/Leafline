// Console commands for the bird (World/BirdSystem.*, docs/briefs/bird.md). Leaf.Tune bird is in LeafDebugCommands.cpp.
#include "AntTreeGame.h"
#include "World/BirdSystem.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Ant/AntCamera.h"
#include "World/WindSystem.h"
#include "Game/LeaflinePlayerController.h"
#include "World/DayDirector.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
	ABirdSystem* BirdOf(UWorld* World)
	{
		ABirdSystem* B = World ? ABirdSystem::Get(World) : nullptr;
		if (!B) UE_LOG(LogLeafline, Warning, TEXT("Bird commands need a running game"));
		return B;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdBird(
		TEXT("Leaf.Bird"),
		TEXT("Leaf.Bird 0|1: the bird (off: no bird, no schedule, no HUD line, no hint, no drop action). No argument toggles."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ABirdSystem* B = BirdOf(World)) B->SetBirdOn(Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !B->IsBirdOn());
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdBait(
		TEXT("Leaf.Bait"),
		TEXT("Leaf.Bait 0|1: dropped pieces as bait (the drop action and the bird preferring a piece on exposed bark). No argument toggles."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ABirdSystem* B = BirdOf(World)) B->SetBaitOn(Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !B->Tuning.bBait);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdBirdNow(
		TEXT("Leaf.BirdNow"),
		TEXT("Leaf.BirdNow: the bird picks its target and dives now (during a shift; ignores the schedule; counts as one of the day's swoops but works when they are used up)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ABirdSystem* B = BirdOf(World)) B->DiveNow();
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdBirdInfo(
		TEXT("Leaf.BirdInfo"),
		TEXT("Leaf.BirdInfo [aim]: log the bird's state, today's swoops and their outcomes; aim also turns the camera toward the bird (screenshots; use with Leaf.Tune cam SurfaceFollow 0)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = BirdOf(World);
			if (!B) return;
			B->LogInfo();
			ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
			if (Args.Num() > 0 && Args[0].Equals(TEXT("aim"), ESearchCase::IgnoreCase) && PC && PC->GetAntCamera() && PC->GetAnt())
			{
				const FVector D = B->GetVisiblePosition() - PC->GetAnt()->GetActorLocation();
				PC->GetAntCamera()->DebugAimDirection(D.GetSafeNormal2D(), FMath::RadiansToDegrees(FMath::Atan2(D.Z, D.Size2D())));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdBirdArea(
		TEXT("Leaf.BirdArea"),
		TEXT("Leaf.BirdArea: log where the bird hunts (bHuntOldLines): the watched boughs, the focus group, and every laden ant in or out of the area."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ABirdSystem* B = BirdOf(World)) B->LogHunt();
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdBirdPick(
		TEXT("Leaf.BirdPick"),
		TEXT("Leaf.BirdPick: log every laden ant the bird could pick now (exposure, the player's own or not, rank, way in) and the target it would choose; no dive."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ABirdSystem* B = BirdOf(World)) B->LogTargetChoice();
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdBirdCover(
		TEXT("Leaf.BirdCover"),
		TEXT("Leaf.BirdCover survey [n] [seed]: sample bark on the trunk, limbs and boughs and log which the bird can pick, by facing and wind side. ")
		TEXT("Leaf.BirdCover try <under|flank|top|lee|windward|overhead> [index] [seed]: put the controlled ant on such a spot with a piece and call Leaf.BirdNow."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = BirdOf(World);
			if (!B) return;
			const FString Mode = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("survey"));
			if (Mode == TEXT("survey"))
			{
				B->LogCoverSurvey(Args.Num() > 1 ? FMath::Max(FCString::Atoi(*Args[1]), 1) : 3000, Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1);
				return;
			}
			ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
			AAntPawn* Ant = PC ? PC->GetAnt() : nullptr;
			if (Mode != TEXT("try") || Args.Num() < 2 || !Ant)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.BirdCover survey [n] [seed] | try <under|flank|top|lee|windward|overhead> [index] [seed] (try needs a controlled ant)"));
				return;
			}
			FVector Pos, Normal, Along;
			if (!B->FindCoverSpot(Args[1], Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 0, Args.Num() > 3 ? FCString::Atoi(*Args[3]) : 1, Pos, Normal, Along))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.BirdCover try %s: no such spot found"), *Args[1]);
				return;
			}
			Ant->GetAntMovement()->TeleportTo(Pos + Normal * 5.f, Along);
			Ant->GiveFragment(0.6f);
			const UAntMovementComponent* M = Ant->GetAntMovement();
			const AWindSystem* Wind = AWindSystem::Get(World);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.BirdCover try: the ant stands at %s, normal %s, exposure %.2f, with a piece; Leaf.BirdNow"),
				*M->GetSurfacePosition().ToCompactString(), *M->GetSurfaceNormal().ToCompactString(),
				Wind ? Wind->GetExposure(M->GetSurfacePosition(), M->GetSurfaceNormal()) : -1.f);
			B->DiveNow();
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdDrop(
		TEXT("Leaf.Drop"),
		TEXT("Leaf.Drop: the controlled ant drops its piece as bait, as if the drop button were pressed (only while the bird is about)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ABirdSystem* B = BirdOf(World);
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
			// As the drop button: a scout walking home that the player only watches is taken over by it first.
			if (ADayDirector* D = ADayDirector::Get(World)) D->UpdateWatchedInput(Ant, FVector2D::ZeroVector, false, true, false);
			if (B && !B->DropPiece(Ant))
			{
				UE_LOG(LogLeafline, Log, TEXT("Leaf.Drop: not now (needs bait on, the bird circling or diving, and the controlled ant carrying a piece)"));
			}
		}));
}

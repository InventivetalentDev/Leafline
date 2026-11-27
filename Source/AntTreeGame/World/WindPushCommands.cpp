// Console commands for P3: wind you can feel without a piece, and the screen-edge warnings (UI/EdgeVignette.*).
#include "AntTreeGame.h"
#include "World/WindSystem.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Ant/AntCamera.h"
#include "Tree/TreeActor.h"
#include "Game/LeaflinePlayerController.h"
#include "Engine/World.h"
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
}

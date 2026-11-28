// Console commands for the puffball (Game Off N2; World/BirdPuffballs.cpp, docs/briefs/gameoff-new-features.md).
// Leaf.Tune bird bPuffball (the switch) is in LeafDebugCommands.cpp with the rest of the bird's tuning.
#include "AntTreeGame.h"
#include "World/BirdSystem.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Ant/AntCamera.h"
#include "Game/LeaflineGameInstance.h"
#include "Game/LeaflinePlayerController.h"
#include "Game/Upgrades.h"
#include "Tree/TreeActor.h"
#include "World/DayDirector.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
	ABirdSystem* PuffBird(UWorld* World)
	{
		ABirdSystem* B = World ? ABirdSystem::Get(World) : nullptr;
		if (!B) UE_LOG(LogLeafline, Warning, TEXT("Puffball commands need a running game"));
		return B;
	}

	/** Turns the follow camera toward a point (after its next tick has caught up with a teleport). */
	void AimCameraAt(UWorld* World, const FVector& Target, float Delay)
	{
		TWeakObjectPtr<ALeaflinePlayerController> WeakPC(World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakPC, Target](float)
		{
			if (ALeaflinePlayerController* C = WeakPC.Get())
			{
				if (AAntCamera* Cam = C->GetAntCamera())
				{
					const FVector D = Target - Cam->GetActorLocation();
					const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(D.Z, FMath::Max(D.Size2D(), 1.0)));
					Cam->DebugAimDirection(D.GetSafeNormal(), Pitch);
					UE_LOG(LogLeafline, Log, TEXT("Puffball view: camera at %s, %.1f m from the puffball, pitch %.0f"),
						*Cam->GetActorLocation().ToCompactString(), D.Size() / 100.0, Pitch);
				}
			}
			return false;
		}), Delay);
	}

	FAutoConsoleCommandWithWorldAndArgs CmdPuffballs(
		TEXT("Leaf.Puffballs"),
		TEXT("Leaf.Puffballs [0|1|grow|force]: no argument lists today's puffballs; 0 or 1 sets the colony's Puffballs level (no cost, saved with the next save; puffballs grow from the next bird day); grow grows today's set again by the day's rule; force grows a set even without the level or a bird day."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = PuffBird(World);
			if (!B) return;
			if (Args.Num() == 0)
			{
				B->LogPuffballs();
			}
			else if (Args[0] == TEXT("grow") || Args[0] == TEXT("force"))
			{
				B->DebugGrowPuffballs(Args[0] == TEXT("force"));
			}
			else if (ULeaflineGameInstance* GI = World->GetGameInstance<ULeaflineGameInstance>())
			{
				GI->DebugSetUpgradeLevel(static_cast<int32>(ELeaflineUpgrade::Puffballs), FCString::Atoi(*Args[0]));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPuffballGo(
		TEXT("Leaf.PuffballGo"),
		TEXT("Leaf.PuffballGo <n|last> [cm|under]: put the controlled ant on puffball n's bough (under: on the bark straight below it, through the bough) (last: the newest, e.g. Leaf.PuffballOnLine's), cm before it (default 40, outside its burst radius), facing it, with the follow camera behind it looking along the bough (forward input, Leaf.AutoMove 1, walks into it)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = PuffBird(World);
			ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
			AAntPawn* Ant = PC ? PC->GetAnt() : nullptr;
			const int32 Index = Args.Num() > 0 ? (Args[0] == TEXT("last") && B ? B->NumPuffballs() - 1 : FCString::Atoi(*Args[0])) : 0;
			const bool bUnder = Args.Num() > 1 && Args[1] == TEXT("under");
			const float Before = Args.Num() > 1 && !bUnder ? FCString::Atof(*Args[1]) : 40.f;
			FVector Pos, N, Along;
			float Dia = 0.f;
			bool bBurst = false;
			if (!B || !Ant || !Ant->GetAntMovement() || !B->GetPuffball(Index, Pos, N, Along, Dia, bBurst))
			{
				UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballGo: no controlled ant or no puffball %d"), Index);
				return;
			}
			// Along the bough toward the trunk side first (the way an ant comes up it), facing the puffball. under: on the bark
			// straight below it, through the bough (the cut button must not reach through wood).
			FVector At = Pos - Along * Before + N * 2.0;
			if (bUnder)
			{
				const ATreeActor* Tree = ATreeActor::Get(World);
				double T = 5.0;
				while (Tree && T < 400.0 && Tree->GetField().Distance(Pos - N * T) < 0.0) T += 2.0;
				At = Pos - N * (T + 2.0);
			}
			Ant->GetAntMovement()->TeleportTo(At, Along);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballGo: worker %d put %s puffball %d (%.0f cm, %s) at %s"), Ant->GetWorkerIndex(),
				bUnder ? TEXT("under the bough below") : *FString::Printf(TEXT("%.0f cm before"), Before), Index, Dia, bBurst ? TEXT("burst") : TEXT("whole"), *At.ToCompactString());
			// The follow camera behind the ant, looking along the bough a little down: the puffball ahead, and forward input
			// (Leaf.AutoMove 1) walks into it.
			TWeakObjectPtr<ALeaflinePlayerController> WeakPC(PC);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakPC, Along](float)
			{
				if (ALeaflinePlayerController* C = WeakPC.Get())
				{
					if (AAntCamera* Cam = C->GetAntCamera()) Cam->DebugAimDirection(Along, -20.f);
				}
				return false;
			}), 0.4f);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPuffballLook(
		TEXT("Leaf.PuffballLook"),
		TEXT("Leaf.PuffballLook <n|last|off> [nest|near [cm]]: turn the follow camera toward puffball n; nest: hold the camera 1.5 m over the nest looking at it; near: hold it cm (default 200) off the puffball, above and behind it along its bough, looking at it (shots, held like Leaf.KnotView; the ant goes on as before); off: back to the follow camera."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = PuffBird(World);
			ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
			AAntCamera* Cam = PC ? PC->GetAntCamera() : nullptr;
			if (Args.Num() > 0 && Args[0] == TEXT("off"))
			{
				if (Cam) Cam->EndExternalDrive();
				UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballLook off: the follow camera again"));
				return;
			}
			FVector Pos, N, Along;
			float Dia = 0.f;
			bool bBurst = false;
			const int32 Index = Args.Num() > 0 ? (Args[0] == TEXT("last") && B ? B->NumPuffballs() - 1 : FCString::Atoi(*Args[0])) : 0;
			if (!B || !B->GetPuffball(Index, Pos, N, Along, Dia, bBurst))
			{
				UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballLook: no puffball %d"), Index);
				return;
			}
			const FVector Target = Pos + N * Dia * 0.5f;
			const FString Mode = Args.Num() > 1 ? Args[1] : FString();
			if (Cam && (Mode == TEXT("nest") || Mode == TEXT("near")))
			{
				FVector Loc;
				if (Mode == TEXT("nest"))
				{
					const ATreeActor* Tree = ATreeActor::Get(World);
					Loc = (Tree ? Tree->GetNestTransform(0).GetLocation() : FVector::ZeroVector) + FVector(0.0, 0.0, 150.0);
				}
				else
				{
					const float Dist = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 200.f;
					const FVector Side = FVector::CrossProduct(N, Along);
					Loc = Target + (N * 0.55f - Along * 0.8f + Side * 0.25f).GetSafeNormal() * Dist;
				}
				// Held like Leaf.KnotView (the director turns the overview off outside the harvest every frame).
				Cam->BeginExternalDrive();
				Cam->DriveExternal(FTransform((Target - Loc).Rotation(), Loc), Cam->GetFieldOfView(), Target);
				UE_LOG(LogLeafline, Log, TEXT("Leaf.PuffballLook %d %s: camera held at %s, %.1f m from the puffball (%.0f cm, %s)"), Index, *Mode,
					*Loc.ToCompactString(), FVector::Dist(Loc, Target) / 100.0, Dia, bBurst ? TEXT("burst") : TEXT("whole"));
				return;
			}
			AimCameraAt(World, Target, 0.05f);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPuffballBurst(
		TEXT("Leaf.PuffballBurst"),
		TEXT("Leaf.PuffballBurst [n]: burst puffball n (default 0) at the next fixed step as if the controlled ant had, whatever the bird is doing (state tests; during a shift)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ABirdSystem* B = PuffBird(World)) B->DebugBurst(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdNestSelect(
		TEXT("Leaf.NestSelect"),
		TEXT("Leaf.NestSelect <row>: at the nest, select an upgrade row (0..6, 7 the start-day row) as the menu keys would (tests: a row hidden while selected is not bought)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ADayDirector* D = World ? ADayDirector::Get(World) : nullptr;
			if (!D || D->GetPhase() != EDayPhase::Nest || Args.Num() < 1)
			{
				UE_LOG(LogLeafline, Log, TEXT("Leaf.NestSelect: only at the nest, with a row number"));
				return;
			}
			D->SetNestSelection(FCString::Atoi(*Args[0]));
			UE_LOG(LogLeafline, Log, TEXT("Leaf.NestSelect: row %d selected"), D->GetNestSelection());
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPuffballOnLine(
		TEXT("Leaf.PuffballOnLine"),
		TEXT("Leaf.PuffballOnLine <line> [metres]: one more puffball right on that line's route, metres from the nest (default 6), so its recruits pass it (they walk round it and never burst it)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ABirdSystem* B = PuffBird(World)) B->DebugPlaceOnLine(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 1, Args.Num() > 1 ? FCString::Atof(*Args[1]) : 6.f);
		}));
}

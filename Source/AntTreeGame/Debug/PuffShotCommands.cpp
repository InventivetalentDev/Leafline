// Console commands for the puff shot (Game Off N2b; World/BirdPuffShot.cpp). Leaf.Tune bird bPuffShot is the switch.
#include "AntTreeGame.h"
#include "World/BirdSystem.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Ant/AntCamera.h"
#include "Debug/LeafDebug.h"
#include "Game/LeaflinePlayerController.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
	ABirdSystem* ShotBird(UWorld* World)
	{
		ABirdSystem* B = World ? ABirdSystem::Get(World) : nullptr;
		if (!B) UE_LOG(LogLeafline, Warning, TEXT("Puff shot commands need a running game"));
		return B;
	}

	AAntPawn* MyAnt(UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	}

	/** Turns the follow camera so that the aim (camera forward tilted up by PuffAimLift) leaves along Dir. */
	void AimCameraFor(UWorld* World, const ABirdSystem* B, const FVector& Dir)
	{
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		AAntCamera* Cam = PC ? PC->GetAntCamera() : nullptr;
		if (!Cam) return;
		const float Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Dir.Z, -1.f, 1.f))) - B->Tuning.PuffAimLift;
		Cam->DebugAimDirection(Dir.GetSafeNormal2D(), Pitch);
	}

	FAutoConsoleCommandWithWorldAndArgs CmdPodPick(
		TEXT("Leaf.PodPick"),
		TEXT("Leaf.PodPick: the cut button's pick for the controlled ant (a whole puffball in reach, no piece; Leaf.PuffballGo n 40 first). Taken at the next fixed step."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = ShotBird(World);
			if (!B) return;
			AAntPawn* A = MyAnt(World);
			const bool bOk = B->RequestPick(A);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodPick: %s (puffball in reach %d, puff shot on %d)"), bOk ? TEXT("requested") : TEXT("nothing to pick"),
				B->GetPuffballInReach(A), B->IsPuffShotOn() ? 1 : 0);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPodDrop(
		TEXT("Leaf.PodDrop"),
		TEXT("Leaf.PodDrop: the drop button with a pod: the controlled ant puts it down where it stands (next fixed step)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = ShotBird(World);
			if (!B) return;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodDrop: %s"), B->RequestDropPod(MyAnt(World)) ? TEXT("requested") : TEXT("no pod in hand"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPodFire(
		TEXT("Leaf.PodFire"),
		TEXT("Leaf.PodFire <bird|birdnow|cam|near|miss|at X Y Z|dir Yaw Pitch> [aimcam]: fire the controlled ant's pod (next fixed step). bird: the low arc that meets the bird where it will be (lead); birdnow: at where it is drawn now; cam: along the camera as the button does; near: at the bark 1.5 m ahead of the ant; miss: 8 m wide of the bird; at: a world point (cm); dir: world yaw and pitch (degrees). aimcam also turns the camera so its aim matches."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = ShotBird(World);
			AAntPawn* A = MyAnt(World);
			if (!B || !A || !A->GetAntMovement()) return;
			const FString Mode = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("bird"));
			FVector Dir = FVector::ZeroVector;
			bool bOk = false;
			const FVector From = B->PodLaunchPos(A);
			if (Mode == TEXT("bird") || Mode == TEXT("birdnow"))
			{
				bOk = B->SolveShotAtBird(A, Mode == TEXT("bird"), Dir);
			}
			else if (Mode == TEXT("miss"))
			{
				FVector BirdAt;
				if (B->GetBirdBody(BirdAt))
				{
					const FVector Side = FVector::CrossProduct(BirdAt - From, FVector::UpVector).GetSafeNormal();
					bOk = B->SolveShotAt(From, BirdAt + Side * 800.f, Dir);
				}
			}
			else if (Mode == TEXT("cam"))
			{
				const APlayerController* PC = World->GetFirstPlayerController();
				if (PC && PC->PlayerCameraManager)
				{
					Dir = B->AimDirFor(PC->PlayerCameraManager->GetCameraRotation().Vector());
					bOk = true;
				}
			}
			else if (Mode == TEXT("near"))
			{
				const FVector Ahead = A->GetAntMovement()->GetSurfacePosition() + A->GetActorForwardVector() * 150.f;
				bOk = B->SolveShotAt(From, Ahead, Dir);
			}
			else if (Mode == TEXT("at") && Args.Num() >= 4)
			{
				bOk = B->SolveShotAt(From, FVector(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), FCString::Atof(*Args[3])), Dir);
			}
			else if (Mode == TEXT("dir") && Args.Num() >= 3)
			{
				Dir = FRotator(FCString::Atof(*Args[2]), FCString::Atof(*Args[1]), 0.f).Vector();
				bOk = true;
			}
			if (!bOk)
			{
				UE_LOG(LogLeafline, Log, TEXT("Leaf.PodFire %s: no arc reaches it (or no bird out)"), *Mode);
				return;
			}
			if (Args.Contains(TEXT("aimcam"))) AimCameraFor(World, B, Dir);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodFire %s: %s"), *Mode, B->RequestFire(A, Dir) ? TEXT("requested") : TEXT("no pod in hand"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPodAim(
		TEXT("Leaf.PodAim"),
		TEXT("Leaf.PodAim <seconds> [bird|birdnow]: hold the cut button for seconds (Leaf.Hold cut) with a pod in hand: the aim shows (arc, ring, time slowed, camera eased out) and the release fires along the camera, as a player does. bird: first turn the camera so the aim meets the bird (lead)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = ShotBird(World);
			AAntPawn* A = MyAnt(World);
			if (!B || !A) return;
			const float Seconds = Args.Num() > 0 ? FMath::Max(FCString::Atof(*Args[0]), 0.1f) : 2.f;
			if (Args.Num() > 1)
			{
				FVector Dir;
				if (B->SolveShotAtBird(A, Args[1].ToLower() == TEXT("bird"), Dir)) AimCameraFor(World, B, Dir);
				else UE_LOG(LogLeafline, Log, TEXT("Leaf.PodAim: no arc reaches the bird; aiming where the camera looks"));
			}
			LeafDebug::HoldCut = Seconds;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodAim: holding the cut button %.1f s (holds a pod %d)"), Seconds, B->HasPod(A) ? 1 : 0);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPodInfo(
		TEXT("Leaf.PodInfo"),
		TEXT("Leaf.PodInfo: the puff shot's state (the pod, who holds it, shots today, scares, the bird)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ABirdSystem* B = ShotBird(World)) B->LogPod();
		}));
}

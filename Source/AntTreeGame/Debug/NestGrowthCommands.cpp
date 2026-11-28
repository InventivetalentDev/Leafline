// Leaf.NestGrowth: the colony grows (Game Off L6, FNestGrowthTuning; Colony/NestGrowth.cpp). Leaf.Tune nest is in
// LeafDebugCommands.cpp with the other tuning structs.
#include "AntTreeGame.h"
#include "Ant/AntCamera.h"
#include "Colony/NestActor.h"
#include "Game/LeaflinePlayerController.h"
#include "Tree/TreeActor.h"
#include "World/DayDirector.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
	FAutoConsoleCommandWithWorldAndArgs CmdNestGrowth(
		TEXT("Leaf.NestGrowth"),
		TEXT("Leaf.NestGrowth [0|1 | refresh | check | look [approach|above|trunk|arrive] [cm] | look off]: the colony grows (L6). 0|1 the switch (Leaf.Tune nest bGrow), applied at once; refresh: rebuild for the colony's progress now, in any phase; check: log what is added and its clearances; look: hold the camera on the nest (approach: from the trunk side, cm out (default 350) and 70 cm up, as an ant walking home sees it; above: high over the trunk side, the whole nest; trunk: from the bark cm up (default 500) looking down at the nest; arrive: the ant cm out (default 220) toward the trunk facing the nest, on the follow camera); look off: the follow camera again. No argument logs the state."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ADayDirector* D = World ? ADayDirector::Get(World) : nullptr;
			ANestActor* Nest = D ? D->GetNest() : nullptr;
			if (!Nest)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.NestGrowth needs a running game"));
				return;
			}
			const FString A0 = Args.Num() > 0 ? Args[0].ToLower() : FString();
			if (A0 == TEXT("0") || A0 == TEXT("1"))
			{
				Nest->Tuning.bGrow = A0 == TEXT("1");
				Nest->RefreshGrowth();
				UE_LOG(LogLeafline, Log, TEXT("Leaf.NestGrowth %s"), Nest->Tuning.bGrow ? TEXT("on") : TEXT("off"));
				return;
			}
			if (A0 == TEXT("refresh"))
			{
				Nest->RefreshGrowth();
				return;
			}
			if (A0 == TEXT("look"))
			{
				ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(World->GetFirstPlayerController());
				AAntCamera* Cam = PC ? PC->GetAntCamera() : nullptr;
				if (!Cam) return;
				const FString Mode = Args.Num() > 1 ? Args[1].ToLower() : FString(TEXT("approach"));
				if (Mode == TEXT("off"))
				{
					Cam->EndExternalDrive();
					UE_LOG(LogLeafline, Log, TEXT("Leaf.NestGrowth look off: the follow camera again"));
					return;
				}
				const FTransform Xf = Nest->GetActorTransform();
				if (Mode == TEXT("arrive"))
				{
					// The follow camera behind an ant arriving from the trunk: the ant cm out (default 220) toward the trunk,
					// facing the nest, through Leaf.Goto (surface, heading, pitch).
					Cam->EndExternalDrive();
					const float Out = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 220.f;
					const FVector P = Xf.TransformPosition(FVector(Out, 0.0, 10.0));
					const float Heading = float(Xf.Rotator().Yaw) + 180.f;
					const FString Cmd = FString::Printf(TEXT("Leaf.Goto %.0f %.0f %.0f %.0f -22"), P.X, P.Y, P.Z, Heading);
					GEngine->Exec(World, *Cmd);
					UE_LOG(LogLeafline, Log, TEXT("Leaf.NestGrowth look arrive: %s"), *Cmd);
					return;
				}
				if (Mode == TEXT("trunk"))
				{
					// From the trunk, cm up (default 500), looking down at the nest: the view on the way back down.
					const float Up = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 500.f;
					const ATreeActor* Tree = ATreeActor::Get(World);
					const FVector Axis = Tree ? Xf.InverseTransformPosition(Tree->GetSkeleton().TrunkBase) : FVector(1200.0, 0.0, 0.0);
					// Just off the bark (40 cm): walk from the nest toward the trunk's axis at that height until the field says bark.
					float Bark = 300.f;
					for (float X = 300.f; Tree && X < float(Axis.X); X += 10.f)
					{
						if (Tree->GetField().Distance(Xf.TransformPosition(FVector(X, 0.0, Up))) < 40.0) break;
						Bark = X;
					}
					const FVector Loc = Xf.TransformPosition(FVector(Bark, 0.0, Up));
					const FVector Target = Xf.TransformPosition(FVector(-70.0, 0.0, 0.0));
					Cam->BeginExternalDrive();
					Cam->DriveExternal(FTransform((Target - Loc).Rotation(), Loc), Cam->GetFieldOfView(), Target);
					UE_LOG(LogLeafline, Log, TEXT("Leaf.NestGrowth look trunk: camera held at %s, %.1f m out and %.1f m up"), *Loc.ToCompactString(), Bark / 100.f, Up / 100.f);
					return;
				}
				const float Dist = Args.Num() > 2 ? FCString::Atof(*Args[2]) : (Mode == TEXT("above") ? 300.f : 350.f);
				// The nest's +X faces the trunk.
				const FVector Loc = Mode == TEXT("above") ? Xf.TransformPosition(FVector(Dist * 0.75f, 0.0, Dist)) : Xf.TransformPosition(FVector(Dist, 0.0, 70.0));
				const FVector Target = Mode == TEXT("above") ? Xf.TransformPosition(FVector(-90.0, 0.0, 0.0)) : Xf.TransformPosition(FVector(-60.0, 0.0, 5.0));
				// Held like Leaf.PuffballLook (the director turns the overview off outside the harvest every frame).
				Cam->BeginExternalDrive();
				Cam->DriveExternal(FTransform((Target - Loc).Rotation(), Loc), Cam->GetFieldOfView(), Target);
				UE_LOG(LogLeafline, Log, TEXT("Leaf.NestGrowth look %s: camera held at %s, %.1f m from the nest"), *Mode, *Loc.ToCompactString(),
					FVector::Dist(Loc, Xf.GetLocation()) / 100.0);
				return;
			}
			if (!A0.IsEmpty() && A0 != TEXT("check"))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Usage: Leaf.NestGrowth [0|1 | refresh | check | look [approach|above|trunk|arrive] [cm] | look off]"));
				return;
			}
			UE_LOG(LogLeafline, Log, TEXT("Leaf.NestGrowth: %s, fungus chamber %s; showing stage %d with %d idle ants"), Nest->Tuning.bGrow ? TEXT("on") : TEXT("off"),
				Nest->IsFungusChamberOn() ? TEXT("on") : TEXT("off"), Nest->GetShownStage(), Nest->GetShownIdleAnts());
			Nest->LogGrowthCheck();
		}));
}

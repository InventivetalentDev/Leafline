// U1 round 2 (overseer, 28 Nov: the nest found in the world matters more than the pointer): a thin file of ants walking
// between the nest's mound and the trunk's foot all day, along the worn path (World/ForestFloor.cpp, L4) when it is on,
// else straight. Display only: plain mesh components like the idle ants, no collision, nothing in the walking field or
// the colony's logic; the legs move through the ant material's gait parameters. Switch: FDayTuning::bNestFile.
#include "Colony/NestActor.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "World/DayDirector.h"
#include "World/ForestFloor.h"
#include "Tree/TreeActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/CollisionProfile.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	/** The file's tuning (fixed: display only). Ants, their spacing along the loop and their walking pace. */
	constexpr int32 FileAnts = 3;
	constexpr float FileSpeed = 70.f;      // cm/s, a recruit's unhurried walk
	constexpr float FileTurnCm = 40.f;     // the turn at each end, as loop length (about half a second)
	constexpr float FileStrideCm = 6.f;    // one gait cycle per this much walked
	constexpr float FileLift = 0.5f;       // above the ground (cm)

	/** The worn path's wander (ForestFloor.cpp PathDistance and ground3_path.hlsl): zero at both ends. */
	float PathOffset(float S, float L, float Wobble, float Wave, int32 Index)
	{
		return Wobble * FMath::Sin(2.f * PI * S / FMath::Max(Wave, 1.f) + Index * 2.39996f) * FMath::Sin(PI * FMath::Clamp(S / FMath::Max(L, 1.f), 0.f, 1.f));
	}
}

void ANestActor::BuildNestFile()
{
	for (UStaticMeshComponent* C : FileAntParts) if (C) C->DestroyComponent();
	FileAntParts.Reset();
	FileAntMIDs.Reset();
	FileAntS.Reset();
	UStaticMesh* AntMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Leafline/Meshes/SM_Ant2.SM_Ant2"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!AntMesh) AntMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Leafline/Meshes/SM_Ant.SM_Ant"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!AntMesh) return;
	const ADayDirector* D = ADayDirector::Get(this);
	const AAntPawn* Worker = D && D->WorkerClass ? D->WorkerClass->GetDefaultObject<AAntPawn>() : GetDefault<AAntPawn>();
	UMaterialInterface* M2 = Worker && Worker->DefaultLook > 0 ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Leafline/Materials/M_Ant2.M_Ant2"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	UMaterialInterface* M1 = M2 ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Leafline/Materials/M_Ant.M_Ant"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	for (int32 i = 0; i < FileAnts; ++i)
	{
		// Each ant has its own material instance: the gait phase is a material parameter.
		UMaterialInstanceDynamic* MID = nullptr;
		if (M2)
		{
			const FAntLookTuning& T = Worker->DefaultLook == 2 ? Worker->LookB : Worker->LookA;
			MID = UMaterialInstanceDynamic::Create(M2, this);
			MID->SetVectorParameterValue(TEXT("HeadThoraxColor"), T.HeadThoraxColor);
			MID->SetVectorParameterValue(TEXT("GasterColor"), T.GasterColor);
			MID->SetVectorParameterValue(TEXT("LegColor"), T.LegColor);
			MID->SetScalarParameterValue(TEXT("Roughness"), T.Roughness);
			MID->SetScalarParameterValue(TEXT("Fill"), T.Fill);
			MID->SetScalarParameterValue(TEXT("RimStrength"), T.RimStrength);
		}
		else if (M1)
		{
			MID = UMaterialInstanceDynamic::Create(M1, this);
			MID->SetVectorParameterValue(TEXT("BodyColor"), Worker ? Worker->BodyColor : FLinearColor(0.32f, 0.10f, 0.04f));
		}
		if (MID) MID->SetScalarParameterValue(TEXT("GaitAmount"), 1.f);
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(AntMesh);
		if (MID) C->SetMaterial(0, MID);
		C->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->RegisterComponent();
		FileAntParts.Add(C);
		FileAntMIDs.Add(MID);
		FileAntS.Add(0.f);
	}
}

void ANestActor::UpdateNestFile(float DeltaTime)
{
	const ADayDirector* D = ADayDirector::Get(this);
	const ATreeActor* Tree = ATreeActor::Get(this);
	const bool bOn = D && Tree && D->Tuning.bNestFile;
	if (!bOn)
	{
		if (FileAntParts.Num() > 0)
		{
			for (UStaticMeshComponent* C : FileAntParts) if (C) C->DestroyComponent();
			FileAntParts.Reset();
			FileAntMIDs.Reset();
			FileAntS.Reset();
			UE_LOG(LogLeafline, Log, TEXT("Nest file: off"));
		}
		return;
	}
	// The path: from the mound's edge to the trunk's foot on the nest's side (ForestFloor.cpp's first path of this spot).
	const FTreeSkeleton& Sk = Tree->GetSkeleton();
	const FVector Trunk = Sk.TrunkBase;
	float TrunkR = 0.f;
	for (const FTreeBranch& Br : Sk.Branches)
	{
		if (Br.Level == 0 && Br.SampleRadius.Num() > 0) { TrunkR = Br.SampleRadius[0]; break; }
	}
	const FVector2D Nrel = FVector2D(GetActorLocation()) - FVector2D(Trunk);
	const float Nd = float(Nrel.Size());
	const float MoundR = Tree->Params.NestMoundRadius;
	if (Nd < MoundR + TrunkR + 100.f) return;
	const FVector2D In = -Nrel / Nd;
	const FVector2D A = Nrel + In * MoundR, B = -In * (TrunkR + 30.f);
	const float L = float(FVector2D::Distance(A, B));
	const FVector2D U = (B - A) / FMath::Max(L, 1.f), Nn(-U.Y, U.X);
	float Wobble = 0.f, Wave = 700.f;
	for (TActorIterator<AForestFloor> It(GetWorld()); It; ++It)
	{
		if (It->Tuning.bWornPaths) { Wobble = It->Tuning.PathWobble; Wave = It->Tuning.PathWave; }
		break;
	}
	if (FileAntParts.Num() == 0)
	{
		BuildNestFile();
		// Spread along the loop (out and back): the file is never bunched.
		for (int32 i = 0; i < FileAntS.Num(); ++i) FileAntS[i] = (2.f * L + 2.f * FileTurnCm) * (float(i) + 0.3f) / FMath::Max(FileAntS.Num(), 1);
		UE_LOG(LogLeafline, Log, TEXT("Nest file: %d ants between the mound and the trunk's foot, %.1f m%s"), FileAntParts.Num(), L / 100.f,
			Wobble > 0.f ? TEXT(", on the worn path") : TEXT(", straight (no worn paths)"));
	}
	const float Loop = 2.f * L + 2.f * FileTurnCm;
	auto At = [&](float S, FVector2D& OutDir)
	{
		const float Off = PathOffset(S, L, Wobble, Wave, 0);
		const float Ds = 5.f;
		const float Off2 = PathOffset(FMath::Min(S + Ds, L), L, Wobble, Wave, 0);
		OutDir = (U * Ds + Nn * (Off2 - Off)).GetSafeNormal();
		return A + U * S + Nn * Off;
	};
	for (int32 i = 0; i < FileAntParts.Num(); ++i)
	{
		UStaticMeshComponent* C = FileAntParts[i];
		if (!C) continue;
		FileAntS[i] = FMath::Fmod(FileAntS[i] + FileSpeed * DeltaTime, Loop);
		const float S = FileAntS[i];
		FVector2D Dir;
		FVector2D P;
		float Yaw;
		if (S < L)
		{
			P = At(S, Dir);   // out to the trunk
			Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
		}
		else if (S < L + FileTurnCm)
		{
			P = At(L, Dir);   // turning at the trunk's foot
			Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)) + 180.f * (S - L) / FileTurnCm;
		}
		else if (S < 2.f * L + FileTurnCm)
		{
			const float Back = 2.f * L + FileTurnCm - S;   // home to the mound
			P = At(Back, Dir);
			Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, -Dir.X));
		}
		else
		{
			P = At(0.f, Dir);  // turning at the mound
			Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, -Dir.X)) + 180.f * (S - 2.f * L - FileTurnCm) / FileTurnCm;
		}
		FVector W(Trunk.X + P.X, Trunk.Y + P.Y, GetActorLocation().Z + 30.f);
		FVector N = FVector::UpVector;
		if (!Tree->GetField().Project(W, N, 0.0)) N = FVector::UpVector;
		C->SetWorldLocationAndRotation(W + N * FileLift, FQuat::FindBetweenNormals(FVector::UpVector, N) * FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw)));
		if (FileAntMIDs.IsValidIndex(i) && FileAntMIDs[i])
		{
			FileAntMIDs[i]->SetScalarParameterValue(TEXT("GaitPhase"), FMath::Fmod(S / FileStrideCm * 2.f * PI, 2.f * PI));
		}
	}
}

namespace
{
	/** Leaf.NestFoot <deg> [out cm] [pitch]: U1's trunk-foot shots. Puts the controlled ant on the ground just outside the
	 *  trunk's foot, deg round from the nest's side (0: between the trunk and the nest), facing round the trunk the short
	 *  way toward the nest (at 0: toward the nest), the follow camera behind it at the pitch (Leaf.Goto does the move). */
	FAutoConsoleCommandWithWorldAndArgs CmdNestFoot(
		TEXT("Leaf.NestFoot"),
		TEXT("Leaf.NestFoot <deg> [out cm] [pitch]: the ant on the ground at the trunk's foot, deg round from the nest's side, facing round toward the nest (U1 shots)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const ATreeActor* Tree = ATreeActor::Get(World);
			const ADayDirector* D = ADayDirector::Get(World);
			const ANestActor* Nest = D ? D->GetNest() : nullptr;
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			if (!Tree || !Nest || !PC || Args.Num() < 1) return;
			const float Deg = FCString::Atof(*Args[0]);
			const float Out = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 150.f;
			const float Pitch = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 10.f;
			const FVector Trunk = Tree->GetSkeleton().TrunkBase;
			float TrunkR = 0.f;
			for (const FTreeBranch& Br : Tree->GetSkeleton().Branches)
			{
				if (Br.Level == 0 && Br.SampleRadius.Num() > 0) { TrunkR = Br.SampleRadius[0]; break; }
			}
			const FVector2D ToNest = (FVector2D(Nest->GetActorLocation()) - FVector2D(Trunk)).GetSafeNormal();
			const float A = FMath::DegreesToRadians(Deg);
			const FVector2D Dir(ToNest.X * FMath::Cos(A) - ToNest.Y * FMath::Sin(A), ToNest.X * FMath::Sin(A) + ToNest.Y * FMath::Cos(A));
			const FVector2D P = FVector2D(Trunk) + Dir * (TrunkR + Out);
			// Facing: toward the nest at 0; otherwise along the trunk's foot the short way round to the nest's side.
			FVector2D Face = ToNest;
			if (FMath::Abs(FMath::Fmod(Deg + 360.f, 360.f)) > 1.f)
			{
				const FVector2D Tangent(-Dir.Y, Dir.X);
				Face = FVector2D::DotProduct(Tangent, ToNest) >= 0.f ? Tangent : -Tangent;
			}
			const float Heading = FMath::RadiansToDegrees(FMath::Atan2(Face.Y, Face.X));
			const FString Cmd = FString::Printf(TEXT("Leaf.Goto %.0f %.0f %.0f %.0f %.0f"), P.X, P.Y, Nest->GetActorLocation().Z + 20.f, Heading, Pitch);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.NestFoot %.0f: %s (trunk foot radius %.1f m, nest %.1f m from the axis)"), Deg, *Cmd, TrunkR / 100.f,
				FVector2D::Distance(FVector2D(Nest->GetActorLocation()), FVector2D(Trunk)) / 100.f);
			PC->ConsoleCommand(Cmd);
		}));
}

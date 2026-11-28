// U1 (overseer, 28 Nov: the nest found in the world matters more than the pointer): two thin files of ants round the
// trunk's foot, one each way from the far side, both walking in to the nest's entrance, so an ant reaching the ground on
// any side sees ants going the same way round, and following them leads home (round 3; round 2's three walked the short
// way between the mound and the foot). Display only: plain mesh components like the idle ants, no collision, nothing in the walking field or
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
	constexpr int32 FileAnts = 16;         // eight each way round the foot
	constexpr float FileSpeed = 70.f;      // cm/s, a recruit's unhurried walk
	constexpr float FileRingOut = 120.f;   // the ring round the foot: this far outside the trunk's base radius (cm)
	constexpr float FileEnterCm = 15.f;    // they stop this short of the entrance's centre (in the throat)
	constexpr float FileFadeCm = 40.f;     // grown in at the far side and shrunk into the entrance over this much walk
	constexpr float FileStrideCm = 6.f;    // one gait cycle per this much walked
	constexpr float FileLift = 0.5f;       // above the ground (cm)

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
	const double T0 = FPlatformTime::Seconds();
	// U1 round 3: two files round the trunk's foot, one each way from the far side, both ending at the entrance. Each ant
	// walks one way only (all going the same way round on each side), enters the nest and starts again at the far side.
	const FTreeSkeleton& Sk = Tree->GetSkeleton();
	const FVector Trunk = Sk.TrunkBase;
	float TrunkR = 0.f;
	for (const FTreeBranch& Br : Sk.Branches)
	{
		if (Br.Level == 0 && Br.SampleRadius.Num() > 0) { TrunkR = Br.SampleRadius[0]; break; }
	}
	const FVector2D Nrel = FVector2D(GetActorLocation()) - FVector2D(Trunk);
	const float Nd = float(Nrel.Size());
	if (Nd < TrunkR + FileRingOut + 100.f) return;
	const FVector2D ToNest = Nrel / Nd;
	const float Rr = TrunkR + FileRingOut;          // the ring round the foot, on the ground just outside it
	const float Arc = PI * Rr;                        // from the far side to the nest's side
	const float Leg = Nd - Rr - FileEnterCm;          // then out along the nest's side to the entrance
	const float Total = Arc + Leg;
	if (FileAntParts.Num() == 0)
	{
		BuildNestFile();
		// Even spacing along each side's walk (two or three in view at once); the two sides half a gap apart.
		const int32 PerSide = FileAntParts.Num() / 2;
		for (int32 i = 0; i < FileAntS.Num(); ++i)
		{
			const int32 k = i % FMath::Max(PerSide, 1);
			FileAntS[i] = Total * (float(k) + (i >= PerSide ? 0.5f : 0.f)) / FMath::Max(PerSide, 1);
		}
		UE_LOG(LogLeafline, Log, TEXT("Nest file: %d ants round the trunk's foot (%d each way, ring %.1f m from the axis, %.1f m round and %.1f m in to the entrance)"),
			FileAntParts.Num(), PerSide, Rr / 100.f, Arc / 100.f, Leg / 100.f);
	}
	const int32 PerSide = FileAntParts.Num() / 2;
	int32 OnRoot = 0;
	for (int32 i = 0; i < FileAntParts.Num(); ++i)
	{
		UStaticMeshComponent* C = FileAntParts[i];
		if (!C) continue;
		const float Side = i < PerSide ? 1.f : -1.f;
		FileAntS[i] = FMath::Fmod(FileAntS[i] + FileSpeed * DeltaTime, Total);
		const float S = FileAntS[i];
		FVector2D P, Face;
		if (S < Arc)
		{
			// Angle from the nest's side: pi at the far side, down to 0.
			const float Th = Side * (PI - S / Rr);
			const FVector2D Dir(ToNest.X * FMath::Cos(Th) - ToNest.Y * FMath::Sin(Th), ToNest.X * FMath::Sin(Th) + ToNest.Y * FMath::Cos(Th));
			P = Dir * Rr;
			const FVector2D Tangent(-Dir.Y, Dir.X);
			Face = Tangent * -Side;   // the way the angle falls toward the nest's side
		}
		else
		{
			P = ToNest * (Rr + (S - Arc));
			Face = ToNest;
		}
		// On the walking field: the ground, or over a root where it crosses (the field is where a real ant walks).
		FVector W(Trunk.X + P.X, Trunk.Y + P.Y, GetActorLocation().Z + 40.f);
		FVector N = FVector::UpVector;
		if (!Tree->GetField().Project(W, N, 0.0)) N = FVector::UpVector;
		if (W.Z > GetActorLocation().Z + 15.f) ++OnRoot;
		// Comes out of the litter at the far side and goes into the entrance: grown and shrunk over the first and last bit.
		const float Grow = FMath::Clamp(S / FileFadeCm, 0.f, 1.f) * FMath::Clamp((Total - S) / FileFadeCm, 0.f, 1.f);
		const FVector Fwd = FVector(Face.X, Face.Y, 0.f);
		const FVector Fp = (Fwd - N * FVector::DotProduct(Fwd, N)).GetSafeNormal();
		const FQuat Rot = Fp.IsNearlyZero() ? FQuat::FindBetweenNormals(FVector::UpVector, N) : FRotationMatrix::MakeFromXZ(Fp, N).ToQuat();
		C->SetWorldLocationAndRotation(W + N * FileLift, Rot);
		C->SetWorldScale3D(FVector(FMath::Max(Grow, 0.01f)));
		if (FileAntMIDs.IsValidIndex(i) && FileAntMIDs[i])
		{
			FileAntMIDs[i]->SetScalarParameterValue(TEXT("GaitPhase"), FMath::Fmod(S / FileStrideCm * 2.f * PI, 2.f * PI));
		}
	}
	// The frame cost, logged every 10 s of play (display only).
	FileCostSum += FPlatformTime::Seconds() - T0;
	++FileCostFrames;
	FileCostClock += DeltaTime;
	if (FileCostClock >= 10.f)
	{
		UE_LOG(LogLeafline, Log, TEXT("Nest file: %d ants, %.3f ms a frame on average over %d frames, %d on a root now"), FileAntParts.Num(),
			1000.0 * FileCostSum / FMath::Max(FileCostFrames, 1), FileCostFrames, OnRoot);
		FileCostClock = 0.f;
		FileCostSum = 0.0;
		FileCostFrames = 0;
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

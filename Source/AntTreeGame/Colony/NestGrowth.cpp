// The colony grows (Game Off L6, FNestGrowthTuning in ColonyTypes.h): what the nest shows of the colony's progress.
// Visual only: everything here is instanced, without collision, and leaves the mound, the walking field and the day flow
// as they are. The nest's local frame faces the trunk (+X), so "the clearing" is the arc round +X.
#include "Colony/NestActor.h"
#include "AntTreeGame.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Ant/AntPawn.h"
#include "Game/LeaflineGameInstance.h"
#include "Game/Upgrades.h"
#include "Tree/TreeActor.h"
#include "World/DayDirector.h"

namespace NestGrowth
{
	// One fixed scatter: each stage shows the first N of each list, so a stage keeps everything the one before had.
	constexpr int32 Seed = 6151;
	// M_NestSoil's pellet tones (PELLET_A, between, PELLET_B); fresh spoil a little lighter and drier than the mound.
	// The engine shapes are smooth and catch the low sun, so these are a little darker than the shader's colours.
	const FLinearColor PelletTones[3] = { FLinearColor(0.085f, 0.056f, 0.034f), FLinearColor(0.12f, 0.078f, 0.047f), FLinearColor(0.155f, 0.1f, 0.06f) };
	const FLinearColor HeapTones[2] = { FLinearColor(0.075f, 0.05f, 0.03f), FLinearColor(0.1f, 0.066f, 0.04f) };
	const FLinearColor MoundTone = FLinearColor(0.065f, 0.044f, 0.027f);
	// The mound's own scrap green (ANestActor's ScrapMID) and a drier, yellower one.
	const FLinearColor ScrapTones[2] = { FLinearColor(0.07f, 0.13f, 0.035f), FLinearColor(0.12f, 0.125f, 0.04f) };
	// Idle ant places (cm from the entrance centre, degrees from the trunk direction): behind the entrance, two rows.
	const FVector2D AntSlots[9] = { {28, 180}, {28, 146}, {28, 214}, {44, 163}, {44, 197}, {28, 118}, {28, 242}, {44, 131}, {44, 229} };
	constexpr float AntFootprint = 8.f; // half an ant's length (SM_Ant2 is about 14 cm)
	constexpr int32 MaxList = 400;

	FVector2D Polar(float R, float Deg)
	{
		const float A = FMath::DegreesToRadians(Deg);
		return FVector2D(R * FMath::Cos(A), R * FMath::Sin(A));
	}
	float AbsAngle(const FVector2D& P) { return FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(P.Y, P.X))); }
	int32 CountFor(const TArray<int32>& PerStage, int32 Stage)
	{
		return PerStage.Num() > 0 ? FMath::Clamp(PerStage[FMath::Clamp(Stage, 0, PerStage.Num() - 1)], 0, MaxList) : 0;
	}
	/** An angle from the trunk direction, at least MinDeg either side (the clearing's edge), denser toward the back. */
	float BackAngle(FRandomStream& Rng, float MinDeg)
	{
		const float Lo = FMath::Clamp(MinDeg, 0.f, 175.f);
		const float Side = Rng.FRand() < 0.5f ? -1.f : 1.f;
		return Side * (Lo + (180.f - Lo) * FMath::Pow(Rng.FRand(), 0.8f));
	}
	int32 BroodFor(const FNestGrowthTuning& T, const ULeaflineGameInstance* GI)
	{
		return T.BroodOverride >= 0 ? T.BroodOverride : (GI ? GI->GetUpgradeLevel(ELeaflineUpgrade::Brood) : 0);
	}
	int32 IdleAntsFor(const FNestGrowthTuning& T, int32 Brood)
	{
		return FMath::Clamp(T.IdleAntsBase + Brood, 0, FMath::Min(T.IdleAntsMax, (int32)UE_ARRAY_COUNT(AntSlots)));
	}
}

UInstancedStaticMeshComponent* ANestActor::MakeGrowthPart(UStaticMesh* Mesh, UMaterialInterface* Material, bool bShadow)
{
	if (!Mesh) return nullptr;
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
	C->SetupAttachment(RootComponent);
	C->SetStaticMesh(Mesh);
	if (Material) C->SetMaterial(0, Material);
	// Nothing collides: ants, the camera probe and the cut traces never meet these.
	C->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCanEverAffectNavigation(false);
	C->SetCastShadow(bShadow);
	C->RegisterComponent();
	GrowthParts.Add(C);
	return C;
}

float ANestActor::SurfaceZ(float X, float Y, FVector* OutNormal) const
{
	if (OutNormal) *OutNormal = FVector::UpVector;
	const FTransform Xf = GetActorTransform();
	if (const ATreeActor* Tree = ATreeActor::Get(this))
	{
		FVector P = Xf.TransformPosition(FVector(X, Y, 20.0));
		FVector N;
		if (Tree->GetField().Project(P, N, 0.0))
		{
			if (OutNormal) *OutNormal = Xf.InverseTransformVectorNoScale(N).GetSafeNormal();
			return float(Xf.InverseTransformPosition(P).Z);
		}
	}
	// No field: the mound's half ellipsoid on flat ground.
	const float U = FMath::Sqrt(X * X + Y * Y) / FMath::Max(MoundRadius, 1.f);
	return U < 1.f ? MoundHeight * FMath::Sqrt(1.f - U * U) : 0.f;
}

void ANestActor::ClearGrowth()
{
	for (UInstancedStaticMeshComponent* C : GrowthParts)
	{
		if (C) C->DestroyComponent();
	}
	GrowthParts.Reset();
	for (UStaticMeshComponent* C : IdleAntParts)
	{
		if (C) C->DestroyComponent();
	}
	IdleAntParts.Reset();
	TallThings.Reset();
	AllThings.Reset();
	IdleAnts.Reset();
}

void ANestActor::BuildGrowth(int32 Stage, int32 Ants)
{
	using namespace NestGrowth;
	ClearGrowth();
	bShownOn = true;
	ShownStage = Stage;
	ShownAnts = Ants;
	ShownAt = GetActorLocation();
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!Sphere || !Cylinder || !BasicMaterial)
	{
		UE_LOG(LogLeafline, Warning, TEXT("Nest growth: engine shapes or BasicShapeMaterial missing; nothing added"));
		return;
	}
	auto Tone = [this](const FLinearColor& C)
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(BasicMaterial, this);
		M->SetVectorParameterValue(TEXT("Color"), C);
		return M;
	};
	UInstancedStaticMeshComponent* PelletParts[3];
	for (int32 k = 0; k < 3; ++k) PelletParts[k] = MakeGrowthPart(Sphere, Tone(PelletTones[k]), false);
	UInstancedStaticMeshComponent* HeapParts[2];
	for (int32 k = 0; k < 2; ++k) HeapParts[k] = MakeGrowthPart(Sphere, Tone(HeapTones[k]), true);
	UInstancedStaticMeshComponent* MoundPart = MakeGrowthPart(Sphere, Tone(MoundTone), true);
	UInstancedStaticMeshComponent* ScrapParts[2];
	for (int32 k = 0; k < 2; ++k) ScrapParts[k] = MakeGrowthPart(Cylinder, Tone(ScrapTones[k]), false);

	const float R = MoundRadius;
	const float Flat = FMath::Min(Tuning.TallHeight * 0.85f, 0.85f); // flat things stay under this (cm)
	FRandomStream Rng(Seed);
	int32 NumPellets = 0, NumHeaps = 0, NumScraps = 0, NumMounds = 0;

	// The second and third spoil mounds: a low dome each, from milestone 1 and 2, both a quarter larger at milestone 3.
	struct FMound { FVector2D C = FVector2D::ZeroVector; float Rad = 0.f; float H = 0.f; float Yaw = 0.f; float Squash = 1.f; float Z = 0.f; };
	const float Grow3 = Stage >= 3 ? 1.25f : 1.f;
	FMound Mounds[2];
	Mounds[0].C = Polar(R + 58.f * Grow3, 150.f);
	Mounds[0].Rad = Tuning.SecondMound.X * Grow3;
	Mounds[0].H = Tuning.SecondMound.Y * Grow3;
	Mounds[1].C = Polar(R + 68.f * Grow3, -142.f);
	Mounds[1].Rad = Tuning.ThirdMound.X * Grow3;
	Mounds[1].H = Tuning.ThirdMound.Y * Grow3;
	for (FMound& M : Mounds)
	{
		M.Yaw = Rng.FRandRange(0.f, 180.f);
		M.Squash = Rng.FRandRange(0.78f, 0.92f);
	}
	for (int32 m = 0; m < 2; ++m)
	{
		FMound& M = Mounds[m];
		if (Stage < m + 1 || M.Rad <= 0.f || M.H <= 0.f) continue;
		M.Z = SurfaceZ(M.C.X, M.C.Y);
		// A sphere sunk by 0.3 of its height shows a dome M.H high meeting the ground at a low angle.
		const FVector Scale(M.Rad / 50.f, M.Rad * M.Squash / 50.f, 1.3f * M.H / 50.f);
		MoundPart->AddInstance(FTransform(FRotator(0.f, M.Yaw, 0.f), FVector(M.C.X, M.C.Y, M.Z - 0.3f * M.H), Scale));
		// Lumps of dumped soil over the dome, so it reads as a spoil heap and not a smooth stone.
		FRandomStream LR(Seed + 31 * (m + 1));
		for (int32 k = 0; k < 34; ++k)
		{
			const float Rho = 0.9f * FMath::Sqrt(LR.FRand()), Th = LR.FRandRange(0.f, 2.f * PI);
			const FVector2D U(Rho * FMath::Cos(Th) * M.Rad, Rho * FMath::Sin(Th) * M.Rad * M.Squash);
			const FVector2D P = M.C + U.GetRotated(M.Yaw);
			const float Z = M.Z - 0.3f * M.H + 1.3f * M.H * FMath::Sqrt(FMath::Max(0.f, 1.f - Rho * Rho));
			const float LRad = LR.FRandRange(0.1f, 0.22f) * M.Rad, LH = LR.FRandRange(0.18f, 0.4f) * M.H;
			HeapParts[LR.RandRange(0, 1)]->AddInstance(FTransform(FRotator(0.f, LR.FRandRange(0.f, 180.f), 0.f), FVector(P.X, P.Y, Z - 0.45f * LH),
				FVector(LRad / 50.f, LRad * LR.FRandRange(0.65f, 1.f) / 50.f, 1.4f * LH / 50.f)));
		}
		TallThings.Add({ M.C, M.Rad, M.H, m == 0 ? TEXT("second mound") : TEXT("third mound") });
		AllThings.Add(TallThings.Last());
		++NumMounds;
	}

	// Spoil heaps: low clumps of fresh soil round the far rim, past the mound's blend into the ground.
	const int32 HeapMax = CountFor(Tuning.Heaps, 3), HeapCount = CountFor(Tuning.Heaps, Stage);
	TArray<FVector2D> HeapAt;
	for (int32 i = 0; i < HeapMax; ++i)
	{
		const float Dist = R + Rng.FRandRange(6.f, 30.f);
		const FVector2D P = Polar(Dist, BackAngle(Rng, Tuning.ClearAngle + 8.f));
		const float Rad = Rng.FRandRange(4.5f, 10.f), Aspect = Rng.FRandRange(0.7f, 1.f), H = Rng.FRandRange(1.5f, 3.2f), Yaw = Rng.FRandRange(0.f, 180.f);
		const int32 ToneIndex = Rng.RandRange(0, 1);
		HeapAt.Add(P);
		if (i >= HeapCount) continue;
		// A clump of three to six lumps, the biggest in the middle.
		FRandomStream LR(Seed * 13 + i);
		const int32 Lumps = LR.RandRange(3, 6);
		for (int32 k = 0; k < Lumps; ++k)
		{
			const FVector2D Q = P + (k == 0 ? FVector2D::ZeroVector : Polar(LR.FRandRange(0.3f, 0.75f) * Rad, LR.FRandRange(-180.f, 180.f)));
			const float LRad = (k == 0 ? 0.6f : LR.FRandRange(0.3f, 0.5f)) * Rad, LH = (k == 0 ? 1.f : LR.FRandRange(0.45f, 0.75f)) * H;
			const float Z = SurfaceZ(Q.X, Q.Y);
			HeapParts[(ToneIndex + k) % 2]->AddInstance(FTransform(FRotator(0.f, Yaw + 47.f * k, 0.f), FVector(Q.X, Q.Y, Z - 0.3f * LH),
				FVector(LRad / 50.f, LRad * Aspect / 50.f, 1.3f * LH / 50.f)));
		}
		TallThings.Add({ P, Rad, H, TEXT("spoil heap") });
		AllThings.Add(TallThings.Last());
		++NumHeaps;
	}

	// Pellets: dug soil, most of them round the heaps and the far rim, under a centimetre so they may lie anywhere off the
	// lane to the trunk.
	const int32 PelletCount = CountFor(Tuning.Pellets, Stage), PelletMax = CountFor(Tuning.Pellets, 3);
	auto AddPellet = [&](const FVector2D& P, const float* ZOn, FRandomStream& S)
	{
		const float Rad = S.FRandRange(0.45f, 1.f), Aspect = S.FRandRange(0.7f, 1.f), H = FMath::Min(S.FRandRange(0.35f, 0.8f), Flat), Yaw = S.FRandRange(0.f, 180.f);
		const int32 ToneIndex = S.RandRange(0, 2);
		const float Z = ZOn ? *ZOn : SurfaceZ(P.X, P.Y);
		PelletParts[ToneIndex]->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), FVector(P.X, P.Y, Z - 0.2f * H), FVector(Rad / 50.f, Rad * Aspect / 50.f, 1.2f * H / 50.f)));
		AllThings.Add({ P, Rad, H, TEXT("pellet") });
		++NumPellets;
	};
	for (int32 i = 0; i < PelletMax; ++i)
	{
		FVector2D P;
		if (HeapAt.Num() > 0 && Rng.FRand() < 0.6f)
		{
			// Round a heap (shown or not yet: a pellet there still reads as dug soil by the rim).
			const FVector2D Off = Polar(Rng.FRandRange(5.f, 16.f), Rng.FRandRange(-180.f, 180.f));
			P = HeapAt[Rng.RandRange(0, HeapAt.Num() - 1)] + Off;
		}
		else
		{
			const float Dist = R + Rng.FRandRange(-20.f, 32.f);
			P = Polar(Dist, BackAngle(Rng, Tuning.FlatClearAngle + 20.f));
		}
		FRandomStream S(Seed * 31 + i);
		if (i < PelletCount && AbsAngle(P) >= Tuning.FlatClearAngle) AddPellet(P, nullptr, S);
	}
	// More pellets strewn on the extra mounds (in the mound's own unit disc, so they follow its size).
	for (int32 m = 0; m < 2; ++m)
	{
		const FMound& M = Mounds[m];
		FRandomStream MR(Seed + 101 * (m + 1));
		const int32 N = Stage >= 3 ? 70 : 45;
		for (int32 i = 0; i < 70; ++i)
		{
			const float Rho = 0.95f * FMath::Sqrt(MR.FRand()), Th = MR.FRandRange(0.f, 2.f * PI);
			FRandomStream S(Seed * 57 + m * 1000 + i);
			if (Stage < m + 1 || i >= N) continue;
			const FVector2D U(Rho * FMath::Cos(Th) * M.Rad, Rho * FMath::Sin(Th) * M.Rad * M.Squash);
			const FVector2D P = M.C + U.GetRotated(M.Yaw);
			// On the dome: the sunk sphere's surface over that point.
			const float Z = M.Z - 0.3f * M.H + 1.3f * M.H * FMath::Sqrt(FMath::Max(0.f, 1.f - Rho * Rho));
			AddPellet(P, &Z, S);
		}
	}

	// Leaf scraps at the entrance: what the colony carried in, lying flat on the mound, off the lane to the trunk.
	const int32 ScrapCount = CountFor(Tuning.Scraps, Stage), ScrapMax = CountFor(Tuning.Scraps, 3);
	for (int32 i = 0; i < ScrapMax; ++i)
	{
		const float Dist = Rng.FRandRange(20.f, 58.f);
		const FVector2D P = Polar(Dist, BackAngle(Rng, Tuning.FlatClearAngle + 10.f));
		const float Dia = Rng.FRandRange(3.5f, 6.f), Aspect = Rng.FRandRange(0.55f, 0.9f), Yaw = Rng.FRandRange(0.f, 360.f);
		const int32 ToneIndex = Rng.FRand() < 0.7f ? 0 : 1;
		if (i >= ScrapCount) continue;
		FVector N;
		const float Z = SurfaceZ(P.X, P.Y, &N);
		const FQuat Tilt = FQuat::FindBetweenNormals(FVector::UpVector, N) * FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw));
		ScrapParts[ToneIndex]->AddInstance(FTransform(Tilt, FVector(P.X, P.Y, Z + 0.12f), FVector(Dia / 100.f, Dia * Aspect / 100.f, 0.15f / 100.f)));
		AllThings.Add({ P, Dia * 0.5f, 0.2f, TEXT("leaf scrap") });
		++NumScraps;
	}

	// Ants idling at the entrance: the worker's mesh and look, standing (no gait), turning a little (UpdateGrowth).
	UStaticMesh* AntMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Leafline/Meshes/SM_Ant2.SM_Ant2"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!AntMesh) AntMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Leafline/Meshes/SM_Ant.SM_Ant"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const ADayDirector* D = ADayDirector::Get(this);
	const AAntPawn* Worker = D && D->WorkerClass ? D->WorkerClass->GetDefaultObject<AAntPawn>() : GetDefault<AAntPawn>();
	UMaterialInstanceDynamic* AntMID = nullptr;
	if (Worker && Worker->DefaultLook > 0)
	{
		if (UMaterialInterface* M2 = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Leafline/Materials/M_Ant2.M_Ant2"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			const FAntLookTuning& T = Worker->DefaultLook == 2 ? Worker->LookB : Worker->LookA;
			AntMID = UMaterialInstanceDynamic::Create(M2, this);
			AntMID->SetVectorParameterValue(TEXT("HeadThoraxColor"), T.HeadThoraxColor);
			AntMID->SetVectorParameterValue(TEXT("GasterColor"), T.GasterColor);
			AntMID->SetVectorParameterValue(TEXT("LegColor"), T.LegColor);
			AntMID->SetScalarParameterValue(TEXT("Roughness"), T.Roughness);
			AntMID->SetScalarParameterValue(TEXT("Fill"), T.Fill);
			AntMID->SetScalarParameterValue(TEXT("RimStrength"), T.RimStrength);
		}
	}
	if (!AntMID)
	{
		if (UMaterialInterface* M1 = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Leafline/Materials/M_Ant.M_Ant"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			AntMID = UMaterialInstanceDynamic::Create(M1, this);
			AntMID->SetVectorParameterValue(TEXT("BodyColor"), Worker ? Worker->BodyColor : FLinearColor(0.32f, 0.10f, 0.04f));
		}
	}
	if (AntMID)
	{
		AntMID->SetScalarParameterValue(TEXT("GaitPhase"), 0.f);
		AntMID->SetScalarParameterValue(TEXT("GaitAmount"), 0.f);
	}
	FRandomStream AntRng(Seed + 7);
	for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(AntSlots); ++i)
	{
		const float Dist = AntSlots[i].X + AntRng.FRandRange(-3.f, 3.f);
		const FVector2D P = Polar(Dist, AntSlots[i].Y + AntRng.FRandRange(-6.f, 6.f));
		// Half face the entrance (just out, or about to go in), half stand across it.
		const float ToEntrance = FMath::RadiansToDegrees(FMath::Atan2(-P.Y, -P.X));
		const float Turn = i % 2 == 0 ? AntRng.FRandRange(-50.f, 50.f) : AntRng.FRandRange(70.f, 110.f) * (AntRng.FRand() < 0.5f ? -1.f : 1.f);
		const float Phase = AntRng.FRandRange(0.f, 2.f * PI), Rate = AntRng.FRandRange(0.35f, 0.7f);
		if (!AntMesh || i >= Ants) continue;
		FVector N;
		const float Z = SurfaceZ(P.X, P.Y, &N);
		const FQuat Rot = FQuat::FindBetweenNormals(FVector::UpVector, N) * FQuat(FVector::UpVector, FMath::DegreesToRadians(ToEntrance + Turn));
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(AntMesh);
		if (AntMID) C->SetMaterial(0, AntMID);
		C->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetRelativeLocationAndRotation(FVector(P.X, P.Y, Z), Rot);
		C->RegisterComponent();
		IdleAntParts.Add(C);
		IdleAnts.Add({ Rot, Phase, Rate });
		TallThings.Add({ P, AntFootprint, 6.f, TEXT("idle ant") });
		AllThings.Add(TallThings.Last());
	}

	UE_LOG(LogLeafline, Log, TEXT("Nest growth: stage %d (milestones reached), %d idle ants (Brood %d): %d pellets, %d spoil heaps, %d leaf scraps, %d extra mounds"),
		Stage, IdleAnts.Num(), Ants - Tuning.IdleAntsBase, NumPellets, NumHeaps, NumScraps, NumMounds);
	LogGrowthCheck();
}

void ANestActor::RefreshGrowth()
{
	if (!Tuning.bGrow)
	{
		ClearGrowth();
		bShownOn = false;
		ShownStage = ShownAnts = -1;
		return;
	}
	const ULeaflineGameInstance* GI = GetGameInstance<ULeaflineGameInstance>();
	const int32 Stage = GI ? GI->GetReachedMilestoneCount() : 0;
	const int32 Brood = NestGrowth::BroodFor(Tuning, GI);
	BuildGrowth(Stage, NestGrowth::IdleAntsFor(Tuning, Brood));
}

void ANestActor::UpdateGrowth(float DeltaTime)
{
	GrowthTime += DeltaTime;
	GrowthPoll -= DeltaTime;
	const ADayDirector* D = ADayDirector::Get(this);
	const EDayPhase Phase = D ? D->GetPhase() : EDayPhase::Starting;
	if (GrowthPoll <= 0.f)
	{
		GrowthPoll = 0.5f;
		if (!Tuning.bGrow)
		{
			if (bShownOn)
			{
				RefreshGrowth();
				UE_LOG(LogLeafline, Log, TEXT("Nest growth: off"));
			}
		}
		else
		{
			const ULeaflineGameInstance* GI = GetGameInstance<ULeaflineGameInstance>();
			const int32 Stage = GI ? GI->GetReachedMilestoneCount() : 0;
			const int32 Ants = NestGrowth::IdleAntsFor(Tuning, NestGrowth::BroodFor(Tuning, GI));
			// A milestone or a Brood level reached during a shift or the harvest shows from the recap on, not mid-day.
			const bool bBusy = Phase == EDayPhase::Shift || Phase == EDayPhase::Harvest;
			const bool bMoved = !GetActorLocation().Equals(ShownAt, 1.0);
			if (!bShownOn || bMoved || (!bBusy && (Stage != ShownStage || Ants != ShownAnts))) BuildGrowth(Stage, Ants);
		}
	}
	if (!bShownOn) return;

	// The idle ants turn slowly, each at its own pace.
	for (int32 i = 0; i < IdleAnts.Num() && i < IdleAntParts.Num(); ++i)
	{
		const FIdleAnt& A = IdleAnts[i];
		const float Yaw = 14.f * FMath::Sin(GrowthTime * A.Rate + A.Phase) + 5.f * FMath::Sin(GrowthTime * A.Rate * 2.7f + 2.f * A.Phase);
		if (IdleAntParts[i]) IdleAntParts[i]->SetRelativeRotation(A.Base * FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw)));
	}

	// The route check: ants near the nest standing inside a tall added thing (they would pass through: nothing collides).
	AntCheckClock -= DeltaTime;
	if (AntCheckClock <= 0.f)
	{
		AntCheckClock = 0.2f;
		CountAntsInside();
	}
	if (Phase == EDayPhase::Recap && LastPhase != uint8(EDayPhase::Recap))
	{
		UE_LOG(LogLeafline, Log, TEXT("Nest growth: day %d route check, %d ant samples within 4 m of the nest, %d inside a tall added thing (stage %d, %d idle ants)"),
			D ? D->GetDay() : 0, AntSamples, AntHits, ShownStage, IdleAnts.Num());
		AntSamples = AntHits = 0;
	}
	LastPhase = uint8(Phase);
}

void ANestActor::CountAntsInside()
{
	if (TallThings.Num() == 0) return;
	const FTransform Xf = GetActorTransform();
	for (TActorIterator<AAntPawn> It(GetWorld()); It; ++It)
	{
		const FVector L = Xf.InverseTransformPosition(It->GetActorLocation());
		if (L.Size2D() > 400.0) continue;
		++AntSamples;
		const FVector2D P(L.X, L.Y);
		for (const FTallThing& T : TallThings)
		{
			if (FVector2D::Distance(P, T.XY) < T.Radius + 2.5f && L.Z < T.Height + 20.f)
			{
				++AntHits;
				if (AntHitLogs < 20)
				{
					++AntHitLogs;
					UE_LOG(LogLeafline, Log, TEXT("Nest growth: %s inside the %s at (%.0f, %.0f) cm from the entrance (%.0f deg from the trunk direction)"),
						*It->GetName(), T.Kind, P.X, P.Y, NestGrowth::AbsAngle(P));
				}
				break;
			}
		}
	}
}

void ANestActor::LogGrowthCheck() const
{
	if (!bShownOn)
	{
		UE_LOG(LogLeafline, Log, TEXT("Nest growth: off, nothing added"));
		return;
	}
	const FTransform Xf = GetActorTransform();
	const ATreeActor* Tree = ATreeActor::Get(this);
	// The clearing: the band from the entrance to the trunk's foot (local +X), CorridorHalf either side of the line.
	constexpr float CorridorHalf = 60.f;
	const FVector Trunk = Tree ? Xf.InverseTransformPosition(Tree->GetSkeleton().TrunkBase) : FVector(450.0, 0.0, 0.0);
	float MinAngle = 180.f, MinBand = 1e9f;
	int32 InBand = 0;
	for (const FTallThing& T : TallThings)
	{
		MinAngle = FMath::Min(MinAngle, NestGrowth::AbsAngle(T.XY));
		// Distance from the band (x from 0 to the trunk, |y| up to CorridorHalf), less the thing's radius.
		const float DX = T.XY.X < 0.f ? float(-T.XY.X) : (T.XY.X > Trunk.X ? float(T.XY.X - Trunk.X) : 0.f);
		const float DY = FMath::Max(0.f, float(FMath::Abs(T.XY.Y)) - CorridorHalf);
		const float Clear = FMath::Sqrt(DX * DX + DY * DY) - T.Radius;
		MinBand = FMath::Min(MinBand, Clear);
		if (Clear < 0.f) ++InBand;
	}
	float MinFlatAngle = 180.f;
	for (const FTallThing& T : AllThings) MinFlatAngle = FMath::Min(MinFlatAngle, NestGrowth::AbsAngle(T.XY));
	UE_LOG(LogLeafline, Log, TEXT("Nest growth check: %d tall things (over %.1f cm), %d in the clearing (%.0f cm either side of the line to the trunk's foot, %.0f cm away), nearest %.0f cm off it and %.0f deg from the trunk direction; every added thing at least %.0f deg from it: %s"),
		TallThings.Num(), Tuning.TallHeight, InBand, CorridorHalf, Trunk.X, TallThings.Num() ? MinBand : 0.f, TallThings.Num() ? MinAngle : 0.f,
		AllThings.Num() ? MinFlatAngle : 0.f, InBand == 0 ? TEXT("PASS") : TEXT("FAIL"));
	if (!Tree) return;
	const TArray<FVector>& Spots = Tree->GetSkeleton().NestSpots;
	for (int32 k = 0; k < Spots.Num(); ++k)
	{
		const FVector L = Xf.InverseTransformPosition(Spots[k]);
		const FVector2D S(L.X, L.Y);
		float Nearest = 1e9f, NearestTall = 1e9f;
		for (const FTallThing& T : AllThings) Nearest = FMath::Min(Nearest, float(FVector2D::Distance(S, T.XY)) - T.Radius);
		for (const FTallThing& T : TallThings) NearestTall = FMath::Min(NearestTall, float(FVector2D::Distance(S, T.XY)) - T.Radius);
		UE_LOG(LogLeafline, Log, TEXT("Nest growth check: nest spot %d%s, %.1f m from the nest: nearest added thing %.0f cm from it, nearest tall one %.0f cm"),
			k, k == 0 ? TEXT(" (the nest, where workers start)") : TEXT(""), S.Size() / 100.f, Nearest, NearestTall);
	}
}

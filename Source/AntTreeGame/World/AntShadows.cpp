#include "World/AntShadows.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Tree/TreeActor.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** Vertices round each ring, rings per disc (at a third, two thirds and the rim), and the disc's vertex and index counts. */
	constexpr int32 Segments = 16;
	constexpr int32 DiscRings = 3;
	constexpr int32 PerDisc = 1 + DiscRings * Segments;
	constexpr int32 TrisPerDisc = Segments + 2 * (DiscRings - 1) * Segments;
	constexpr int32 Block = 16;

	float SmoothStep01(float A, float B, float X)
	{
		if (B <= A) return X >= B ? 1.f : 0.f;
		return FMath::SmoothStep(A, B, X);
	}

	FVector PerpendicularTo(const FVector& N)
	{
		const FVector Ref = FMath::Abs(N.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector;
		return FVector::CrossProduct(Ref, N).GetSafeNormal();
	}
}

AAntShadows::AAntShadows()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // after the ants have moved this frame
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Discs"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Mesh->bUseAsyncCooking = false;
	// Drawn before the other translucent things at the same distance (the trail ribbons stay on top of the discs).
	Mesh->TranslucencySortPriority = -1;
	// M_Exposure: unlit translucent, vertex colour and alpha times a soft disc from UV (full at UV 0).
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Soft(TEXT("/Game/Leafline/Materials/M_Exposure.M_Exposure"));
	if (Soft.Succeeded()) SoftMaterial = Soft.Object;
}

void AAntShadows::BeginPlay()
{
	Super::BeginPlay();
	// The disc's own material once main has built it (Modulate, docs/tech.md "Contact shadow"); M_Exposure until then.
	if (UMaterialInterface* Own = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Leafline/Materials/M_ContactShadow.M_ContactShadow"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		SoftMaterial = Own;
		bOwnMaterial = true;
	}
	UE_LOG(LogLeafline, Log, TEXT("AntShadow: material %s"), SoftMaterial ? *SoftMaterial->GetName() : TEXT("none (nothing drawn)"));
}

AAntShadows* AAntShadows::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<AAntShadows> It(const_cast<UWorld*>(World)); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void AAntShadows::HideAll()
{
	if (bHidden) return;
	Mesh->ClearAllMeshSections();
	Capacity = 0;
	States.Reset();
	LastDrawn = 0;
	bHidden = true;
}

void AAntShadows::EnsureCapacity(int32 Discs)
{
	const int32 Want = FMath::Max(Block, ((Discs + Block - 1) / Block) * Block);
	if (Want <= Capacity) return;
	Capacity = Want;
	Verts.SetNumZeroed(Capacity * PerDisc);
	Colors.SetNumZeroed(Capacity * PerDisc);
	TArray<int32> Tris;
	Tris.Reserve(Capacity * TrisPerDisc * 3);
	for (int32 d = 0; d < Capacity; ++d)
	{
		const int32 B = d * PerDisc;
		auto Ring = [B](int32 r, int32 k) { return B + 1 + r * Segments + (k % Segments); };
		// The disc's frame is (forward, N x forward, N): ring k then k+1 turns toward the viewer looking down N, and UE's
		// front faces have (b - a) x (c - a) pointing away from the viewer (as ExposureOverlay), so k+1 comes first.
		for (int32 k = 0; k < Segments; ++k) Tris.Append({ B, Ring(0, k + 1), Ring(0, k) });
		// Between rings: (along the ring) x (outward) also points away from the viewer.
		for (int32 r = 0; r + 1 < DiscRings; ++r)
		{
			for (int32 k = 0; k < Segments; ++k)
			{
				Tris.Append({ Ring(r, k), Ring(r, k + 1), Ring(r + 1, k) });
				Tris.Append({ Ring(r, k + 1), Ring(r + 1, k + 1), Ring(r + 1, k) });
			}
		}
	}
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, Capacity * PerDisc);
	TArray<FVector2D> UV;
	UV.Init(FVector2D::ZeroVector, Capacity * PerDisc);
	Mesh->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UV, {}, {}, {}, Colors, {}, false, false);
	if (SoftMaterial) Mesh->SetMaterial(0, SoftMaterial);
	UE_LOG(LogLeafline, Log, TEXT("AntShadow: capacity %d discs (%d vertices, %d triangles)"), Capacity, Capacity * PerDisc, Capacity * TrisPerDisc);
}

void AAntShadows::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const FAntShadowTuning& T = Tuning;
	if (!T.bAntShadow || !SoftMaterial)
	{
		HideAll();
		return;
	}
	const double Start = FPlatformTime::Seconds();
	UWorld* World = GetWorld();
	const ATreeActor* Tree = ATreeActor::Get(this);
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const FVector Cam = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const float Dt = FMath::Min(DeltaTime, 0.1f);

	// The ring profile: radius fraction and alpha fraction per ring (the centre is full).
	const float RingR[DiscRings] = { 1.f / 3.f, 2.f / 3.f, 1.f };
	const float RingA[DiscRings] = { T.InnerAlpha, T.MidAlpha, 0.f };
	FVector2D DiscRim[Segments];
	for (int32 k = 0; k < Segments; ++k)
	{
		const float A = 2.f * PI * k / Segments;
		DiscRim[k] = FVector2D(FMath::Cos(A), FMath::Sin(A));
	}

	int32 Drawn = 0, Ants = 0;
	FVector Park = FVector::ZeroVector;
	bool bParkSet = false;
	for (TActorIterator<AAntPawn> It(World); It; ++It)
	{
		AAntPawn* Ant = *It;
		const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
		if (!M) continue;
		++Ants;
		FAntState& S = States.FindOrAdd(Ant);
		const bool bFalling = M->GetState() == EAntState::Falling;
		const double RideH = M->Tuning.RideHeight;

		// Where the disc lies: the surface under the ant (on a junction's skirt where the ant is drawn on one), or for a
		// falling ant the ground straight below, faded with the height.
		FVector Surf, N;
		float HeightFade = 1.f, Grow = 1.f;
		bool bLifted = false;
		if (bFalling)
		{
			const FVector P = M->GetSurfacePosition();
			const double GroundZ = Tree ? Tree->GetField().GroundZ : 0.0;
			const float H = float(P.Z - GroundZ - RideH);
			Surf = FVector(P.X, P.Y, GroundZ);
			N = FVector::UpVector;
			HeightFade = 1.f - SmoothStep01(T.FadeStart, T.FadeEnd, H);
			Grow = 1.f + T.GrowWithHeight * FMath::Clamp(H / FMath::Max(T.FadeEnd, 1.f), 0.f, 1.f);
		}
		else
		{
			const FVector Shown = M->GetShownPosition();
			bLifted = !Shown.Equals(M->GetSurfacePosition(), 0.01);
			N = (bLifted ? M->GetShownUp() : M->GetSurfaceNormal()).GetSafeNormal();
			if (N.IsNearlyZero()) N = FVector::UpVector;
			Surf = Shown - N * RideH;
		}

		const bool bWant = !Ant->IsHidden() && !Ant->IsVanishing() && HeightFade > 0.f
			&& FVector::DistSquared(Cam, Surf) < FMath::Square((double)T.MaxDistance);
		const float Rate = FMath::Max(T.FadeRate, 0.1f) * Dt;
		S.Shown = bWant ? FMath::Min(1.f, S.Shown + Rate) : FMath::Max(0.f, S.Shown - Rate);

		// The body's frame on the surface.
		FVector Fwd = FVector::VectorPlaneProject(M->GetBodyForward(), N).GetSafeNormal();
		if (Fwd.IsNearlyZero()) Fwd = PerpendicularTo(N);
		const FVector Right = FVector::CrossProduct(N, Fwd);
		const float HalfL = 0.5f * T.Length * Grow, HalfW = 0.5f * T.Width * Grow;
		const FVector Centre2 = Fwd * (T.CentreShift * Grow);

		// On a branch: wrap round its axis (nearest centreline sample of the branch the ant is on, searched near last
		// frame's sample when the branch has not changed).
		bool bWrap = false;
		FVector AxisDir = FVector::ZeroVector, Radial = N, Across = Right, AxisPoint = Surf;
		double R = 0.0;
		float ThinFade = 1.f;
		const int32 Branch = (bFalling || bLifted) ? INDEX_NONE : M->GetCurrentBranch();
		if (Tree && Branch != INDEX_NONE && Tree->GetSkeleton().Branches.IsValidIndex(Branch))
		{
			const TArray<FVector>& Smp = Tree->GetSkeleton().Branches[Branch].Samples;
			if (Smp.Num() >= 2)
			{
				int32 Lo = 0, Hi = Smp.Num() - 1;
				if (S.Branch == Branch && Smp.IsValidIndex(S.Sample))
				{
					Lo = FMath::Max(0, S.Sample - 6);
					Hi = FMath::Min(Smp.Num() - 1, S.Sample + 6);
				}
				int32 Best = Lo;
				double BestD = TNumericLimits<double>::Max();
				for (int32 i = Lo; i <= Hi; ++i)
				{
					const double D2 = FVector::DistSquared(Surf, Smp[i]);
					if (D2 < BestD) { BestD = D2; Best = i; }
				}
				S.Branch = Branch;
				S.Sample = Best;
				const int32 I0 = Best + 1 < Smp.Num() ? Best : Best - 1;
				AxisDir = (Smp[I0 + 1] - Smp[I0]).GetSafeNormal();
				const FVector Rel = Surf - Smp[Best];
				const FVector Perp = Rel - AxisDir * FVector::DotProduct(Rel, AxisDir);
				R = Perp.Size();
				if (!AxisDir.IsNearlyZero() && R > 0.5 && R < T.FlatRadius)
				{
					bWrap = true;
					Radial = Perp / R;
					Across = FVector::CrossProduct(AxisDir, Radial);
					AxisPoint = Surf - Radial * R;
					ThinFade = FMath::Lerp(T.ThinAlpha, 1.f, SmoothStep01(T.ThinRadiusMin, T.ThinRadius, (float)R));
				}
			}
		}
		else
		{
			S.Branch = INDEX_NONE;
		}

		const float CentreA = T.Alpha * S.Shown * HeightFade * ThinFade;
		if (CentreA < 0.003f) continue;
		EnsureCapacity(Drawn + 1);

		// Narrow the disc across the branch where it would wrap further than WrapAngle.
		float AcrossScale = 1.f;
		if (bWrap)
		{
			const double FR = FMath::Abs(FVector::DotProduct(Fwd, Across)), RR = FMath::Abs(FVector::DotProduct(Right, Across));
			const double Extent = FMath::Sqrt(FMath::Square(HalfL * FR) + FMath::Square(HalfW * RR)) + FMath::Abs(T.CentreShift) * FR;
			const double MaxArc = T.WrapAngle * R;
			if (Extent > MaxArc) AcrossScale = float(MaxArc / Extent);
		}
		auto Place = [&](const FVector& Offset) -> FVector
		{
			if (!bWrap) return Surf + N * T.Lift + Offset;
			const double A = FVector::DotProduct(Offset, AxisDir);
			const double C = FVector::DotProduct(Offset, Across) * AcrossScale;
			const double Theta = C / R;
			return AxisPoint + AxisDir * A + (Radial * FMath::Cos(Theta) + Across * FMath::Sin(Theta)) * (R + T.Lift);
		};

		const int32 B = Drawn * PerDisc;
		FLinearColor C = T.Color;
		C.A = CentreA;
		Verts[B] = Place(Centre2);
		Colors[B] = C;
		for (int32 r = 0; r < DiscRings; ++r)
		{
			FLinearColor RC = T.Color;
			RC.A = CentreA * RingA[r];
			for (int32 k = 0; k < Segments; ++k)
			{
				const FVector Off = Centre2 + Fwd * (DiscRim[k].X * HalfL * RingR[r]) + Right * (DiscRim[k].Y * HalfW * RingR[r]);
				Verts[B + 1 + r * Segments + k] = Place(Off);
				Colors[B + 1 + r * Segments + k] = RC;
			}
		}
		if (!bParkSet)
		{
			Park = Verts[B];
			bParkSet = true;
		}
		++Drawn;
	}

	// Forget ants that are gone.
	for (auto SIt = States.CreateIterator(); SIt; ++SIt)
	{
		if (!SIt.Key().IsValid()) SIt.RemoveCurrent();
	}

	if (Drawn == 0 && Capacity == 0)
	{
		LastDrawn = 0;
		LastAnts = Ants;
		return;
	}
	EnsureCapacity(Drawn);
	// Unused discs collapse to a point on a drawn one (so the bounds stay tight), alpha 0.
	for (int32 i = Drawn * PerDisc; i < Capacity * PerDisc; ++i)
	{
		Verts[i] = Park;
		Colors[i] = FLinearColor::Transparent;
	}
	Mesh->UpdateMeshSection_LinearColor(0, Verts, {}, {}, {}, {}, {}, Colors, {}, false);
	Mesh->SetVisibility(Drawn > 0);
	bHidden = false;
	LastDrawn = Drawn;
	LastAnts = Ants;

	// Cost: the mean and worst of this update over each second; a line every 30 s while it is on.
	const double Us = (FPlatformTime::Seconds() - Start) * 1e6;
	CostSum += Us;
	CostMax = FMath::Max(CostMax, Us);
	++CostFrames;
	const double Now = World->GetRealTimeSeconds();
	if (Now - CostWindowStart >= 1.0)
	{
		LastMeanUs = CostFrames > 0 ? CostSum / CostFrames : 0.0;
		LastMaxUs = CostMax;
		static double LastLog = -1e9;
		if (Now - LastLog >= 30.0)
		{
			LastLog = Now;
			LogInfo();
		}
		CostSum = 0.0;
		CostMax = 0.0;
		CostFrames = 0;
		CostWindowStart = Now;
	}
}

void AAntShadows::LogInfo() const
{
	UE_LOG(LogLeafline, Log, TEXT("AntShadow: %s, %d discs drawn for %d ants, capacity %d (%d vertices), update %.1f us mean, %.1f us max over the last second"),
		Tuning.bAntShadow ? TEXT("on") : TEXT("off"), LastDrawn, LastAnts, Capacity, Capacity * PerDisc, LastMeanUs, LastMaxUs);
}

namespace
{
	FAutoConsoleCommandWithWorldAndArgs CmdAntShadow(
		TEXT("Leaf.AntShadow"),
		TEXT("Leaf.AntShadow [0|1|info]: the L3 contact shadow, a soft dark disc on the bark under every ant (1) or none (0, default); no argument toggles; info logs the discs drawn and the update's cost."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AAntShadows* Shadows = AAntShadows::Get(World);
			if (!Shadows)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.AntShadow: no AAntShadows in this world"));
				return;
			}
			if (Args.Num() > 0 && Args[0].Equals(TEXT("info"), ESearchCase::IgnoreCase))
			{
				Shadows->LogInfo();
				return;
			}
			Shadows->Tuning.bAntShadow = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !Shadows->Tuning.bAntShadow;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.AntShadow: %s"), Shadows->Tuning.bAntShadow ? TEXT("on") : TEXT("off"));
		}));
}

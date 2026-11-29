#include "World/DayDirector.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "World/FlySystem.h"
#include "Ant/AntMovementComponent.h"
#include "Tree/TreeActor.h"
#include "Colony/TrailNetwork.h"
#include "Colony/NestActor.h"
#include "World/WindSystem.h"
#include "Audio/LeafSound.h"
#include "Engine/DirectionalLight.h"
#include "Components/LightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "Game/LeaflineGameInstance.h"
#include "Game/LeaflinePlayerController.h"
#include "Colony/LineSystem.h"
#include "World/BirdSystem.h"
#include "Ant/AntCamera.h"
#include "World/BirdSystem.h"

namespace
{
	ULeaflineGameInstance* Colony(const AActor* A)
	{
		return A ? Cast<ULeaflineGameInstance>(A->GetGameInstance()) : nullptr;
	}

	/** Leaf.FrameLog 1: where the send-home's work (the walk home and the line, short routes included) lands in frames. */
	int32 GFrameLogOn = 0;
	FAutoConsoleVariableRef CVarFrameLog(TEXT("Leaf.FrameLog"), GFrameLogOn,
		TEXT("Leaf.FrameLog 0|1: logs every frame over 25 ms (with the hand-off's time left, if one is pending), the send-home's own work in ms and its frame, and the frame the next worker takes control in."));
	double GFrameLogSendAt = -1.0;
}

ADayDirector::ADayDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	WorkerClass = AAntPawn::StaticClass();
}

ADayDirector* ADayDirector::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<ADayDirector> It(const_cast<UWorld*>(World)); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void ADayDirector::Init(ATreeActor* InTree, ATrailNetwork* InTrails, ANestActor* InNest, AWindSystem* InWind, ALineSystem* InLines)
{
	Lines = InLines;
	Wind = InWind;
	Tree = InTree;
	Trails = InTrails;
	Nest = InNest;
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		Sun = *It;
		break;
	}
	if (Sun.IsValid())
	{
		SunYaw = Sun->GetActorRotation().Yaw;
		if (ULightComponent* Light = Sun->GetLightComponent()) Light->SetMobility(EComponentMobility::Movable);
	}
	ApplyLook();
}

void ADayDirector::ApplyLook()
{
	UWorld* World = GetWorld();
	if (!World) return;
	const FLookTuning& L = Look;
	if (Sun.IsValid())
	{
		if (UDirectionalLightComponent* S = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			S->SetIntensity(L.SunIntensity);
			S->bUseTemperature = true;
			S->SetLightSourceAngle(L.SunSourceAngle);
			S->SetEnableLightShaftBloom(L.ShaftBloomScale > 0.f);
			S->SetBloomScale(L.ShaftBloomScale);
			S->SetBloomThreshold(L.ShaftBloomThreshold);
			S->SetVolumetricScatteringIntensity(L.SunVolumetricScattering);
			SunTemperatureApplied = 0.f; // UpdateSun sets it for the current shift
		}
	}
	if (Tree) Tree->SetGroveShadows(L.bGroveShadows);
	if (Tree) Tree->SetLeafMaterial2(L.bLeafMaterial2);
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		for (UActorComponent* C : It->GetComponents())
		{
			if (USkyLightComponent* Sky = Cast<USkyLightComponent>(C))
			{
				Sky->SetIntensity(L.SkyLightIntensity);
				Sky->SetLightColor(L.SkyLightColor);
			}
			else if (USkyAtmosphereComponent* Atmo = Cast<USkyAtmosphereComponent>(C))
			{
				Atmo->SetAerialPespectiveViewDistanceScale(L.AerialPerspectiveScale);
				Atmo->SetMieScatteringScale(L.MieScatteringScale);
				Atmo->SetMieAnisotropy(L.MieAnisotropy);
			}
			else if (UExponentialHeightFogComponent* Fog = Cast<UExponentialHeightFogComponent>(C))
			{
				Fog->SetFogDensity(L.FogDensity);
				Fog->SetFogHeightFalloff(L.FogHeightFalloff);
				Fog->SetStartDistance(L.FogStartDistance);
				Fog->SetDirectionalInscatteringColor(L.FogSunGlowColor);
				Fog->SetDirectionalInscatteringExponent(L.FogSunGlowExponent);
				Fog->SetVolumetricFog(L.bVolumetricFog);
				Fog->SetVolumetricFogExtinctionScale(L.VolumetricFogExtinction);
				Fog->SetVolumetricFogDistance(L.VolumetricFogDistance);
				Fog->SetVolumetricFogScatteringDistribution(L.VolumetricFogScattering);
				Fog->SetVolumetricFogStartDistance(L.VolumetricFogStartDistance);
				Fog->SetVolumetricFogNearFadeInDistance(L.VolumetricFogNearFadeIn);
				Fog->SetSkyAtmosphereAmbientContributionColorScale(L.FogSkyTint);
				Fog->SetSecondFogDensity(L.GroundHazeDensity);
				Fog->SetSecondFogHeightFalloff(L.GroundHazeFalloff);
				Fog->SetSecondFogHeightOffset(L.GroundHazeHeightOffset);
				if (L.FogBaseHeight > -100000.f)
				{
					FVector P = It->GetActorLocation();
					P.Z = L.FogBaseHeight;
					Fog->SetMobility(EComponentMobility::Movable);
					It->SetActorLocation(P);
				}
			}
		}
	}
}

int32 ADayDirector::NumWaiting() const
{
	int32 N = 0;
	for (const FWorker& W : Roster) N += W.State == EWorkerState::Waiting ? 1 : 0;
	return N;
}

int32 ADayDirector::FindWorker(const AAntPawn* Ant) const
{
	for (int32 i = 0; i < Roster.Num(); ++i)
	{
		if (Roster[i].Pawn.Get() == Ant) return i;
	}
	return INDEX_NONE;
}

void ADayDirector::SetOneTree(bool bOn)
{
	PendingOneTree = bOn ? 1 : 0;
	UE_LOG(LogLeafline, Log, TEXT("One tree per stage %s (from the next day)"), bOn ? TEXT("on") : TEXT("off"));
}

FString ADayDirector::GetMoveCardText() const
{
	return FString::Printf(TEXT("The colony moves to %s"), *TreeName);
}

float ADayDirector::GetLowestLeafyHeight() const
{
	if (!Tree) return 3000.f;
	const float FromParams = FMath::Max(Tree->Params.LowestLeafyHeight, Tree->Params.LimbStartHeight);
	if (!Tuning.bOneTree) return FromParams;
	// One tree per stage: the sparse low zone puts the first leaves well above LowestLeafyHeight, so this is the lowest leaf
	// that can still be cut, found once per grown tree (seed and leaf count).
	static int32 CachedSeed = -1;
	static int32 CachedCount = -1;
	static float CachedZ = 0.f;
	const FLeafSet& Leaves = Tree->GetLeaves();
	if (CachedSeed != Tree->GetSeed() || CachedCount != Leaves.Num())
	{
		float Z = TNumericLimits<float>::Max();
		for (int32 i = 0; i < Leaves.Num(); ++i)
		{
			if (Leaves.Get(i).CanCut()) Z = FMath::Min(Z, (float)Leaves.Get(i).Base.Z);
		}
		CachedZ = Z < TNumericLimits<float>::Max() ? Z : FromParams;
		CachedSeed = Tree->GetSeed();
		CachedCount = Leaves.Num();
	}
	return CachedZ;
}

bool ADayDirector::IsMoveDue() const
{
	const ULeaflineGameInstance* GI = Colony(this);
	return Tuning.bOneTree && GI && GI->GetStage() > Stage;
}

void ADayDirector::DebugMoveNow()
{
	if (!Tuning.bOneTree)
	{
		UE_LOG(LogLeafline, Warning, TEXT("Leaf.Move: one tree per stage is off (Leaf.OneTree 1)"));
		return;
	}
	ULeaflineGameInstance* GI = Colony(this);
	if (GI && GI->GetStage() > Stage)
	{
		// A milestone move is already scheduled for tomorrow: take that one today instead of skipping a tree.
		GI->SetTree(GI->GetStage(), GI->GetTreeSeed(), Day);
	}
	else
	{
		bDebugMovePending = true;
	}
	UE_LOG(LogLeafline, Log, TEXT("Leaf.Move: day %d restarts on tree %d"), Day, Stage + 2);
	StartDay(Day);
	if (bMovedToday) Phase = EDayPhase::Move;
}

namespace
{
	/** The tree shapes, in the order the colony meets them: the old giant, a spreading giant, a tall spire, a leaning elder. */
	FTreeParams ShapeParams(const FTreeParams& Base, int32 Shape, FString& OutName)
	{
		FTreeParams P = Base;
		switch (Shape)
		{
		case 1:
			OutName = TEXT("a spreading giant");
			P.TrunkHeight *= 0.8f;
			P.TrunkRadius *= 1.1f;
			P.NumLimbs = 18;
			P.LimbLengthMax *= 1.45f;
			P.LimbLengthMin *= 1.3f;
			P.LimbPitchMinDeg = 4.f;
			P.LimbPitchMaxDeg = 26.f;
			break;
		case 2:
			OutName = TEXT("a tall spire");
			P.TrunkHeight *= 1.2f;
			P.TrunkRadius *= 0.85f;
			P.NumLimbs = 28;
			P.LimbLengthMax *= 0.65f;
			P.LimbLengthMin *= 0.8f;
			P.LimbPitchMinDeg = 28.f;
			P.LimbPitchMaxDeg = 58.f;
			break;
		case 3:
			OutName = TEXT("a leaning elder");
			P.TrunkLeanDeg = 9.f;
			P.TrunkWobble = 0.09f;
			P.FlareMul = 1.05f;
			P.NumRoots = 6;
			P.RootLength *= 1.3f;
			P.LimbPitchMinDeg = 8.f;
			P.LimbPitchMaxDeg = 36.f;
			break;
		default:
			OutName = TEXT("the old giant");
			break;
		}
		return P;
	}

	/** Stage the colony's milestones put it in (one tree on): it moves at the second and the third. */
	int32 StageForMilestones(int32 Reached)
	{
		return Reached >= 3 ? 2 : (Reached >= 2 ? 1 : 0);
	}
}

const FStageTuning& ADayDirector::GetStageTuning(int32 InStage) const
{
	static const FStageTuning Default;
	if (Tuning.Stages.Num() == 0) return Default;
	return Tuning.Stages[FMath::Clamp(InStage, 0, Tuning.Stages.Num() - 1)];
}

int32 ADayDirector::SeedForStage(int32 InStage) const
{
	// Never 0: a stored seed of 0 means "no tree yet".
	return 1 + (int32)((HashCombine(GetTypeHash(Tuning.BaseSeed), GetTypeHash(InStage * 7919 + 4242)) & 0x7fffffff) % 999999);
}

void ADayDirector::StartDay(int32 InDay, int32 SeedOverride)
{
	if (!Tree || !Trails || !Nest) return;
	const double StartTime = FPlatformTime::Seconds();
	const bool bFromNest = Phase == EDayPhase::Nest;
	Day = FMath::Max(1, InDay);
	// Short routes are read once a day: lines, walks home, the cut's spot in the walk and the route trails all follow
	// today's setting, whatever Leaf.Tune does until tomorrow.
	if (bShortLinesToday != Tuning.bShortLines) UE_LOG(LogLeafline, Log, TEXT("Short routes %s from today"), Tuning.bShortLines ? TEXT("on") : TEXT("off"));
	bShortLinesToday = Tuning.bShortLines;

	for (FWorker& W : Roster)
	{
		if (W.Pawn.IsValid()) W.Pawn->Destroy();
	}
	Roster.Reset();
	ULeaflineGameInstance* GI = Colony(this);
	Roster.SetNum(FMath::Max(1, GI ? GI->GetWorkersPerDay(Tuning.WorkersPerDay) : Tuning.WorkersPerDay));
	if (GI) GI->SetDay(Day);
	// The day's modes are latched now: milestone sets, the save at day end and the stage choice below all use them.
	if (PendingOneTree >= 0)
	{
		const bool bWasOn = Tuning.bOneTree;
		Tuning.bOneTree = PendingOneTree != 0;
		PendingOneTree = -1;
		// Leaving one tree per stage forgets the kept tree, so turning it on again later starts a fresh one for the stage
		// (not an old tree with a stale day count).
		if (bWasOn && !Tuning.bOneTree && GI) GI->ClearTreeState();
	}
	if (GI) GI->SetOneTree(Tuning.bOneTree);
	if (GI) GI->SetRecruitsEnabled(Tuning.bRecruits);

	if (!bHaveBaseTreeParams)
	{
		BaseTreeParams = Tree->Params;
		bHaveBaseTreeParams = true;
	}
	bool bGrew = false;
	bMovedToday = false;
	if (!Tuning.bOneTree)
	{
		// A new tree every day. Each day's tree has a character: day 1 is the classic shape, later days take turns being
		// broad and spreading, tall and narrow, or leaning with more roots. Every tree also has one broken limb low down.
		Seed = SeedOverride >= 0 ? SeedOverride : (int32)((HashCombine(GetTypeHash(Tuning.BaseSeed), GetTypeHash(Day)) & 0x7fffffff) % 1000000);
		Trails->ClearAll();
		// A kept tree from earlier one-tree days is forgotten, so turning the flag on later starts a fresh tree.
		if (GI && GI->GetTreeSeed() != 0) GI->ClearTreeState();
		const int32 Shape = Tuning.TreeShapeOverride >= 0 ? Tuning.TreeShapeOverride % 4 : (Day <= 1 ? 0 : 1 + (Day - 2) % 3);
		FTreeParams P = ShapeParams(BaseTreeParams, Shape, TreeName);
		P.LowestLeafyHeight = Tuning.LeafyHeightDay1 + (Day - 1) * Tuning.LeafyHeightPerDay;
		P.RichnessHeightScale = Tuning.RichnessHeightScale;
		Tree->Params = P;
		Tree->Grow(Seed);
		bGrew = true;
		GrownTreeSeed = -1;
		GrownStage = -1;
		Stage = 0;
		StageStartDay = Day;
		if (Wind) Wind->StartDay(Day, Seed);
	}
	else
	{
		// One tree per stage: the save names the stage and its tree. Seed 0 means none yet (a fresh colony, or a save from
		// before this change): it starts on a fresh tree for the stage its milestones put it in.
		Stage = GI ? GI->GetStage() : Stage;
		int32 TreeSeed = GI ? GI->GetTreeSeed() : GrownTreeSeed;
		StageStartDay = GI ? GI->GetStageStartDay() : StageStartDay;
		const bool bExplicitMove = bDebugMovePending;
		if (bDebugMovePending)
		{
			bDebugMovePending = false;
			++Stage;
			TreeSeed = 0;
		}
		if (SeedOverride >= 0)
		{
			TreeSeed = SeedOverride;
			if (GI) GI->SetTree(Stage, TreeSeed, Day);
			StageStartDay = Day;
			GrownTreeSeed = -1;
		}
		if (TreeSeed <= 0)
		{
			if (GI && !bExplicitMove) Stage = FMath::Max(Stage, StageForMilestones(GI->GetReachedMilestoneCount()));
			TreeSeed = SeedForStage(Stage);
			StageStartDay = Day;
			if (GI) GI->SetTree(Stage, TreeSeed, Day); // written with the day's haul at day end
		}
		Seed = TreeSeed;
		bMovedToday = Stage > 0 && Day == StageStartDay;

		const FStageTuning& ST = GetStageTuning(Stage);
		const int32 Shape = Tuning.TreeShapeOverride >= 0 ? Tuning.TreeShapeOverride % 4 : Stage % 4;
		FTreeParams P = ShapeParams(BaseTreeParams, Shape, TreeName);
		P.TrunkHeight *= ST.TreeHeightMul;
		P.LowestLeafyHeight = ST.LowestLeafyHeight;
		P.RichnessMul = ST.RichnessMul;
		P.RichnessHeightScale = Tuning.RichnessHeightScale;
		P.SparseSpacingMul = ST.SparseSpacingMul;
		P.SparseBlendHeight = ST.SparseBlendHeight;
		P.SparseTwigDrop = ST.SparseTwigDrop;
		if (GrownTreeSeed != TreeSeed || GrownStage != Stage || (GI && GrownGeneration != GI->GetTreeGeneration()))
		{
			Tree->Params = P;
			const bool bSaved = GI && GI->GetTreeSeed() == TreeSeed && GI->GetSavedBites().Num() > 0;
			if (bSaved) Tree->GrowWithBites(TreeSeed, GI->GetSavedBites(), GI->GetSavedLeafCount());
			else Tree->Grow(TreeSeed);
			GrownTreeSeed = TreeSeed;
			GrownStage = Stage;
			GrownGeneration = GI ? GI->GetTreeGeneration() : -1;
			bGrew = true;
		}
		// Yesterday's routes stay one more day, faint and ridable; a move drops them (SetTree).
		if (GI && GI->GetYesterdayDay() == Day - 1 && GI->GetYesterdayTrails().Num() > 0) Trails->LoadYesterday(GI->GetYesterdayTrails(), bShortLinesToday);
		else Trails->ClearAll();
		if (Wind)
		{
			// The wind changes direction every day; within a stage only its strength rises, a little each day.
			const int32 WindSeed = (int32)((HashCombine(GetTypeHash(TreeSeed), GetTypeHash(Day)) & 0x7fffffff) % 1000000);
			const float Scale = ST.GustMul * (1.f + Tuning.GustPerDayOnTree * (GetDayOnTree() - 1));
			// The direction turns 70 to 290 degrees from the day before, so the sheltered side always moves. Rebuilt from
			// the tree's first day, so it does not depend on the session.
			float Yaw = FRandomStream(TreeSeed * 13 + 5).FRandRange(0.f, 360.f);
			for (int32 d = StageStartDay + 1; d <= Day; ++d)
			{
				Yaw += FRandomStream((int32)((HashCombine(GetTypeHash(TreeSeed), GetTypeHash(d * 31 + 7)) & 0x7fffffff))).FRandRange(70.f, 290.f);
			}
			Wind->StartDay(Day, WindSeed, Scale, GetDayOnTree(), FMath::Fmod(Yaw, 360.f));
		}
	}
	if (bGrew)
	{
		Nest->SetActorTransform(Tree->GetNestTransform(0));
		Nest->SetMoundSize(Tree->Params.NestMoundRadius, Tree->Params.NestMoundHeight);
	}
	PendingPossess = 0.f;
	bSkippingHarvest = false;
	HarvestView = 0;
	if (Lines) Lines->StartDay();
	if (ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(Player.Get()))
	{
		if (AAntCamera* Cam = PC->GetAntCamera()) Cam->SetOverview(false);
	}

	Stats = FDayStats();
	Stats.Day = Day;
	CutZSum = 0.0;
	CutCount = 0;
	CutZMin = 0.f;
	Phase = EDayPhase::Shift;
	ShiftsStarted = 0;
	Current = INDEX_NONE;
	if (Tuning.bOneTree)
	{
		UE_LOG(LogLeafline, Log, TEXT("Day %d starts: tree %d (%s, seed %d), day %d on this tree, %s in %.0f ms, %d workers, lowest leafy branch at %.0f m, %d pieces left, %d yesterday's routes"),
			Day, Stage + 1, *TreeName, Seed, GetDayOnTree(), bGrew ? TEXT("grown") : TEXT("kept"), (FPlatformTime::Seconds() - StartTime) * 1000.0,
			Roster.Num(), Tree->Params.LowestLeafyHeight / 100.f, Tree->CountPiecesLeft(), Trails->NumYesterdayPaths());
	}
	else
	{
		UE_LOG(LogLeafline, Log, TEXT("Day %d starts: seed %d, %s, %d workers, lowest leafy branch at %.0f m"),
			Day, Seed, *TreeName, Roster.Num(), Tree->Params.LowestLeafyHeight / 100.f);
	}
	PossessNext();
	UpdateSun(0.f, true);
	// A day on a new tree opens with the move card (after the title at launch, see MenuConfirm).
	if (bMovedToday && bFromNest)
	{
		Phase = EDayPhase::Move;
		UE_LOG(LogLeafline, Log, TEXT("Move card: %s"), *GetMoveCardText());
	}
}

AAntPawn* ADayDirector::SpawnWorker(int32 Index)
{
	const FTransform NestXf = Tree->GetNestTransform(0);
	FTransform SpawnXf = NestXf;
	SpawnXf.AddToTranslation(FVector(0.0, 0.0, 40.0));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	AAntPawn* Ant = GetWorld()->SpawnActor<AAntPawn>(WorkerClass ? *WorkerClass : AAntPawn::StaticClass(), SpawnXf, Params);
	if (!Ant) return nullptr;
	Ant->SetWorker(Index, Trails->StartPath(NestXf.GetLocation(), FVector::UpVector));
	// Ants tick after the line system, so one handed over to its fixed clock in a frame was not also moved by its
	// own tick earlier in that frame.
	if (Lines)
	{
		Ant->AddTickPrerequisiteActor(Lines);
		if (Ant->GetAntMovement()) Ant->GetAntMovement()->AddTickPrerequisiteActor(Lines);
	}
	if (ULeaflineGameInstance* GI = Colony(this)) GI->ApplyUpgradesToAnt(Ant);
	Roster[Index].Pawn = Ant;
	return Ant;
}

void ADayDirector::PossessNext()
{
	APlayerController* PC = Player.Get();
	// Shift to any ant: an ant the player left standing on the tree (to take over another) is picked up again before a new
	// worker leaves the nest, so sending the taken-over one on returns to the climb that was under way.
	if (Tuning.bShiftToReturning)
	{
		for (int32 i = 0; i < Roster.Num(); ++i)
		{
			AAntPawn* Idle = Roster[i].Pawn.Get();
			if (Roster[i].State == EWorkerState::Out && Idle && !Idle->IsPlayerControlled() && !Idle->IsVanishing())
			{
				Current = i;
				if (PC) PC->Possess(Idle);
				UE_LOG(LogLeafline, Log, TEXT("Back to worker %d, still out where it was left"), i);
				return;
			}
		}
	}
	for (int32 i = 0; i < Roster.Num(); ++i)
	{
		if (Roster[i].State != EWorkerState::Waiting) continue;
		AAntPawn* Ant = SpawnWorker(i);
		if (!Ant) continue;
		Roster[i].State = EWorkerState::Out;
		Current = i;
		++ShiftsStarted;
		if (ShiftsStarted > 1) LeafSound::Play(this, TEXT("shift_whoosh"), 0.5f);
		if (PC) PC->Possess(Ant);
		UE_LOG(LogLeafline, Log, TEXT("Shift %d of %d: worker %d leaves the nest"), ShiftsStarted, Roster.Num(), i);
		if (GFrameLogOn)
		{
			UE_LOG(LogLeafline, Log, TEXT("FrameLog: worker %d takes control in frame %llu (%.2f s after the last send-home)"), i,
				(unsigned long long)GFrameCounter, GFrameLogSendAt > 0.0 ? FPlatformTime::Seconds() - GFrameLogSendAt : -1.0);
		}
		return;
	}
	// A worker left standing when the player switched away must not be forgotten.
	for (int32 i = 0; i < Roster.Num(); ++i)
	{
		AAntPawn* Idle = Roster[i].Pawn.Get();
		if (Roster[i].State == EWorkerState::Out && Idle && !Idle->IsPlayerControlled())
		{
			Current = i;
			if (PC) PC->Possess(Idle);
			UE_LOG(LogLeafline, Log, TEXT("Back to worker %d, still out"), i);
			return;
		}
	}
	for (int32 i = 0; i < Roster.Num(); ++i)
	{
		const EWorkerState St = Roster[i].State;
		if ((St == EWorkerState::Returning || St == EWorkerState::BlownOff) && Roster[i].Pawn.IsValid() && !Roster[i].Pawn->IsVanishing())
		{
			Current = i;
			if (PC) PC->Possess(Roster[i].Pawn.Get());
			UE_LOG(LogLeafline, Log, TEXT("No workers left in the nest: following worker %d home"), i);
			return;
		}
	}
	Current = INDEX_NONE;
}

void ADayDirector::SendHome(AAntPawn* Ant)
{
	if (Phase != EDayPhase::Shift || !Ant) return;
	const int32 i = FindWorker(Ant);
	if (i == INDEX_NONE || Roster[i].State != EWorkerState::Out || Ant->IsCutting()) return;
	const bool bSendOnEmpty = CanSendOnEmpty(Ant);
	// N2b: an ant holding a puffball carries no piece but may be sent home; the pod stays on the bark (ABirdSystem).
	const ABirdSystem* PodBird = ABirdSystem::Get(this);
	const bool bPodHolder = PodBird && PodBird->IsPuffShotOn() && PodBird->HasPod(Ant);
	if (Ant->Cut.bSendHomeNeedsFragment && !Ant->IsCarrying() && !bPodHolder)
	{
		// An empty worker can always end its trip at the nest, so a day without cuts can still finish.
		const bool bRealTrip = Trails && Ant->GetPathIndex() != INDEX_NONE && Trails->GetPoints(Ant->GetPathIndex()).Num() > 30;
		if (bRealTrip && Ant->GetAntMovement() && IsNearNest(Ant->GetAntMovement()->GetSurfacePosition()))
		{
			UE_LOG(LogLeafline, Log, TEXT("Worker %d ends its trip at the nest empty-handed"), i);
			OnAntReachedNest(Ant);
			return;
		}
		// Taken over on its way home (bShiftToReturning) and its piece put down for the bird: it goes on home empty.
		if (!bSendOnEmpty)
		{
			UE_LOG(LogLeafline, Log, TEXT("Send home ignored: worker %d carries nothing (walk to the nest and press it there)"), i);
			return;
		}
	}
	Roster[i].State = EWorkerState::Returning;
	const double WorkT0 = FPlatformTime::Seconds();
	Ant->StartReturn();
	if (Lines)
	{
		if (Ant->IsCarrying()) Lines->AddLine(Ant, false);
		// From now on it walks on the fixed sim clock, like the recruits: the harvest then runs the same at any speed.
		Lines->AddDrivenAnt(Ant);
	}
	if (GFrameLogOn)
	{
		GFrameLogSendAt = FPlatformTime::Seconds();
		UE_LOG(LogLeafline, Log, TEXT("FrameLog: send-home of worker %d: its work (walk home and line) took %.1f ms in frame %llu; the hand-off follows in 1.4 s"),
			i, (GFrameLogSendAt - WorkT0) * 1000.0, (unsigned long long)GFrameCounter);
	}
	LeafSound::Play(this, TEXT("send_home"), 0.6f);
	if (Roster[i].bTakenOver)
	{
		UE_LOG(LogLeafline, Log, TEXT("Worker %d sent on home %s from where it was taken over"), i,
			Ant->IsCarrying() ? *FString::Printf(TEXT("carrying %.1f"), Ant->GetCarriedMass()) : TEXT("empty-handed"));
	}
	else
	{
		UE_LOG(LogLeafline, Log, TEXT("Worker %d sent home carrying %.1f"), i, Ant->GetCarriedMass());
	}
	// Stay with it for a moment as it turns for home, so it is clear the worker is on its way; then the next comes out.
	PendingPossess = 1.4f;
	PendingFrom = Ant;
}

void ADayDirector::OnBlownOff(AAntPawn* Ant, EBlowOffCause Cause)
{
	const int32 i = FindWorker(Ant);
	if (i == INDEX_NONE) return;
	const EWorkerState Was = Roster[i].State;
	if (Was != EWorkerState::Out && Was != EWorkerState::Returning) return;
	if (Cause == EBlowOffCause::Flies)
	{
		// Flies made it let its piece go: it walks on home empty on its route (the roster entry stays as it is), and the
		// line laid at its send-home loses that piece. Not a fall: the day's "blown off" count is unchanged.
		if (Lines && (Was == EWorkerState::Returning || Roster[i].bTakenOver || Ant->HasHandLine())) Lines->OnScoutPieceResolved(i, false, 0.f);
		UE_LOG(LogLeafline, Log, TEXT("Worker %d lost its piece to flies (was %s); it walks on home empty-handed"), i, *UEnum::GetValueAsString(Was));
		return;
	}
	Roster[i].State = EWorkerState::BlownOff;
	Stats.BlownOff += 1;
	// A scout sent home with a piece started a line; that piece is now lost to the wind (also one taken over on the way, and
	// W1's prize carried by the player whose line started on the way).
	if (Lines && (Was == EWorkerState::Returning || Roster[i].bTakenOver || Ant->HasHandLine())) Lines->OnScoutPieceResolved(i, false, 0.f);
	if (Ant->HasHandLine()) UE_LOG(LogLeafline, Log, TEXT("Worker %d: its prize piece is lost; its line stays (the recruits are out)"), i);
	if (Lines) Lines->AddDrivenAnt(Ant);
	UE_LOG(LogLeafline, Log, TEXT("Worker %d blown off (was %s); it walks home empty-handed"), i, *UEnum::GetValueAsString(Was));
	// Let the player watch the fall for a moment before the next worker comes out.
	if (Ant->IsPlayerControlled() && Was == EWorkerState::Out)
	{
		PendingPossess = 2.5f;
		PendingFrom = Ant;
	}
}

void ADayDirector::OnAntReachedNest(AAntPawn* Ant)
{
	const int32 i = FindWorker(Ant);
	if (i == INDEX_NONE || Roster[i].State == EWorkerState::Home) return;
	if (Ant->IsCarrying())
	{
		const float Mass = Ant->GetCarriedValue();
		const bool bPrize = Ant->IsCarryingPrize();
		// Carried all the way home by the scout itself: that also lays a line (a sent-home scout laid it already).
		if (Lines && Roster[i].State == EWorkerState::Out) Lines->AddLine(Ant, true);
		CreditHaul(Mass, false);
		if (bPrize)
		{
			NotePrize(true);
			UE_LOG(LogLeafline, Log, TEXT("Worker %d home with a prize piece: %.1f (x%.1f of %.1f; %s)"), i, Mass, Ant->GetPrizeMultiplier(),
				Ant->GetCarriedValueMultiplier(false) * Ant->GetCarriedMass(),
				Roster[i].State == EWorkerState::Out ? TEXT("carried by the player") : TEXT("walked home on its own"));
		}
		if (Lines)
		{
			Lines->RecordDelivery(Nest ? Nest->GetActorLocation() : Ant->GetActorLocation(), Mass, INDEX_NONE, bPrize);
			Lines->OnScoutPieceResolved(i, true, Mass);
		}
		else
		{
			if (Nest) Nest->PlayDeposit(Mass);
			LeafSound::Play(this, TEXT("deposit"), 0.7f, FMath::Clamp(1.15f - 0.06f * Mass, 0.8f, 1.2f));
		}
		UE_LOG(LogLeafline, Log, TEXT("Worker %d home with %.1f (today %.1f from %d fragments)"), i, Mass, Stats.MassHauled, Stats.Fragments);
		// The piece stays on the ant for its last moment: it drops into the entrance as the ant goes in (DepositAndVanish).
	}
	else
	{
		UE_LOG(LogLeafline, Log, TEXT("Worker %d home empty-handed"), i);
	}
	Roster[i].State = EWorkerState::Home;
	Roster[i].HomeAtSim = Lines ? Lines->GetSimTime() : -1.0;
	Stats.TrailLaid = Trails ? Trails->DrawnLength() : 0.f;

	const bool bWasControlled = Ant->IsPlayerControlled();
	if (bWasControlled)
	{
		PossessNext();
		if (Ant->IsPlayerControlled() && Player.IsValid()) Player->UnPossess();
	}
	// The ant walks into the entrance and disappears, then destroys itself.
	Ant->DepositAndVanish(Nest ? Nest->GetActorLocation() + FVector(0.f, 0.f, 6.f) : Ant->GetActorLocation());
}

void ADayDirector::CreditHaul(float Mass, bool bByRecruit)
{
	Stats.MassHauled += Mass;
	Stats.Fragments += 1;
	Stats.LargestFragment = FMath::Max(Stats.LargestFragment, Mass);
	if (bByRecruit) Stats.RecruitPieces += 1;
	else Stats.ScoutMass += Mass;
	if (ULeaflineGameInstance* GI = Colony(this))
	{
		const int32 Before = GI->GetReachedMilestoneCount();
		GI->AddHaul(Mass);
		if (GI->GetReachedMilestoneCount() > Before)
		{
			if (GI->GetReachedMilestoneCount() >= LeaflineUpgrades::MilestoneCount) bEndCardPending = true;
			LeafSound::Play(this, TEXT("milestone"), 0.8f);
			UE_LOG(LogLeafline, Log, TEXT("Colony milestone %d reached (%.1f hauled in all)"), GI->GetReachedMilestoneCount(), GI->GetTotalHauled());
		}
	}
}

void ADayDirector::NotePrize(bool bHome)
{
	if (bHome) ++Stats.PrizeHome;
	else ++Stats.PrizeCut;
	UE_LOG(LogLeafline, Log, TEXT("Prize pieces today: %d home of %d cut"), Stats.PrizeHome, Stats.PrizeCut);
}

void ADayDirector::UpdateHandCarryLines(float DeltaTime)
{
	if (!CleanCut.bHandCarry || !Lines || Phase != EDayPhase::Shift) return;
	HandCarryTimer -= DeltaTime;
	if (HandCarryTimer > 0.f) return;
	HandCarryTimer = 0.1f;
	for (int32 i = 0; i < Roster.Num(); ++i)
	{
		AAntPawn* Ant = Roster[i].Pawn.Get();
		// The player's own laden scout with its prize, out (not sent home: a sent-home scout laid its line then).
		if (!Ant || Roster[i].State != EWorkerState::Out || Roster[i].bTakenOver || !Ant->IsPlayerControlled() || !Ant->IsCarryingPrize() ||
			Ant->IsCutting() || Ant->HasHandLine()) continue;
		Ant->UpdateHandCarryProgress();
		if (Ant->GetHandCarryProgress() < CleanCut.HandLineStartCm) continue;
		Ant->MarkHandLine();
		UE_LOG(LogLeafline, Log, TEXT("Worker %d carries its prize piece %.1f m toward the nest: its line starts now"), i, Ant->GetHandCarryProgress() / 100.f);
		Lines->AddLine(Ant, false);
	}
}

void ADayDirector::NoteCut(int32 Leaf, bool bClean, bool bByRecruit)
{
	if (!Tree || Leaf < 0 || Leaf >= Tree->GetLeaves().Num()) return;
	const float Z = Tree->GetLeaves().Get(Leaf).Base.Z;
	CutZMin = CutCount == 0 ? Z : FMath::Min(CutZMin, Z);
	CutZSum += Z;
	++CutCount;
	if (bClean) ++Stats.CleanCuts;
	if (!bByRecruit && ShouldTeachCleanCut()) ++ScoutCutsForHint;
}

void ADayDirector::CheckAllHome()
{
	UpdateDayFlow();
}

void ADayDirector::UpdateDayFlow()
{
	if (Phase != EDayPhase::Shift && Phase != EDayPhase::Harvest) return;
	bool bScoutsOut = false;    // waiting in the nest or out under control
	bool bScoutsMoving = false; // walking home along their route
	for (const FWorker& W : Roster)
	{
		bScoutsOut |= W.State == EWorkerState::Waiting || W.State == EWorkerState::Out;
		// Every ant home: a blown-off scout still walking back counts too (RescueStalledScouts bounds the wait).
		bScoutsMoving |= W.State == EWorkerState::Returning ||
			(W.State == EWorkerState::BlownOff && W.Pawn.IsValid() && !W.Pawn->IsVanishing());
	}
	// Recruits latch their on/off state at day start, and any still out are always waited for.
	const bool bRecruitWork = Lines && Lines->HasWork();
	if (Phase == EDayPhase::Shift)
	{
		// Let the player watch the last send-home or fall for its moment before anything changes.
		if (bScoutsOut || PendingPossess > 0.f) return;
		if (bRecruitWork)
		{
			EnterHarvest();
			return;
		}
		if (!bScoutsMoving) EndDay();
		// Only scouts walking home are left: their walk plays at the harvest's speed and can be skipped.
		else if (Tuning.bFastForwardHome) EnterHarvest();
		return;
	}
	if (!bRecruitWork && !bScoutsMoving) EndDay();
}

void ADayDirector::RescueStalledScouts()
{
	// Sim time: fallen scouts walk on the line system's fixed clock, so the waits mean the same at any harvest speed.
	const double Now = Lines ? Lines->GetSimTime() : (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
	// When each blown-off scout fell: however it moves, it is counted home after two minutes, so the day always ends.
	static TMap<TWeakObjectPtr<AAntPawn>, double> FellAt;
	for (auto It = FellAt.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) It.RemoveCurrent();
	}
	for (int32 i = 0; i < Roster.Num(); ++i)
	{
		FWorker& W = Roster[i];
		AAntPawn* Ant = W.Pawn.Get();
		if (W.State != EWorkerState::BlownOff || !Ant || Ant->IsVanishing() || !Ant->GetAntMovement()) continue;
		const UAntMovementComponent* M = Ant->GetAntMovement();
		const double Fell = FellAt.FindOrAdd(Ant, Now);
		if (Now - Fell > 120.0)
		{
			UE_LOG(LogLeafline, Log, TEXT("Worker %d still not home two minutes after its fall (at %s); counted home"), i, *M->GetSurfacePosition().ToCompactString());
			const bool bWasControlled = Ant->IsPlayerControlled();
			if (bWasControlled && Player.IsValid()) Player->UnPossess();
			Ant->Destroy();
			W.State = EWorkerState::Home;
			W.HomeAtSim = Now;
			if (bWasControlled) PossessNext();
			continue;
		}
		if (M->GetState() == EAntState::Falling)
		{
			W.ProgressTime = Now;
			W.ProgressPos = M->GetSurfacePosition();
			continue;
		}
		if (W.ProgressTime < 0.0 || FVector::DistSquared(M->GetSurfacePosition(), W.ProgressPos) > 40.0 * 40.0)
		{
			W.ProgressPos = M->GetSurfacePosition();
			W.ProgressTime = Now;
		}
		else if (Now - W.ProgressTime > 8.0)
		{
			UE_LOG(LogLeafline, Log, TEXT("Worker %d stalled on its walk home after a fall (at %s); counted home"), i, *M->GetSurfacePosition().ToCompactString());
			const bool bWasControlled = Ant->IsPlayerControlled();
			if (bWasControlled && Player.IsValid()) Player->UnPossess();
			Ant->Destroy();
			W.State = EWorkerState::Home;
			W.HomeAtSim = Now;
			if (bWasControlled) PossessNext();
		}
	}
}

void ADayDirector::EnterHarvest()
{
	Phase = EDayPhase::Harvest;
	bSkippingHarvest = false;
	HarvestView = 0;
	HarvestAntKind = 0;
	HarvestAntIndex = INDEX_NONE;
	HarvestRecruit.Reset();
	bHarvestHomeOnly = !(Lines && Lines->HasWork());
	if (Lines)
	{
		Lines->SetSpeedFactor(Lines->Tuning.HarvestSpeed);
		// Scouts still walking home now run on the same fast clock as the recruits.
		for (const FWorker& W : Roster)
		{
			if ((W.State == EWorkerState::Returning || W.State == EWorkerState::BlownOff) && W.Pawn.IsValid()) Lines->AddDrivenAnt(W.Pawn.Get());
		}
		UE_LOG(LogLeafline, Log, TEXT("Harvest, day %d: %d recruits out, %d trips left, %d live lines, x%.0f%s"),
			Day, Lines->NumOut(), Lines->TripsLeft(), Lines->NumLiveLines(), Lines->GetSpeedFactor(),
			bHarvestHomeOnly ? TEXT(" (only scouts walking home)") : TEXT(""));
	}
	LeafSound::Play(this, TEXT("shift_whoosh"), 0.5f);
}

void ADayDirector::SkipHarvest()
{
	if (Phase != EDayPhase::Harvest || bSkippingHarvest || !Lines) return;
	bSkippingHarvest = true;
	Lines->SetSpeedFactor(Lines->Tuning.SkipSpeed);
	LeafSound::Play(this, TEXT("ui_confirm"), 0.6f);
	UE_LOG(LogLeafline, Log, TEXT("Harvest skipped: running the rest at x%.0f (%d recruits out, %d trips left)"),
		Lines->GetSpeedFactor(), Lines->NumOut(), Lines->TripsLeft());
}

void ADayDirector::BuildHarvestViews(TArray<FHarvestViewRef>& Out, int32& OutCurrent) const
{
	Out.Reset();
	// Scouts walking home (also one blown off and walking back), then one recruit per live line, then each live line's
	// patch end as before, then the nest (view 0, where the harvest starts).
	const APawn* Controlled = Player.IsValid() ? Player->GetPawn() : nullptr;
	for (int32 i = 0; i < Roster.Num(); ++i)
	{
		const FWorker& W = Roster[i];
		if ((W.State != EWorkerState::Returning && W.State != EWorkerState::BlownOff) || !W.Pawn.IsValid() || W.Pawn->IsVanishing()) continue;
		// Walk-home fast-forward: view 0 already follows the controlled scout.
		if (bHarvestHomeOnly && HarvestAntKind == 0 && HarvestView == 0 && W.Pawn.Get() == Controlled) continue;
		Out.Add({ 1, i });
	}
	int32 Live = 0;
	if (Lines)
	{
		const TArray<FColonyLine>& All = Lines->GetLines();
		for (int32 li = 0; li < All.Num(); ++li)
		{
			if (!All[li].IsLive()) continue;
			++Live;
			if (Lines->GetRecruitOnLine(li)) Out.Add({ 2, li });
		}
	}
	for (int32 k = 1; k <= Live; ++k) Out.Add({ 3, k });
	Out.Add({ 0, 0 });
	OutCurrent = Out.Num() - 1;
	for (int32 v = 0; v < Out.Num(); ++v)
	{
		const FHarvestViewRef& R = Out[v];
		if ((HarvestAntKind != 0 && R.Kind == HarvestAntKind && R.Index == HarvestAntIndex) ||
			(HarvestAntKind == 0 && HarvestView > 0 && R.Kind == 3 && R.Index == HarvestView))
		{
			OutCurrent = v;
			break;
		}
	}
}

bool ADayDirector::HasOtherHarvestViews(bool* bOutNextIsAnt) const
{
	TArray<FHarvestViewRef> Views;
	int32 Cur = 0;
	BuildHarvestViews(Views, Cur);
	if (bOutNextIsAnt)
	{
		const uint8 NextKind = Views[(Cur + 1) % Views.Num()].Kind;
		*bOutNextIsAnt = Views.Num() > 1 && (NextKind == 1 || NextKind == 2);
	}
	return Views.Num() > 1;
}

FString ADayDirector::GetHarvestViewLabel(int32* OutLineNumber) const
{
	if (OutLineNumber) *OutLineNumber = 0;
	if (Phase != EDayPhase::Harvest) return FString();
	if (HarvestAntKind == 1 && Roster.IsValidIndex(HarvestAntIndex))
	{
		const AAntPawn* Ant = Roster[HarvestAntIndex].Pawn.Get();
		if (Roster[HarvestAntIndex].State == EWorkerState::BlownOff) return FString::Printf(TEXT("Worker %d walking home empty-handed"), HarvestAntIndex + 1);
		return FString::Printf(TEXT("Worker %d walking home%s"), HarvestAntIndex + 1, IsWatchingReturning(Ant) ? TEXT(". Move to take over") : TEXT(""));
	}
	if (HarvestAntKind == 2 && Lines && Lines->GetLines().IsValidIndex(HarvestAntIndex))
	{
		const int32 Number = Lines->GetLines()[HarvestAntIndex].Number;
		if (OutLineNumber) *OutLineNumber = Number;
		return FString::Printf(TEXT("A recruit on the %s trail"), AFlySystem::GetTrailColourName(Number));
	}
	if (HarvestAntKind == 0 && HarvestView > 0 && Lines)
	{
		int32 k = 0;
		for (const FColonyLine& L : Lines->GetLines())
		{
			if (L.IsLive() && ++k == HarvestView)
			{
				if (OutLineNumber) *OutLineNumber = L.Number;
				return FString::Printf(TEXT("The %s trail"), AFlySystem::GetTrailColourName(L.Number));
			}
		}
	}
	return FString();
}

void ADayDirector::ClearHarvestAntView()
{
	const bool bWasRecruit = HarvestAntKind == 2;
	HarvestAntKind = 0;
	HarvestAntIndex = INDEX_NONE;
	HarvestRecruit.Reset();
	ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(Player.Get());
	if (bWasRecruit && PC && PC->GetAntCamera()) PC->GetAntCamera()->SetTarget(Cast<AAntPawn>(PC->GetPawn()), true);
}

void ADayDirector::ResumeShiftFromHarvest(int32 Index)
{
	Phase = EDayPhase::Shift;
	bSkippingHarvest = false;
	HarvestView = 0;
	HarvestAntKind = 0;
	HarvestAntIndex = INDEX_NONE;
	HarvestRecruit.Reset();
	if (Lines) Lines->SetSpeedFactor(1.f);
	ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(Player.Get());
	if (PC && PC->GetAntCamera()) PC->GetAntCamera()->SetOverview(false);
	UE_LOG(LogLeafline, Log, TEXT("Harvest paused: worker %d taken over from the harvest view; the shift goes on at x1 until it is sent on home"), Index);
}

void ADayDirector::CycleHarvestView()
{
	if (Phase != EDayPhase::Harvest || !Lines) return;
	if (Tuning.bHarvestCycleAnts)
	{
		TArray<FHarvestViewRef> Order;
		int32 Cur = 0;
		BuildHarvestViews(Order, Cur);
		const FHarvestViewRef Next = Order[(Cur + 1) % Order.Num()];
		ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(Player.Get());
		AAntCamera* Cam = PC ? PC->GetAntCamera() : nullptr;
		if (Next.Kind == 1)
		{
			ClearHarvestAntView();
			AAntPawn* Ant = Roster[Next.Index].Pawn.Get();
			HarvestAntKind = 1;
			HarvestAntIndex = Next.Index;
			HarvestView = 0;
			Current = Next.Index;
			if (Cam) Cam->SetOverview(false);
			if (Player.IsValid() && Player->GetPawn() != Ant) Player->Possess(Ant);
			else if (Cam) Cam->SetTarget(Ant, true);
		}
		else if (Next.Kind == 2)
		{
			ClearHarvestAntView();
			AAntPawn* Recruit = Lines->GetRecruitOnLine(Next.Index);
			HarvestAntKind = 2;
			HarvestAntIndex = Next.Index;
			HarvestRecruit = Recruit;
			HarvestView = 0;
			if (Cam)
			{
				Cam->SetOverview(false);
				Cam->SetTarget(Recruit, true);
			}
		}
		else
		{
			ClearHarvestAntView();
			HarvestView = Next.Kind == 3 ? Next.Index : 0;
		}
		LeafSound::Play(this, TEXT("ui_move"), 0.5f);
		const FString Label = GetHarvestViewLabel();
		UE_LOG(LogLeafline, Log, TEXT("Harvest view %d of %d: %s"), (Cur + 1) % Order.Num() + 1, Order.Num(),
			Label.IsEmpty() ? (bHarvestHomeOnly ? TEXT("the controlled ant") : TEXT("the nest")) : *Label);
		return;
	}
	const int32 Views = 1 + Lines->NumLiveLines();
	HarvestView = (HarvestView + 1) % FMath::Max(Views, 1);
	LeafSound::Play(this, TEXT("ui_move"), 0.5f);
	UE_LOG(LogLeafline, Log, TEXT("Harvest view %d of %d"), HarvestView, Views - 1);
}

void ADayDirector::UpdateHarvestCamera(float Dt)
{
	ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(Player.Get());
	AAntCamera* Cam = PC ? PC->GetAntCamera() : nullptr;
	if (!Cam || !Tree || !Nest) return;
	if (Phase == EDayPhase::Move)
	{
		// The move card: the whole new tree from out on the ground, looking up its trunk.
		const FVector NestPos = Nest->GetActorLocation();
		FVector Away = (NestPos - Tree->GetSkeleton().TrunkBase).GetSafeNormal2D();
		if (Away.IsNearlyZero()) Away = FVector::ForwardVector;
		const float H = Tree->Params.TrunkHeight;
		const FVector Base = Tree->GetSkeleton().TrunkBase;
		Cam->SetOverview(true, Base + Away * (H * 0.55f) + FVector(0.0, 0.0, H * 0.12f), Base + FVector(0.0, 0.0, H * 0.4f));
		return;
	}
	if (Phase != EDayPhase::Harvest)
	{
		Cam->SetOverview(false);
		return;
	}
	// O6: on an ant. A scout walking home is possessed (the follow camera); a recruit is followed without possession.
	// Either can finish its walk while watched: the view falls back to the nest (or the controlled ant).
	if (HarvestAntKind == 1)
	{
		const AAntPawn* Ant = Roster.IsValidIndex(HarvestAntIndex) ? Roster[HarvestAntIndex].Pawn.Get() : nullptr;
		const EWorkerState St = Roster.IsValidIndex(HarvestAntIndex) ? Roster[HarvestAntIndex].State : EWorkerState::Home;
		if (Ant && !Ant->IsVanishing() && Ant->IsPlayerControlled() && (St == EWorkerState::Returning || St == EWorkerState::BlownOff))
		{
			Cam->SetOverview(false);
			return;
		}
		UE_LOG(LogLeafline, Log, TEXT("Harvest view: worker %d is home; back to %s"), HarvestAntIndex, bHarvestHomeOnly ? TEXT("the controlled ant") : TEXT("the nest"));
		ClearHarvestAntView();
	}
	else if (HarvestAntKind == 2)
	{
		AAntPawn* Recruit = HarvestRecruit.Get();
		if (!Recruit || Recruit->IsVanishing())
		{
			// Its recruit went in: the next one on the same line, if any.
			Recruit = Lines ? Lines->GetRecruitOnLine(HarvestAntIndex) : nullptr;
			HarvestRecruit = Recruit;
			if (Recruit) Cam->SetTarget(Recruit, true);
		}
		if (Recruit)
		{
			Cam->SetOverview(false);
			return;
		}
		UE_LOG(LogLeafline, Log, TEXT("Harvest view: no recruit out on line %d any more; back to the nest"), HarvestAntIndex);
		ClearHarvestAntView();
	}
	// Only scouts walking home: view 0 keeps following the one under control (PossessNext hands over a returning
	// worker), so the fast-forward shows its walk.
	if (bHarvestHomeOnly && HarvestView == 0 && Player.IsValid() && Player->GetPawn())
	{
		Cam->SetOverview(false);
		return;
	}
	// View k > 0: the k-th live line's patch end. Lines can die while watched; fall back to the nest.
	const FColonyLine* Watched = nullptr;
	if (HarvestView > 0 && Lines)
	{
		int32 k = 0;
		for (const FColonyLine& L : Lines->GetLines())
		{
			if (!L.IsLive()) continue;
			if (++k == HarvestView)
			{
				Watched = &L;
				break;
			}
		}
		if (!Watched) HarvestView = 0;
	}
	if (Watched)
	{
		// Beside the end of the line, looking at it, a little above the bark.
		const FTrailPoint& End = Watched->Route.Last();
		const FTrailPoint& Before = Watched->Route[FMath::Max(Watched->Route.Num() - 25, 0)];
		FVector Back = (Before.Pos - End.Pos).GetSafeNormal();
		if (Back.IsNearlyZero()) Back = -End.Normal;
		const FVector Loc = End.Pos + End.Normal * 260.0 + Back * 220.0 + FVector(0.0, 0.0, 80.0);
		Cam->SetOverview(true, Loc, End.Pos);
		return;
	}
	// At the nest, low, looking up the trunk where every line comes down: the file of ants walks toward the camera.
	const FVector NestPos = Nest->GetActorLocation();
	FVector Away = (NestPos - Tree->GetSkeleton().TrunkBase).GetSafeNormal2D();
	if (Away.IsNearlyZero()) Away = FVector::ForwardVector;
	// Far enough back that the nest entrance (where the "+N" pops rise) sits in the lower part of the frame and the
	// lower trunk, where the lines converge, fills the rest.
	const FVector Loc = NestPos + Away * 650.0 + FVector(0.0, 0.0, 120.0);
	const FVector LookAt = NestPos - Away * 200.0 + FVector(0.0, 0.0, 380.0);
	Cam->SetOverview(true, Loc, LookAt);
}

void ADayDirector::EndDay()
{
	Phase = EDayPhase::AllHome;
	PhaseTimer = 1.5f;
	bSkippingHarvest = false;
	Stats.TrailLaid = Trails ? Trails->DrawnLength() : Stats.TrailLaid;
	if (Lines)
	{
		Lines->SetSpeedFactor(1.f);
		Stats.RecruitLost = Lines->GetRecruitLosses();
	}
	if (ULeaflineGameInstance* GI = Colony(this))
	{
		Stats.PreviousBest = GI->GetBestDayHaul();
		const bool bBest = GI->RecordDayHaul(Stats.MassHauled);
		Stats.bNewBest = bBest && Stats.PreviousBest > 0.f;
		if (Tuning.bOneTree && Tree && Trails && GI->GetTreeGeneration() != GrownGeneration)
		{
			UE_LOG(LogLeafline, Warning, TEXT("The colony's tree changed during the day (a reset or reload): today's tree is not saved"));
		}
		else if (Tuning.bOneTree && Tree && Trails)
		{
			// The day's bites and routes go into the same write as the day's haul: quitting mid-day restarts the day from
			// dawn with neither. Purchases on the nest screen save later and carry this snapshot.
			TArray<FSavedLeaf> Bites;
			Tree->ExportBites(Bites);
			TArray<FSavedTrail> Routes;
			Trails->ExportToday(Routes);
			GI->SetTree(Stage, Seed, StageStartDay);
			GI->SetTreeState(Bites, Tree->GetLeaves().Num(), Routes, Day);
			// Today's lines' boughs: where the bird watches tomorrow (FBirdTuning::bHuntOldLines).
			TArray<int32> LineBoughs;
			if (Lines) ABirdSystem::LineBoughs(Tree, Lines->GetLines(), LineBoughs);
			GI->SetYesterdayLineBoughs(LineBoughs);
			// The second and third milestones move the colony: the next day starts on a new tree. At most one move a day;
			// if both milestones land on one day, the second move follows the day after.
			const int32 Target = StageForMilestones(GI->GetReachedMilestoneCount());
			if (Target > Stage)
			{
				GI->SetTree(Stage + 1, SeedForStage(Stage + 1), Day + 1);
				UE_LOG(LogLeafline, Log, TEXT("Colony moves to tree %d tomorrow (%d milestones reached)"), Stage + 2, GI->GetReachedMilestoneCount());
			}
			UE_LOG(LogLeafline, Log, TEXT("Tree saved: %d bitten leaves of %d, %d routes, %d pieces left"), Bites.Num(),
				Tree->GetLeaves().Num(), Routes.Num(), Tree->CountPiecesLeft());
		}
		GI->SetDay(Day + 1);
		GI->SaveNow();
	}
	UE_LOG(LogLeafline, Log, TEXT("Day %d cuts: %d at mean height %.1f m (lowest %.1f m), tree %d day %d"), Day, CutCount,
		CutCount > 0 ? CutZSum / CutCount / 100.0 : 0.0, CutZMin / 100.f, Stage + 1, GetDayOnTree());
	if (CleanCut.bCleanCut) UE_LOG(LogLeafline, Log, TEXT("Day %d cuts: %d clean, %d normal"), Day, Stats.CleanCuts, CutCount - Stats.CleanCuts);
	UE_LOG(LogLeafline, Log, TEXT("Day %d: all workers home (hauled %.1f, recruits %d pieces home and %d lost, %d lines, %d fallback cuts%s)"),
		Day, Stats.MassHauled, Stats.RecruitPieces, Stats.RecruitLost, Lines ? Lines->GetLines().Num() : 0,
		Lines ? Lines->GetFallbackCount() : 0, Stats.bNewBest ? TEXT(", best day yet") : TEXT(""));
}

void ADayDirector::ForceHarvest()
{
	if (Phase != EDayPhase::Shift) return;
	for (int32 i = 0; i < Roster.Num(); ++i)
	{
		FWorker& W = Roster[i];
		if (W.State == EWorkerState::Waiting)
		{
			W.State = EWorkerState::Home;
		}
		else if (W.State == EWorkerState::Out)
		{
			AAntPawn* Ant = W.Pawn.Get();
			if (Ant && Ant->IsCarrying() && !Ant->IsCutting())
			{
				W.State = EWorkerState::Returning;
				Ant->StartReturn();
				if (Lines)
				{
					Lines->AddLine(Ant, false);
					Lines->AddDrivenAnt(Ant);
				}
			}
			else
			{
				if (Ant) Ant->Destroy();
				W.State = EWorkerState::Home;
			}
		}
	}
	PendingPossess = 0.f;
	UE_LOG(LogLeafline, Log, TEXT("Leaf.Harvest: shifts ended early"));
	UpdateDayFlow();
}

AAntPawn* ADayDirector::DebugTakeNextScout()
{
	if (Phase != EDayPhase::Shift) return nullptr;
	if (Roster.IsValidIndex(Current) && Roster[Current].State == EWorkerState::Out && Roster[Current].Pawn.IsValid())
	{
		return Roster[Current].Pawn.Get();
	}
	PendingPossess = 0.f;
	PossessNext();
	if (Roster.IsValidIndex(Current) && Roster[Current].State == EWorkerState::Out) return Roster[Current].Pawn.Get();
	return nullptr;
}

bool ADayDirector::IsNestRowVisible(int32 Upgrade) const
{
	if (Upgrade == static_cast<int32>(ELeaflineUpgrade::Guards))
	{
		// Guards (N3 tier 2): only once the colony has met the flies, with flies and guards on.
		const AFlySystem* Flies = AFlySystem::Get(this);
		return Flies && Flies->AreGuardsOn() && Flies->HasColonyMetFlies();
	}
	if (Upgrade == static_cast<int32>(ELeaflineUpgrade::Puffballs))
	{
		// Puffballs (N2): with the bird and Leaf.Tune bird bPuffball on.
		const ABirdSystem* Bird = ABirdSystem::Get(this);
		return Bird && Bird->ArePuffballsOn();
	}
	return Upgrade != static_cast<int32>(ELeaflineUpgrade::Brood) || AreRecruitsOn();
}

void ADayDirector::SetRecruitsOn(bool bOn)
{
	Tuning.bRecruits = bOn;
	if (ULeaflineGameInstance* GI = Colony(this)) GI->SetRecruitsEnabled(bOn);
	if (!IsNestRowVisible(NestSelection)) NestSelection = LeaflineUpgrades::Count;
	UE_LOG(LogLeafline, Log, TEXT("Recruits %s (the pool changes from the next day)"), bOn ? TEXT("on") : TEXT("off"));
}

void ADayDirector::CycleWorker()
{
	if (Phase == EDayPhase::Harvest)
	{
		CycleHarvestView();
		return;
	}
	if (Phase != EDayPhase::Shift || Roster.Num() == 0 || !Player.IsValid()) return;
	// The bird is diving at a scout nobody controls: the key goes straight to that scout (the prompt says so).
	const int32 Hunted = GetBirdPromptWorker();
	if (Hunted != INDEX_NONE)
	{
		ShiftTo(Hunted, true);
		return;
	}
	// Flies wait on the way home of a laden scout nobody controls: the key goes to it, the same quick glide.
	const int32 Pestered = GetFliesPromptWorker();
	if (Pestered != INDEX_NONE)
	{
		ShiftTo(Pestered, true, true);
		return;
	}
	for (int32 Step = 1; Step <= Roster.Num(); ++Step)
	{
		const int32 i = (FMath::Max(Current, 0) + Step) % Roster.Num();
		const FWorker& W = Roster[i];
		if ((W.State == EWorkerState::Out || W.State == EWorkerState::Returning) && W.Pawn.IsValid() && i != Current)
		{
			ShiftTo(i, false);
			return;
		}
	}
}

bool ADayDirector::CanCycleWorker() const
{
	// Mirrors CycleWorker in a shift.
	if (Phase != EDayPhase::Shift || Roster.Num() == 0 || !Player.IsValid()) return false;
	if (GetBirdPromptWorker() != INDEX_NONE || GetFliesPromptWorker() != INDEX_NONE) return true;
	for (int32 i = 0; i < Roster.Num(); ++i)
	{
		const FWorker& W = Roster[i];
		if ((W.State == EWorkerState::Out || W.State == EWorkerState::Returning) && W.Pawn.IsValid() && i != Current) return true;
	}
	return false;
}

void ADayDirector::ShiftTo(int32 Index, bool bFromPrompt, bool bForFlies)
{
	if (!Roster.IsValidIndex(Index) || !Player.IsValid()) return;
	AAntPawn* Ant = Roster[Index].Pawn.Get();
	if (!Ant || Ant->IsVanishing()) return;
	// bShiftWalksOn: a scout walking home goes on by itself after the shift until the player acts (UpdateWatchedInput);
	// off, the shift takes it over at once (the first version).
	const bool bTakeOver = Tuning.bShiftToReturning && !Tuning.bShiftWalksOn && Roster[Index].State == EWorkerState::Returning;
	Current = Index;
	// Shift to any ant: a pending hand-off (after a send-home) must not pull control away from the ant just shifted to,
	// which can be the one that was sent home.
	if (Tuning.bShiftToReturning) PendingPossess = 0.f;
	if (Player->GetPawn() != Ant)
	{
		// From the bird's prompt the camera moves over quickly: the dive is short.
		ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(Player.Get());
		if (bFromPrompt && PC && PC->GetAntCamera()) PC->GetAntCamera()->RequestQuickGlide();
		Player->Possess(Ant);
	}
	if (bTakeOver) TakeOver(Index);
	if (bFromPrompt)
	{
		UE_LOG(LogLeafline, Log, TEXT("Shifted to worker %d, %s (the prompt's key)"), Index,
			bForFlies ? TEXT("whose way home the flies wait on") : TEXT("which the bird is diving at"));
	}
	else
	{
		UE_LOG(LogLeafline, Log, TEXT("Camera switched to worker %d"), Index);
	}
}

void ADayDirector::TakeOver(int32 Index)
{
	FWorker& W = Roster[Index];
	AAntPawn* Ant = W.Pawn.Get();
	UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
	if (!M) return;
	// Its trail from here on starts at the nest along the way it was walking home, so what it records next joins up
	// (a ride outward along it, or a later send-home from where it stands, never jumps back to where it was sent home).
	// The copied points are never drawn or counted in the trail laid (they copy a route that exists, possibly
	// yesterday's); only what it walks from here is.
	const bool bFollowing = M->GetState() == EAntState::Returning || Ant->IsGripPausedReturn();
	const TArray<FTrailPoint>& Route = M->GetFollowPoints();
	if (Trails && bFollowing && Route.Num() >= 2)
	{
		const int32 Upto = FMath::Clamp(M->GetFollowIndex() - 1, 0, Route.Num() - 1);
		const int32 Path = Trails->StartPath(Route[0].Pos, Route[0].Normal, false);
		for (int32 k = 1; k <= Upto; ++k) Trails->AddPoint(Path, Route[k].Pos, Route[k].Normal, false);
		Trails->AddPoint(Path, M->GetSurfacePosition(), M->GetSurfaceNormal(), false);
		Ant->SetWorker(Index, Path);
	}
	// A grip that held it on its way home now belongs to the player's ant: letting go leaves it standing.
	Ant->EndReturnPause();
	// Back on the frame clock under the player's input (the line system drops it from its driven ants at its next step).
	Ant->SetSimDriven(false);
	M->StopFollow();
	M->ConsumeFollowFinished();
	W.State = EWorkerState::Out;
	W.bTakenOver = true;
	// Taken back in the moment after its send-home: the hand-off to the next worker is off.
	if (PendingFrom.Get() == Ant) PendingPossess = 0.f;
	UE_LOG(LogLeafline, Log, TEXT("Worker %d taken over on its way home at %s (%s): the player's until sent on"), Index,
		*M->GetSurfacePosition().ToCompactString(), Ant->IsCarrying() ? *FString::Printf(TEXT("carrying %.1f"), Ant->GetCarriedMass()) : TEXT("empty"));
	if (Phase == EDayPhase::Harvest) ResumeShiftFromHarvest(Index);
}

bool ADayDirector::IsWatchingReturning(const AAntPawn* Ant) const
{
	// O6: a scout the harvest's cycle key went to is watched like one shifted to in a shift.
	const bool bHarvestWatch = Phase == EDayPhase::Harvest && Tuning.bHarvestCycleAnts && HarvestAntKind == 1;
	if (!Tuning.bShiftToReturning || !Tuning.bShiftWalksOn || (Phase != EDayPhase::Shift && !bHarvestWatch) || !Ant || Ant->IsVanishing() || !Ant->IsPlayerControlled()) return false;
	const int32 i = FindWorker(Ant);
	if (bHarvestWatch && i != HarvestAntIndex) return false;
	const UAntMovementComponent* M = Ant->GetAntMovement();
	return i != INDEX_NONE && Roster[i].State == EWorkerState::Returning && M &&
		(M->GetState() == EAntState::Returning || Ant->IsGripPausedReturn());
}

void ADayDirector::UpdateWatchedInput(AAntPawn* Ant, const FVector2D& Move, bool bGripPressed, bool bDropPressed, bool bCutPressed)
{
	if (!IsWatchingReturning(Ant))
	{
		WatchedAnt = nullptr;
		return;
	}
	// In the harvest the grip and the cut skip it (the harvest's own buttons): only moving or the drop take over there.
	if (Phase == EDayPhase::Harvest)
	{
		bGripPressed = false;
		bCutPressed = false;
	}
	// Only a movement input that starts after the watching did counts: one held through Q or the shift does not.
	if (WatchedAnt.Get() != Ant)
	{
		WatchedAnt = Ant;
		bWatchMoveIdle = false;
	}
	const double M2 = Move.SizeSquared();
	if (M2 < 0.01) bWatchMoveIdle = true;
	const int32 i = FindWorker(Ant);
	// Laden at the nest it is arriving anyway: it walks in rather than being taken over and delivered there at once.
	const UAntMovementComponent* M = Ant->GetAntMovement();
	const bool bArriving = Ant->IsCarrying() && M && IsNearNest(M->GetSurfacePosition());
	const ABirdSystem* Bird = ABirdSystem::Get(this);
	const bool bCanDrop = Bird && Bird->IsBaitOn() && Bird->IsPresent() && Ant->IsCarrying();
	if (bWatchMoveIdle && M2 > 0.04 && !bArriving) TakeOverWatched(i, TEXT("moving it"));
	else if (bDropPressed && bCanDrop && !bArriving) TakeOverWatched(i, TEXT("the drop"));
	else if (bCutPressed && !Ant->IsCarrying()) TakeOverWatched(i, TEXT("the cut"));
	else if (bGripPressed && !Ant->IsGripPausedReturn()) Ant->PauseReturnForGrip();
}

void ADayDirector::TakeOverWatched(int32 Index, const TCHAR* Why)
{
	if (!Roster.IsValidIndex(Index)) return;
	UE_LOG(LogLeafline, Log, TEXT("Worker %d walking home is taken over by %s"), Index, Why);
	TakeOver(Index);
	WatchedAnt = nullptr;
}

int32 ADayDirector::GetBirdPromptWorker() const
{
	if (!Tuning.bShiftToReturning || Phase != EDayPhase::Shift) return INDEX_NONE;
	const ABirdSystem* Bird = ABirdSystem::Get(this);
	const AAntPawn* Target = Bird ? Bird->GetDiveTarget() : nullptr;
	// One the player watches already has the bird's own dive prompt (grip, drop), not a shift prompt.
	if (!Target || Target->IsRecruit() || Target->IsVanishing() || Target->IsPlayerControlled()) return INDEX_NONE;
	const int32 i = FindWorker(Target);
	if (i == INDEX_NONE || (Roster[i].State != EWorkerState::Out && Roster[i].State != EWorkerState::Returning)) return INDEX_NONE;
	return i;
}

int32 ADayDirector::GetFliesPromptWorker() const
{
	if (!Tuning.bShiftToReturning || Phase != EDayPhase::Shift || GetBirdPromptWorker() != INDEX_NONE) return INDEX_NONE;
	const AFlySystem* Flies = AFlySystem::Get(this);
	return Flies ? Flies->GetPromptWorker() : INDEX_NONE;
}

bool ADayDirector::CanSendOnEmpty(const AAntPawn* Ant) const
{
	// Not tied to the switch: an ant taken over while it was on keeps its way home after Leaf.Tune turns it off.
	if (!Ant || Ant->IsCarrying()) return false;
	const int32 i = FindWorker(Ant);
	return i != INDEX_NONE && Roster[i].bTakenOver && Roster[i].State == EWorkerState::Out;
}

void ADayDirector::OnScoutDroppedPiece(AAntPawn* Ant)
{
	const int32 i = FindWorker(Ant);
	if (i == INDEX_NONE || !(Roster[i].bTakenOver || Ant->HasHandLine()) || !Lines) return;
	// Sent home with it first, so a line was laid then and was waiting for this piece: it will not arrive now.
	Lines->OnScoutPieceResolved(i, false, 0.f);
}

void ADayDirector::ShowTitle()
{
	Phase = EDayPhase::Title;
}

void ADayDirector::MenuConfirm()
{
	switch (Phase)
	{
	case EDayPhase::Title:
	case EDayPhase::Move:
		// At launch on a tree's first day (not the first tree), the move card follows the title.
		if (Phase == EDayPhase::Title && bMovedToday)
		{
			Phase = EDayPhase::Move;
			LeafSound::Play(this, TEXT("ui_confirm"), 0.6f);
			UE_LOG(LogLeafline, Log, TEXT("Move card: %s"), *GetMoveCardText());
			break;
		}
		UE_LOG(LogLeafline, Log, TEXT("%s: play starts on day %d"), Phase == EDayPhase::Move ? TEXT("Move card") : TEXT("Title"), Day);
		Phase = EDayPhase::Shift;
		LeafSound::Play(this, TEXT("ui_confirm"), 0.6f);
		// The world keeps running behind the title: workers may have been blown off and walked home meanwhile.
		if (!Player.IsValid() || !Player->GetPawn()) PossessNext();
		CheckAllHome();
		break;
	case EDayPhase::Recap:
	{
		ULeaflineGameInstance* GI = Colony(this);
		const bool bEndCard = bEndCardPending || (GI && GI->IsEndCardDue());
		Phase = bEndCard ? EDayPhase::EndCard : EDayPhase::Nest;
		bEndCardPending = false;
		if (bEndCard && GI) GI->MarkEndCardSeen();
		NestSelection = LeaflineUpgrades::Count; // start on "next day", so a quick double press never spends
		LeafSound::Play(this, TEXT("ui_confirm"), 0.6f);
		break;
	}
	case EDayPhase::EndCard:
		Phase = EDayPhase::Nest;
		LeafSound::Play(this, TEXT("ui_confirm"), 0.6f);
		break;
	case EDayPhase::Nest:
		if (NestSelection >= LeaflineUpgrades::Count)
		{
			LeafSound::Play(this, TEXT("ui_confirm"), 0.6f);
			StartDay(Day + 1);
		}
		else if (!IsNestRowVisible(NestSelection))
		{
			// The row was hidden while selected (a switch turned off at the nest): nothing is bought.
			LeafSound::Play(this, TEXT("ui_deny"), 0.6f);
			UE_LOG(LogLeafline, Log, TEXT("Nest: %s is hidden now; nothing bought"), LeaflineUpgrades::Get(NestSelection)->Name);
			NestSelection = LeaflineUpgrades::Count;
		}
		else if (ULeaflineGameInstance* GI = Colony(this))
		{
			if (GI->Buy(NestSelection))
			{
				LeafSound::Play(this, TEXT("upgrade"), 0.75f);
				UE_LOG(LogLeafline, Log, TEXT("Nest: bought %s level %d"), LeaflineUpgrades::Get(NestSelection)->Name, GI->GetUpgradeLevel(NestSelection));
			}
			else
			{
				LeafSound::Play(this, TEXT("ui_deny"), 0.6f);
			}
		}
		break;
	default:
		break;
	}
}

void ADayDirector::MenuNavigate(int32 Direction)
{
	if (Phase != EDayPhase::Nest || Direction == 0) return;
	int32 Next = NestSelection;
	do
	{
		Next = FMath::Clamp(Next + (Direction > 0 ? 1 : -1), 0, LeaflineUpgrades::Count);
	} while (!IsNestRowVisible(Next) && Next > 0 && Next < LeaflineUpgrades::Count);
	if (!IsNestRowVisible(Next)) Next = NestSelection; // a hidden first row: stay put
	NestSelection = Next;
	LeafSound::Play(this, TEXT("ui_move"), 0.5f);
}

void ADayDirector::SetNestSelection(int32 Index)
{
	if (Phase != EDayPhase::Nest) return;
	Index = FMath::Clamp(Index, 0, LeaflineUpgrades::Count);
	if (Index == NestSelection || !IsNestRowVisible(Index)) return;
	NestSelection = Index;
	LeafSound::Play(this, TEXT("ui_move"), 0.5f);
}

void ADayDirector::MenuBack()
{
	if (Phase == EDayPhase::Nest)
	{
		LeafSound::Play(this, TEXT("ui_confirm"), 0.6f);
		StartDay(Day + 1);
	}
}

bool ADayDirector::IsNearNest(const FVector& P) const
{
	if (!Nest) return false;
	const FVector N = Nest->GetActorLocation();
	return FVector::DistSquared2D(P, N) < Tuning.NestRadius * Tuning.NestRadius && FMath::Abs(P.Z - N.Z) < 150.0;
}

void ADayDirector::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (GFrameLogOn && DeltaTime > 0.025f)
	{
		// DeltaTime is the frame that just ended (the one before this tick's frame).
		UE_LOG(LogLeafline, Log, TEXT("FrameLog: frame %llu took %.1f ms%s"), (unsigned long long)(GFrameCounter - 1), DeltaTime * 1000.0,
			PendingPossess > 0.f ? *FString::Printf(TEXT(" (hand-off pending, %.2f s left)"), PendingPossess) : TEXT(""));
	}
	// Short routes off (also when switched mid-day): the lines' route trails are left out of rides and old-rule routes.
	if (Trails) Trails->SetRouteTrails(bShortLinesToday);
	if (PendingPossess > 0.f)
	{
		PendingPossess -= DeltaTime;
		// Only move on if the player is still watching that ant (blown off or sent home; control may have moved already).
		APawn* Watched = Player.IsValid() ? Player->GetPawn() : nullptr;
		if (PendingPossess <= 0.f && Phase == EDayPhase::Shift && (!Watched || Watched == PendingFrom.Get())) PossessNext();
	}
	RescueStalledScouts();
	UpdateHandCarryLines(DeltaTime);
	// Never leave the player without an ant while scouts still wait in the nest (e.g. the pending hand-off was lost
	// because the player switched away, and the ant they switched to was then counted home).
	if (Phase == EDayPhase::Shift && PendingPossess <= 0.f && Player.IsValid() && !Player->GetPawn() && NumWaiting() > 0)
	{
		UE_LOG(LogLeafline, Log, TEXT("No ant under control with scouts waiting: the next one comes out"));
		PossessNext();
	}
	// The shift prompt (bShiftToReturning): logged once per dive at an unattended scout, for checks from the log.
	const int32 Hunted = GetBirdPromptWorker();
	if (Hunted != BirdPromptLogged)
	{
		if (Hunted != INDEX_NONE)
		{
			UE_LOG(LogLeafline, Log, TEXT("Shift prompt: the bird is after worker %d (%s); the cycle key shifts to it"),
				Hunted, Roster[Hunted].State == EWorkerState::Returning ? TEXT("walking home on its own") : TEXT("standing where it was left"));
		}
		BirdPromptLogged = Hunted;
	}
	// The flies' shift prompt, logged once each time it appears (tests read the time to spare from it).
	const int32 Pestered = GetFliesPromptWorker();
	if (Pestered != FliesPromptLogged)
	{
		if (Pestered != INDEX_NONE)
		{
			float Seconds = -1.f;
			if (const AFlySystem* Flies = AFlySystem::Get(this)) Flies->GetPromptWorker(&Seconds);
			UE_LOG(LogLeafline, Log, TEXT("Shift prompt: flies wait on worker %d's way home, %.1f s ahead; the cycle key shifts to it"), Pestered, Seconds);
		}
		FliesPromptLogged = Pestered;
	}
	UpdateDayFlow();
	UpdateHarvestCamera(DeltaTime);
	// The harvest's fast-forward ducks and thins the sound effects; every other phase, and the day_end jingle after it, is at full volume.
	if (ULeaflineAudioSubsystem* AudioSys = LeafSound::Get(this))
		AudioSys->SetPlaybackSpeed(Phase == EDayPhase::Harvest && Lines ? Lines->GetSpeedFactor() : 1.f);
	if (Phase == EDayPhase::AllHome)
	{
		PhaseTimer -= DeltaTime;
		if (PhaseTimer <= 0.f)
		{
			Phase = EDayPhase::Recap;
			LeafSound::Play(this, TEXT("day_end"), 0.7f);
			UE_LOG(LogLeafline, Log, TEXT("Recap, day %d: hauled %.1f from %d fragments, %d blown off, %.0f m of trail"),
				Day, Stats.MassHauled, Stats.Fragments, Stats.BlownOff, Stats.TrailLaid / 100.f);
		}
	}
	UpdateSun(DeltaTime, false);
}

FVector ADayDirector::GetSunToward(float T) const
{
	T = FMath::Clamp(T, 0.f, 1.f);
	const float Pitch = T < 0.5f ? FMath::Lerp(Tuning.SunPitchMorning, Tuning.SunPitchNoon, T * 2.f)
	                             : FMath::Lerp(Tuning.SunPitchNoon, Tuning.SunPitchEvening, (T - 0.5f) * 2.f);
	// The light travels along its forward; the sun is the other way.
	return -FRotator(Pitch, SunYaw + T * 70.f, 0.f).Vector();
}

void ADayDirector::UpdateSun(float Dt, bool bSnap)
{
	if (!Sun.IsValid()) return;
	// The sun steps from morning to evening with each shift: a visual cue only.
	const int32 N = FMath::Max(Roster.Num(), 1);
	float T = N > 1 ? float(FMath::Clamp(ShiftsStarted - 1, 0, N - 1)) / (N - 1) : 0.f;
	if (Phase == EDayPhase::Harvest || Phase == EDayPhase::AllHome || Phase == EDayPhase::Recap) T = 1.f;
	if (Look.SunTimeOverride >= 0.f) T = FMath::Clamp(Look.SunTimeOverride, 0.f, 1.f);
	const float Target = T < 0.5f ? FMath::Lerp(Tuning.SunPitchMorning, Tuning.SunPitchNoon, T * 2.f)
	                              : FMath::Lerp(Tuning.SunPitchNoon, Tuning.SunPitchEvening, (T - 0.5f) * 2.f);
	SunPitch = bSnap ? Target : FMath::FInterpTo(SunPitch, Target, Dt, 0.6f);
	float& YawOffset = SpareFloat;
	YawOffset = bSnap ? T * 70.f : FMath::FInterpTo(YawOffset, T * 70.f, Dt, 0.6f);
	Sun->SetActorRotation(FRotator(SunPitch, SunYaw + YawOffset, 0.f));
	// Warmth follows the same morning-noon-evening curve; only touch the light when it changes noticeably.
	const float Temp = T < 0.5f ? FMath::Lerp(Look.SunTemperatureMorning, Look.SunTemperatureNoon, T * 2.f)
	                            : FMath::Lerp(Look.SunTemperatureNoon, Look.SunTemperatureEvening, (T - 0.5f) * 2.f);
	float& TempShown = SpareFloat2;
	TempShown = bSnap ? Temp : FMath::FInterpTo(TempShown, Temp, Dt, 0.6f);
	if (FMath::Abs(TempShown - SunTemperatureApplied) > 5.f)
	{
		if (ULightComponent* Light = Sun->GetLightComponent()) Light->SetTemperature(TempShown);
		SunTemperatureApplied = TempShown;
	}
}

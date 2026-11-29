#include "World/BirdSystem.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Tree/TreeActor.h"
#include "World/WindSystem.h"
#include "World/DayDirector.h"
#include "World/ExposureBands.h"
#include "Colony/LineSystem.h"
#include "Game/Upgrades.h"
#include "Game/LeaflineGameInstance.h"
#include "Audio/LeafSound.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "Misc/Paths.h"
#include "Engine/World.h"

namespace
{
	enum EVisMode : uint8 { VisHidden, VisCircle, VisDive, VisExit, VisLeave };

	/** Display only: the day the hint showed this game session (reset in Init); never read by the schedule. */
	int32 GHintSessionDay = -1;

	/** Laden, and in a state a gust can blow off (AAntPawn::UpdateWind's check). */
	bool CanBeKnocked(const AAntPawn* A)
	{
		if (!A || A->IsVanishing() || !A->IsCarrying()) return false;
		const UAntMovementComponent* M = A->GetAntMovement();
		if (!M) return false;
		const EAntState S = M->GetState();
		return S == EAntState::Walking || S == EAntState::Riding || S == EAntState::Returning || S == EAntState::Cutting ||
			S == EAntState::Gripping;
	}

	FVector Bezier(const FVector& A, const FVector& B, const FVector& C, const FVector& D, float T)
	{
		const float U = 1.f - T;
		return A * (U * U * U) + B * (3.f * U * U * T) + C * (3.f * U * T * T) + D * (T * T * T);
	}

	bool SoundExists(const TCHAR* Name)
	{
		return FPaths::FileExists(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Leafline/AudioRaw"), FString(Name) + TEXT(".wavraw")));
	}

	/** A line's bough: the bough of the leaf its scout cut (its patch is that bough and its twigs), else of the branch the
	 *  scout stood on. Not the route: P2 may shorten routes. */
	int32 LineBoughOf(const ATreeActor* Tree, const FColonyLine& L)
	{
		if (!Tree) return INDEX_NONE;
		const FLeafSet& Leaves = Tree->GetLeaves();
		int32 B = INDEX_NONE;
		if (L.CutLeaf >= 0 && L.CutLeaf < Leaves.Num()) B = ABirdSystem::BoughOf(Tree, Leaves.Get(L.CutLeaf).Branch);
		if (B == INDEX_NONE) B = ABirdSystem::BoughOf(Tree, L.CutBranch);
		return B;
	}
}

ABirdSystem::ABirdSystem()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	BirdMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bird"));
	BirdMesh->SetupAttachment(RootComponent);
	BirdMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BirdMesh->SetGenerateOverlapEvents(false);
	BirdMesh->SetCastShadow(true);
	BirdMesh->SetHiddenInGame(true);
	BirdMesh->SetAbsolute(true, true, true);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (SphereFinder.Succeeded()) SphereMesh = SphereFinder.Object;
	if (CylinderFinder.Succeeded()) CylinderMesh = CylinderFinder.Object;
	if (BasicMat.Succeeded()) BasicMaterial = BasicMat.Object;
	// Puffballs (N2): one procedural section for all of them (lit, vertex colour: the engine's vertex colour material, as
	// the exposure overlay's fallback uses), and the spore cloud's soft quads (M_Exposure, like the wind cues' dust).
	PuffballMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Puffballs"));
	PuffballMesh->SetupAttachment(RootComponent);
	PuffballMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PuffballMesh->SetGenerateOverlapEvents(false);
	PuffballMesh->SetCastShadow(true);
	PuffballMesh->bUseAsyncCooking = false;
	PuffballMesh->SetAbsolute(true, true, true);
	SporeMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Spores"));
	SporeMesh->SetupAttachment(RootComponent);
	SporeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SporeMesh->SetGenerateOverlapEvents(false);
	SporeMesh->SetCastShadow(false);
	SporeMesh->bUseAsyncCooking = false;
	SporeMesh->SetAbsolute(true, true, true);
	PodMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Pod"));
	PodMesh->SetupAttachment(RootComponent);
	PodMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PodMesh->SetGenerateOverlapEvents(false);
	PodMesh->SetCastShadow(true);
	PodMesh->bUseAsyncCooking = false;
	PodMesh->SetAbsolute(true, true, true);
	PodMesh->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PuffMat(TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SporeMat(TEXT("/Game/Leafline/Materials/M_Exposure.M_Exposure"));
	if (PuffMat.Succeeded()) PuffballMaterial = PuffMat.Object;
	if (SporeMat.Succeeded()) SporeMaterial = SporeMat.Object;
}

ABirdSystem* ABirdSystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<ABirdSystem> It(const_cast<UWorld*>(World)); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void ABirdSystem::Init(ATreeActor* InTree, AWindSystem* InWind, ADayDirector* InDirector, ALineSystem* InLines)
{
	Tree = InTree;
	Wind = InWind;
	Director = InDirector;
	Lines = InLines;
	GHintSessionDay = -1;
}

void ABirdSystem::BeginPlay()
{
	Super::BeginPlay();
	// The model (lk-nest's Blender script, imported by the main session) if it is there, else a dark stretched sphere.
	UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Leafline/Meshes/SM_Bird.SM_Bird"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Model)
	{
		bPlaceholder = false;
		BirdMesh->SetStaticMesh(Model);
		if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Leafline/Materials/M_Bird.M_Bird"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			BirdMID = UMaterialInstanceDynamic::Create(Mat, this);
			BirdMesh->SetMaterial(0, BirdMID);
		}
		// The asset's bounds include an extension for the flapping wings (Z 35 cm); the clearances need the mesh itself.
		const FBox Ext = Model->GetBoundingBox();
		ModelBox = FBox(Ext.Min + Model->GetNegativeBoundsExtension(), Ext.Max - Model->GetPositiveBoundsExtension());
		BirdMesh->SetBoundsScale(1.f);
	}
	else
	{
		bPlaceholder = true;
		BirdMesh->SetStaticMesh(SphereMesh);
		if (BasicMaterial)
		{
			BirdMID = UMaterialInstanceDynamic::Create(BasicMaterial, this);
			BirdMID->SetVectorParameterValue(TEXT("Color"), Tuning.PlaceholderColor);
			BirdMesh->SetMaterial(0, BirdMID);
		}
	}
	bHasCallSound = SoundExists(TEXT("bird_call"));
	bHasPassSound = SoundExists(TEXT("bird_pass"));
	UE_LOG(LogLeafline, Log, TEXT("Bird: %s (box %s), sounds: call %s, pass %s"), bPlaceholder ? TEXT("placeholder shape (no SM_Bird)") : TEXT("SM_Bird"),
		*ModelBox.ToString(),
		bHasCallSound ? TEXT("bird_call") : TEXT("gust_warning (no bird_call yet)"), bHasPassSound ? TEXT("bird_pass") : TEXT("shift_whoosh (no bird_pass yet)"));
}

// ---------------------------------------------------------------------------------------------------------------------
// Schedule (sim)

bool ABirdSystem::InShift() const
{
	return Director && Director->GetPhase() == EDayPhase::Shift;
}

bool ABirdSystem::IsPlayersOwn(const AAntPawn* A) const
{
	// A scout the player only watches on its way home (P1, bShiftWalksOn) walks on as if nobody looked: it is not the
	// player's for the bird (no PlayerPreference, and the unattended scout's longer warning).
	return A && A->IsPlayerControlled() && !(Director && Director->IsWatchingReturning(A));
}

FString ABirdSystem::Describe(const AAntPawn* A) const
{
	if (!A) return TEXT("(gone)");
	if (A->IsRecruit())
	{
		for (int32 i = 0; Lines && i < Lines->GetPoolSize(); ++i)
		{
			if (Lines->GetRecruitPawn(i) == A) return FString::Printf(TEXT("recruit %d"), i);
		}
		return TEXT("a recruit");
	}
	return FString::Printf(TEXT("worker %d%s"), A->GetWorkerIndex(), IsPlayersOwn(A) ? TEXT(" (yours)")
		: A->IsPlayerControlled() ? TEXT(" (watched on its way home)") : TEXT(""));
}

void ABirdSystem::StartDay(int32 InDay, int32 InSeed, bool bInRecruitsOn, int32 InPool)
{
	if (bActiveToday && !bDaySummaryLogged) GoOff(TEXT("a new day starts"));
	ClearBaits();
	Day = InDay;
	Seed = InSeed;
	bRecruitsOn = bInRecruitsOn;
	Pool = InPool;
	State = EBirdState::Off;
	StateTime = 0.0;
	Clock = 0.0;
	Target = nullptr;
	TargetBait = INDEX_NONE;
	Swoops = PiecesTaken = RecruitPiecesTaken = Held = Missed = BaitsTaken = 0;
	DivesInArea = DivesOutside = 0;
	bDaySummaryLogged = false;
	bGoneForDay = false;
	GoneFrom = EBirdState::Off;
	bScaredAway = false;
	ScaredCount = 0;
	ResetPuffShot();
	// Its own stream: the wind's gusts come out the same with the bird on and off.
	Rand.Initialize((int32)(HashCombine(GetTypeHash(Seed), GetTypeHash(Day * 7919 + 4111)) & 0x7fffffff));

	// The bird comes from day 2 when the colony has recruits (a new colony has two from day 1, which stays calm), and with
	// recruits off from FirstBirdDay. The gentle first bird day follows from the day and the pool alone (nothing is saved,
	// and no session history counts): with recruits off it is FirstBirdDay; with recruits on it is FirstBirdDayRecruits
	// (whatever Brood was bought after day 1), and every later day the pool is still the smallest on the Brood ladder
	// (or smaller, with Leaf.Pool).
	const bool bEligible = IsEligibleDay();
	const int32 Brood = static_cast<int32>(ELeaflineUpgrade::Brood);
	const float Level0 = LeaflineUpgrades::GetEffect(Brood, 0);
	const int32 FirstPool = FMath::Max(FMath::RoundToInt(Level0 > 0.f ? Level0 : LeaflineUpgrades::GetEffect(Brood, 1)), 1);
	bFirstBirdDay = bEligible && (bRecruitsOn ? (Day == Tuning.FirstBirdDayRecruits || Pool <= FirstPool) : Day == Tuning.FirstBirdDay);
	SwoopsLeft = !bEligible ? 0 : bFirstBirdDay ? FMath::Max(Tuning.FirstDaySwoops, 0) : FMath::Max(Tuning.MaxSwoopsPerDay, 0);
	bActiveToday = Tuning.bBird && bEligible && SwoopsLeft > 0;
	if (bActiveToday && GHintSessionDay < 0) GHintSessionDay = Day;
	bHintDay = bActiveToday && GHintSessionDay == Day;
	bDiveRequested = false;
	DropRequest = nullptr;
	// Where it hunts (bHuntOldLines): yesterday's lines' boughs from the save (on the same tree: a move drops them, as it
	// drops yesterday's trails); today's lines join as they are laid (RefreshHunt). Kept with the switch off too, so
	// turning it on mid-day works; only choosing a focus draws from the stream, and only with the switch on.
	HuntBoughs.Reset();
	HuntLinesSeen = 0;
	HuntFocus = INDEX_NONE;
	AreaBranches.Reset();
	AreaBoughs.Reset();
	bWholeCrownLook = false;
	AreaBox = FBox(ForceInit);
	NumYesterdayBoughs = 0;
	const ULeaflineGameInstance* GI = Cast<ULeaflineGameInstance>(GetGameInstance());
	if (GI && Tree && GI->GetYesterdayDay() == Day - 1)
	{
		int32 Skipped = 0;
		for (int32 B : GI->GetYesterdayLineBoughs())
		{
			// A saved index can be stale or -1 (BoughOf(-1) returns -1): only valid branches of today's tree.
			if (!Tree->GetSkeleton().Branches.IsValidIndex(B) || BoughOf(Tree, B) != B)
			{
				++Skipped;
				continue;
			}
			AddHuntBough(B, false);
			++NumYesterdayBoughs;
		}
		if (Skipped > 0) UE_LOG(LogLeafline, Log, TEXT("Bird: skipped %d saved bough indices that are not boughs of today's tree"), Skipped);
	}
	if (Tuning.bHuntOldLines)
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird: day %d, %d of yesterday's lines left a bough to watch (%d boughs)%s"), Day, NumYesterdayBoughs,
			HuntBoughs.Num(), HuntBoughs.Num() ? TEXT("") : TEXT("; it watches the whole crown until today's first line"));
	}
	if (bActiveToday)
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird: day %d, the bird hunts today (%d swoops%s; recruits %s, pool %d)"), Day, SwoopsLeft,
			bFirstBirdDay ? TEXT(", first bird day") : TEXT(""), bRecruitsOn ? TEXT("on") : TEXT("off"), Pool);
		EnterCircling(false);
	}
	else
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird: day %d, no bird (%s)"), Day, !Tuning.bBird ? TEXT("Leaf.Bird 0")
			: !bEligible ? (!bRecruitsOn ? TEXT("recruits off, before FirstBirdDay") : Pool <= 0 ? TEXT("no recruits") : TEXT("day 1 stays calm, before FirstBirdDayRecruits"))
			: TEXT("no swoops today: MaxSwoopsPerDay or FirstDaySwoops is 0"));
	}
	// Puffballs (N2): on bird days, once bought; their own stream, after everything above (nothing here draws from Rand).
	GrowPuffballs(false);
}

bool ABirdSystem::IsEligibleDay() const
{
	return bRecruitsOn ? Pool > 0 && Day >= Tuning.FirstBirdDayRecruits : Day >= Tuning.FirstBirdDay;
}

void ABirdSystem::EnterCircling(bool bFromAway)
{
	if (SwoopsLeft <= 0)
	{
		// The day's swoops are used up: it stays away (also after Leaf.Bird 0 and 1).
		State = EBirdState::Away;
		StateTime = 0.0;
		AwayFor = 1e9;
		UE_LOG(LogLeafline, Log, TEXT("Bird: no swoops left today; it stays away"));
		return;
	}
	State = EBirdState::Circling;
	StateTime = 0.0;
	bLoggedNoTarget = false;
	bScaredAway = false;
	const float J = FMath::Clamp(Tuning.SwoopJitter, 0.f, 0.9f);
	NextLook = FMath::Max(Tuning.SwoopInterval, 1.f) * Rand.FRandRange(1.f - J, 1.f + J);
	UE_LOG(LogLeafline, Log, TEXT("Bird: circling%s, looks for a target in %.1f s (%d swoops left today)"),
		bFromAway ? TEXT(" again") : TEXT(""), NextLook, SwoopsLeft);
	// Each swoop watches one group of the colony's line boughs (drawn after NextLook, so the switch never moves the jitter).
	if (Tuning.bHuntOldLines && HuntBoughs.Num() > 0)
	{
		const TCHAR* Why = bFromAway ? TEXT("a new swoop") : TEXT("the day's first circle");
		if (Tuning.bHuntFollowsLaden) ChooseFocusByLaden(false, Why);
		else ChooseHuntFocus(Why);
	}
}

void ABirdSystem::Advance(float Dt)
{
	if (!Director) return;
	const EDayPhase Ph = Director->GetPhase();
	// Leaf.BirdNow and the drop button are taken here, at the start of a fixed step, never between steps.
	if (bDiveRequested || DropRequest.IsValid()) ConsumeRequests(Ph == EDayPhase::Shift);
	// Puffballs (N2): a burst this step sends the bird off before its own step below.
	if (Puffballs.Num() > 0 || BurstRequest != INDEX_NONE) AdvancePuffballs();
	// N2b, the puff shot: picks, drops and the flying pod; a hit this step startles the bird before its own step below.
	SimStepDt = Dt;
	if (PodIndex != INDEX_NONE || bPodFlying || PickRequest != INDEX_NONE || FireRequestBy.IsValid() || DropPodRequestBy.IsValid()) AdvancePuffShot(Dt);
	if (!bActiveToday || State == EBirdState::Off) return;
	if (Ph != EDayPhase::Shift)
	{
		// Before the day's first shift (title, move card) it waits; once the shifts are over it leaves for the day.
		if (Ph == EDayPhase::Starting || Ph == EDayPhase::Title || Ph == EDayPhase::Move) return;
		GoOff(State == EBirdState::Diving ? TEXT("the shift ended during the dive: cancelled, the bird flies off") : TEXT("the shift is over"));
		return;
	}
	Clock += Dt;
	StateTime += Dt;
	RefreshHunt();
	if (Tuning.bHuntOldLines && HuntFocus == INDEX_NONE && HuntBoughs.Num() > 0) ChooseHuntFocus(TEXT("bHuntOldLines turned on"));
	switch (State)
	{
	case EBirdState::Circling:
		if (SwoopsLeft <= 0)
		{
			EnterCircling(true); // stays away
		}
		else if (StateTime + 1e-6 >= NextLook)
		{
			AAntPawn* Ant = nullptr;
			int32 Bait = INDEX_NONE, Laden = 0, InArea = 0;
			float Exposure = 0.f;
			// bHuntFollowsLaden: every look chooses its group where the laden ants are (or the whole crown).
			if (Tuning.bHuntOldLines && Tuning.bHuntFollowsLaden && HuntBoughs.Num() > 0) ChooseFocusByLaden(true, TEXT("a look"));
			if (ChooseTarget(Ant, Bait, Exposure, Laden, InArea))
			{
				StartDive(Ant, Bait);
			}
			else
			{
				if (!bLoggedNoTarget)
				{
					UE_LOG(LogLeafline, Log, TEXT("Bird: no target (%d laden ants%s, none on exposed bark with a clear way in); looks again every %.0f s"), Laden,
						HasHuntArea() ? *FString::Printf(TEXT(", %d of them in its area"), InArea) : TEXT(""), Tuning.LookAgain);
					bLoggedNoTarget = true;
				}
				NextLook = StateTime + FMath::Max(Tuning.LookAgain, 0.5f);
			}
		}
		break;
	case EBirdState::Diving:
		// It follows its target as it moves.
		if (TargetBait == INDEX_NONE)
		{
			if (const AAntPawn* A = Target.Get())
			{
				if (const UAntMovementComponent* M = A->GetAntMovement())
				{
					const FVector Now = M->GetSurfacePosition();
					if (Dt > 0.f && DiveSteps > 0) TargetVel = FMath::Lerp(TargetVel, (Now - TargetLastPos) / Dt, 0.1f);
					TargetLastPos = Now;
					TargetLastNormal = M->GetSurfaceNormal();
				}
			}
		}
		// The way in is checked again as the target moves (20 times a second): wood in it, and the bird breaks off.
		if ((DiveSteps++ % 6) == 5 && !Tuning.bTestNoBreakOff)
		{
			// bCoverAtPass: the whole cover test against the bark where the target is now (it may have gone round to the
			// underside); off, only the old corridor from its pass point.
			FVector RN;
			const FVector RT = TargetSurfacePos(&RN);
			if (Tuning.bCoverAtPass ? !IsWayInClear(RT, RN, DiveGap, ApproachDir) : !IsCorridorClear(PassPoint(), ApproachDir))
			{
				BreakOff();
				break;
			}
		}
		if (StateTime + 1e-6 >= DiveWarn) Pass();
		break;
	case EBirdState::Away:
		if (SwoopsLeft > 0 && StateTime + 1e-6 >= AwayFor) EnterCircling(true);
		break;
	default:
		break;
	}
}

void ABirdSystem::GatherLaden(TArray<AAntPawn*>& Out) const
{
	Out.Reset();
	if (Director)
	{
		for (int32 i = 0; i < Director->NumWorkers(); ++i)
		{
			AAntPawn* A = Director->GetWorkerPawn(i);
			if (CanBeKnocked(A)) Out.Add(A);
		}
	}
	if (Lines)
	{
		for (int32 i = 0; i < Lines->GetPoolSize(); ++i)
		{
			AAntPawn* A = Lines->GetRecruitPawn(i);
			if (CanBeKnocked(A)) Out.Add(A);
		}
	}
}

bool ABirdSystem::ChooseTarget(AAntPawn*& OutAnt, int32& OutBait, float& OutExposure, int32& OutLaden, int32& OutInArea) const
{
	OutAnt = nullptr;
	OutBait = INDEX_NONE;
	OutExposure = 0.f;
	OutLaden = 0;
	OutInArea = 0;
	if (!Wind) return false;
	// Candidates on exposed bark, ranked by exposure (the player's own ant plus PlayerPreference; ties keep the fixed
	// order); the first one the bird has a clear way in to is the target. A piece lying on exposed bark beats every ant.
	struct FCand { AAntPawn* Ant; int32 Bait; float E; int32 Order; FVector Pos; FVector Normal; float Rank; };
	auto Pick = [this, &OutAnt, &OutBait, &OutExposure](TArray<FCand>& Cands)
	{
		Cands.StableSort([](const FCand& A, const FCand& B) { return A.Rank > B.Rank; });
		for (const FCand& C : Cands)
		{
			FVector Dir;
			if (FindApproach(C.Pos, C.Normal, PassGapAt(C.Pos, C.Bait != INDEX_NONE), Dir))
			{
				OutAnt = C.Ant;
				OutBait = C.Bait;
				OutExposure = C.E;
				return true;
			}
		}
		return false;
	};
	if (IsBaitOn())
	{
		TArray<FCand> BaitCands;
		for (int32 i = 0; i < Baits.Num(); ++i)
		{
			const float E = Wind->GetExposure(Baits[i].Pos, Baits[i].Normal);
			if (LeafExposure::IsExposed(E)) BaitCands.Add({ nullptr, i, E, i, Baits[i].Pos, Baits[i].Normal, E });
		}
		if (Pick(BaitCands)) return true;
	}
	TArray<AAntPawn*> Laden;
	GatherLaden(Laden);
	OutLaden = Laden.Num();
	if (HasHuntArea())
	{
		// It watches its area: while any laden ant is there (exposed or hiding), only those count; the rest of the crown
		// only when nobody laden is in it. So hiding in the area keeps the bird watching there rather than sending it on.
		TArray<AAntPawn*> InArea;
		for (AAntPawn* A : Laden)
		{
			if (IsInHuntArea(A->GetAntMovement()->GetSurfacePosition())) InArea.Add(A);
		}
		OutInArea = InArea.Num();
		if (InArea.Num() > 0) Laden = MoveTemp(InArea);
	}
	TArray<FCand> AntCands;
	for (int32 i = 0; i < Laden.Num(); ++i)
	{
		const UAntMovementComponent* M = Laden[i]->GetAntMovement();
		const float E = Wind->GetExposure(M->GetSurfacePosition(), M->GetSurfaceNormal());
		const float Rank = E + (IsPlayersOwn(Laden[i]) ? FMath::Clamp(Tuning.PlayerPreference, 0.f, 1.f) : 0.f);
		if (LeafExposure::IsExposed(E)) AntCands.Add({ Laden[i], INDEX_NONE, E, i, M->GetSurfacePosition(), M->GetSurfaceNormal(), Rank });
	}
	return Pick(AntCands);
}

void ABirdSystem::StartDive(AAntPawn* Ant, int32 BaitIndex)
{
	State = EBirdState::Diving;
	StateTime = 0.0;
	Target = Ant;
	TargetBait = BaitIndex;
	// An unattended scout gets the longer warning (P1: time to shift to it); recruits, the player's ant and pieces the usual.
	const bool bUnattendedScout = Ant && BaitIndex == INDEX_NONE && !Ant->IsRecruit() && !IsPlayersOwn(Ant);
	DiveWarn = FMath::Max(bUnattendedScout ? Tuning.WarnSecondsUnattended : Tuning.WarnSeconds, 0.1f);
	float Exposure = 0.f;
	if (Baits.IsValidIndex(BaitIndex))
	{
		TargetLastPos = Baits[BaitIndex].Pos;
		TargetLastNormal = Baits[BaitIndex].Normal;
		Exposure = Wind ? Wind->GetExposure(TargetLastPos, TargetLastNormal) : 0.f;
		UE_LOG(LogLeafline, Log, TEXT("Bird: dives at the dropped piece at %s (exposure %.2f); pass in %.1f s"),
			*TargetLastPos.ToCompactString(), Exposure, DiveWarn);
	}
	else if (Ant && Ant->GetAntMovement())
	{
		TargetLastPos = Ant->GetAntMovement()->GetSurfacePosition();
		TargetLastNormal = Ant->GetAntMovement()->GetSurfaceNormal();
		Exposure = Wind ? Wind->GetExposure(TargetLastPos, TargetLastNormal) : 0.f;
		float OtherBest = -1.f;
		FString OtherName;
		{
			TArray<AAntPawn*> Laden;
			GatherLaden(Laden);
			for (AAntPawn* A : Laden)
			{
				if (A == Ant || !Wind) continue;
				const float E = Wind->GetExposure(A->GetAntMovement()->GetSurfacePosition(), A->GetAntMovement()->GetSurfaceNormal());
				if (E > OtherBest) { OtherBest = E; OtherName = Describe(A); }
			}
		}
		UE_LOG(LogLeafline, Log, TEXT("Bird: dives at %s (exposure %.2f, piece %.1f, %s) at %s; pass in %.1f s%s%s"),
			*Describe(Ant), Exposure, Ant->GetCarriedMass(), *UEnum::GetValueAsString(Ant->GetAntMovement()->GetState()),
			*TargetLastPos.ToCompactString(), DiveWarn,
			OtherBest >= 0.f ? *FString::Printf(TEXT(" (most exposed other laden ant: %s, %.2f)"), *OtherName, OtherBest) : TEXT(""),
			!HasHuntArea() ? TEXT("") : IsInHuntArea(TargetLastPos) ? TEXT(", in its area") : TEXT(", outside its area (nobody laden in it)"));
		++(HasHuntArea() && IsInHuntArea(TargetLastPos) ? DivesInArea : DivesOutside);
	}
	DiveSteps = 0;
	TargetVel = FVector::ZeroVector;
	ChooseApproach();
	++DiveSerial;
	OnTargetPicked.Broadcast(this, Ant, DiveWarn);
}

FVector ABirdSystem::PassPoint() const
{
	FVector N;
	const FVector T = TargetSurfacePos(&N);
	return T + N * (DiveGap + BirdBelow());
}

bool ABirdSystem::IsCorridorClear(const FVector& Pp, const FVector& Dir) const
{
	if (!Tree || !Tree->GetField().IsValid()) return true;
	double Hit = 1.0;
	if (Tree->GetField().March(Pp + Dir * 60.f, Pp + Dir * 600.f, 70.0, Hit)) return false;
	return !Tree->GetField().March(Pp + Dir * 600.f, Pp + Dir * Tuning.ApproachDistance, FMath::Min(BirdHalfSpan(), 250.f), Hit);
}

float ABirdSystem::MinDiveZ() const
{
	return FMath::Sin(FMath::DegreesToRadians(FMath::Clamp(Tuning.MinDiveAngle, -89.f, 89.f)));
}

bool ABirdSystem::IsWayInClear(const FVector& T, const FVector& N, float Gap, const FVector& Dir) const
{
	if (Dir.IsNearlyZero() || FVector::DotProduct(Dir, N) < 0.15f) return false;
	if (Tuning.bDiveFromAbove && Dir.Z < MinDiveZ() - 1e-3f) return false;
	return IsCorridorClear(T + N * (Gap + BirdBelow()), Dir);
}

bool ABirdSystem::FindApproach(const FVector& T, const FVector& N, float Gap, FVector& OutDir) const
{
	// Come in from upwind along a corridor clear of wood (exposure means open toward the wind): between the bark's
	// normal and upwind first, then upwind, the normal, and those tilted up.
	const FVector W = Wind ? Wind->GetDirection().GetSafeNormal() : FVector::ForwardVector;
	const FVector Cands[] = {
		(N - W).GetSafeNormal(), (-W).GetSafeNormal2D(), N, (N - W + FVector(0, 0, 0.7)).GetSafeNormal(), (N + FVector(0, 0, 0.8)).GetSafeNormal(), FVector::UpVector
	};
	OutDir = N;
	// bDiveFromAbove: never up from below. A way in under MinDiveAngle is raised to it, keeping its compass direction.
	const float MinZ = MinDiveZ();
	for (FVector D : Cands)
	{
		if (Tuning.bDiveFromAbove && D.Z < MinZ)
		{
			const FVector H = D.GetSafeNormal2D();
			if (H.IsNearlyZero()) continue;
			D = H * FMath::Sqrt(1.f - MinZ * MinZ) + FVector(0.f, 0.f, MinZ);
		}
		if (IsWayInClear(T, N, Gap, D))
		{
			OutDir = D;
			return true;
		}
	}
	if (!Tuning.bWideApproach) return false;
	// Review item 5: on bark facing straight upwind the six collapse to one heading at MinDiveAngle, and a limb overhead
	// can block it while a diagonal way stays open. A few more headings inside the allowed cone, only when those failed.
	FVector Base = (N - W).GetSafeNormal2D();
	if (Base.IsNearlyZero()) Base = N.GetSafeNormal2D();
	if (Base.IsNearlyZero()) return false;
	const float El0 = Tuning.bDiveFromAbove ? FMath::Clamp(Tuning.MinDiveAngle, 0.f, 80.f) : 15.f;
	const float Elevations[] = { El0, FMath::Min(El0 + 15.f, 85.f), FMath::Min(El0 + 30.f, 85.f) };
	const float Yaws[] = { -30.f, 30.f, -60.f, 60.f };
	for (float El : Elevations)
	{
		const float ER = FMath::DegreesToRadians(El);
		for (float Yaw : Yaws)
		{
			const FVector D = Base.RotateAngleAxis(Yaw, FVector::UpVector) * FMath::Cos(ER) + FVector(0.f, 0.f, FMath::Sin(ER));
			if (IsWayInClear(T, N, Gap, D))
			{
				OutDir = D;
				return true;
			}
		}
	}
	return false;
}

void ABirdSystem::ChooseApproach()
{
	FVector N;
	const FVector T = TargetSurfacePos(&N);
	DiveGap = PassGapAt(T, TargetBait != INDEX_NONE);
	if (!FindApproach(T, N, DiveGap, ApproachDir)) UE_LOG(LogLeafline, Log, TEXT("Bird: no clear way in to its target"));
}

void ABirdSystem::BreakOff()
{
	++Swoops;
	++Missed;
	SwoopsLeft = FMath::Max(SwoopsLeft - 1, 0);
	UE_LOG(LogLeafline, Log, TEXT("Bird: pass %d breaks off: its way in no longer reaches %s (wood in it, or the bark turned away; a miss)"), Swoops,
		TargetBait != INDEX_NONE ? TEXT("the dropped piece") : *Describe(Target.Get()));
	State = EBirdState::Away;
	StateTime = 0.0;
	AwayFor = Tuning.AwaySeconds;
	Target = nullptr;
	TargetBait = INDEX_NONE;
	++BreakSerial;
	if (SwoopsLeft <= 0) UE_LOG(LogLeafline, Log, TEXT("Bird: that was its last swoop today; it does not come back"));
}

static const TCHAR* OutcomeName(EBirdOutcome O)
{
	switch (O)
	{
	case EBirdOutcome::Knocked: return TEXT("knocked off, piece lost");
	case EBirdOutcome::Held: return TEXT("gripping: holds, keeps its piece");
	case EBirdOutcome::Missed: return TEXT("missed: not on exposed bark any more");
	case EBirdOutcome::Gone: return TEXT("missed: no longer carrying a piece on the bark");
	case EBirdOutcome::Covered: return TEXT("missed: under cover, the bird's way in does not reach its bark");
	}
	return TEXT("?");
}

EBirdOutcome ABirdSystem::TestAnt(AAntPawn* Ant, float& OutExposure)
{
	OutExposure = 0.f;
	if (!CanBeKnocked(Ant) || !Wind) return EBirdOutcome::Gone;
	const UAntMovementComponent* M = Ant->GetAntMovement();
	OutExposure = Wind->GetExposure(M->GetSurfacePosition(), M->GetSurfaceNormal());
	if (!LeafExposure::IsExposed(OutExposure)) return EBirdOutcome::Missed;
	// The cover rule: the bird's way in must reach the bark where this ant is now (the target, or a neighbour).
	if (Tuning.bCoverAtPass && !IsWayInClear(M->GetSurfacePosition(), M->GetSurfaceNormal(), DiveGap, ApproachDir)) return EBirdOutcome::Covered;
	if (Ant->IsGripping()) return EBirdOutcome::Held;
	const bool bRecruit = Ant->IsRecruit();
	// The bird arrives along the wind, so the existing fall and the fluttering piece already point the right way.
	Ant->BlowOff(0.f, 0.f, OutExposure, EBlowOffCause::Bird);
	++PiecesTaken;
	if (bRecruit) ++RecruitPiecesTaken;
	return EBirdOutcome::Knocked;
}

void ABirdSystem::Pass()
{
	++Swoops;
	SwoopsLeft = FMath::Max(SwoopsLeft - 1, 0);
	if (TargetBait != INDEX_NONE)
	{
		AwayFor = Tuning.BaitAwaySeconds;
		if (Baits.IsValidIndex(TargetBait) && Tuning.bCoverAtPass && !IsWayInClear(Baits[TargetBait].Pos, Baits[TargetBait].Normal, DiveGap, ApproachDir))
		{
			UE_LOG(LogLeafline, Log, TEXT("Bird: pass %d misses the dropped piece at %s: its way in does not reach it; the piece stays"),
				Swoops, *Baits[TargetBait].Pos.ToCompactString());
			++Missed;
			AwayFor = Tuning.AwaySeconds;
		}
		else if (Baits.IsValidIndex(TargetBait))
		{
			UE_LOG(LogLeafline, Log, TEXT("Bird: pass %d takes the dropped piece at %s and stays away %.0f s"),
				Swoops, *Baits[TargetBait].Pos.ToCompactString(), Tuning.BaitAwaySeconds);
			if (UStaticMeshComponent* C = Baits[TargetBait].Mesh.Get()) C->DestroyComponent();
			Baits.RemoveAt(TargetBait);
			++BaitsTaken;
		}
	}
	else
	{
		AwayFor = Tuning.AwaySeconds;
		AAntPawn* T = Target.Get();
		if (T && T->GetAntMovement())
		{
			TargetLastPos = T->GetAntMovement()->GetSurfacePosition();
			TargetLastNormal = T->GetAntMovement()->GetSurfaceNormal();
		}
		const FVector Where = TargetLastPos;
		int32 Knocked = 0;
		float E = 0.f;
		EBirdOutcome O = TestAnt(T, E);
		UE_LOG(LogLeafline, Log, TEXT("Bird: pass %d at %s: target %s, exposure %.2f: %s"), Swoops, *Where.ToCompactString(), *Describe(T), E, OutcomeName(O));
		if (O == EBirdOutcome::Knocked) ++Knocked;
		else if (O == EBirdOutcome::Held) ++Held;
		else ++Missed;
		// Its wing gust reaches other laden ants close by.
		TArray<AAntPawn*> Laden;
		GatherLaden(Laden);
		for (AAntPawn* A : Laden)
		{
			if (Knocked >= FMath::Max(Tuning.MaxHitsPerSwoop, 1)) break;
			if (A == T || FVector::Dist(A->GetAntMovement()->GetSurfacePosition(), Where) > Tuning.HitRadius) continue;
			O = TestAnt(A, E);
			UE_LOG(LogLeafline, Log, TEXT("Bird: pass %d also reaches %s, exposure %.2f: %s"), Swoops, *Describe(A), E, OutcomeName(O));
			if (O == EBirdOutcome::Knocked) ++Knocked;
			else if (O == EBirdOutcome::Held) ++Held;
		}
	}
	State = EBirdState::Away;
	StateTime = 0.0;
	Target = nullptr;
	TargetBait = INDEX_NONE;
	++PassSerial;
	if (SwoopsLeft <= 0)
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird: that was its last swoop today; it does not come back"));
	}
	else
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird: away for %.0f s"), AwayFor);
	}
}

void ABirdSystem::GoOff(const TCHAR* Why)
{
	if (State == EBirdState::Diving)
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird: dive at %s cancelled (%s)"),
			TargetBait != INDEX_NONE ? TEXT("the dropped piece") : *Describe(Target.Get()), Why);
	}
	else if (State != EBirdState::Off)
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird: leaves (%s)"), Why);
	}
	State = EBirdState::Off;
	Target = nullptr;
	TargetBait = INDEX_NONE;
	if (bActiveToday && !bDaySummaryLogged)
	{
		bDaySummaryLogged = true;
		LogPuffballSides();
		UE_LOG(LogLeafline, Log, TEXT("Bird: day %d summary: %d swoops, %d pieces knocked off (%d of them recruits'), %d held by gripping, %d missed, %d dropped pieces taken%s%s"),
			Day, Swoops, PiecesTaken, RecruitPiecesTaken, Held, Missed, BaitsTaken,
			Tuning.bHuntOldLines ? *FString::Printf(TEXT("; dives at ants in its area %d, elsewhere %d (%d boughs watched, %d from yesterday's lines)"),
				DivesInArea, DivesOutside, HuntBoughs.Num(), NumYesterdayBoughs) : TEXT(""),
			bGoneForDay ? *FString::Printf(TEXT("; left for the day after a puffball burst (it was %s)"), *UEnum::GetDisplayValueAsText(GoneFrom).ToString())
			: IsPuffShotOn() && Puffballs.Num() > 0 ? *FString::Printf(TEXT("; %d puffballs grew, %d fired, scared off %d times"), Puffballs.Num(), ShotsFired, ScaredCount)
			: Puffballs.Num() > 0 ? *FString::Printf(TEXT("; %d puffballs grew, none burst"), Puffballs.Num()) : TEXT(""));
	}
}

bool ABirdSystem::IsDivingAt(const AAntPawn* Ant) const
{
	return IsDiving() && Ant && TargetBait == INDEX_NONE && Target.Get() == Ant;
}

void ABirdSystem::SetBirdOn(bool bOn)
{
	Tuning.bBird = bOn;
	if (!bOn)
	{
		if (State != EBirdState::Off) GoOff(TEXT("Leaf.Bird 0"));
		bActiveToday = false;
		ClearBaits();
		UE_LOG(LogLeafline, Log, TEXT("Leaf.Bird 0: no bird"));
		return;
	}
	const bool bEligible = IsEligibleDay();
	const EDayPhase Ph = Director ? Director->GetPhase() : EDayPhase::Starting;
	const bool bBeforeShiftEnd = Ph == EDayPhase::Shift || Ph == EDayPhase::Title || Ph == EDayPhase::Starting || Ph == EDayPhase::Move;
	// The day's remaining swoops are kept across Leaf.Bird 0 and 1: a toggle never buys more.
	if (bEligible && SwoopsLeft > 0 && !bActiveToday && bBeforeShiftEnd)
	{
		bActiveToday = true;
		bDaySummaryLogged = false;
		EnterCircling(false);
	}
	UE_LOG(LogLeafline, Log, TEXT("Leaf.Bird 1: %s"), bActiveToday ? TEXT("the bird hunts today")
		: bEligible && SwoopsLeft <= 0 ? TEXT("no swoops left today") : TEXT("from the next bird day"));
}

void ABirdSystem::SetBaitOn(bool bOn)
{
	Tuning.bBait = bOn;
	if (!bOn) ClearBaits();
	UE_LOG(LogLeafline, Log, TEXT("Leaf.Bait %d"), bOn ? 1 : 0);
}

void ABirdSystem::DiveNow()
{
	bDiveRequested = true;
}

void ABirdSystem::ConsumeRequests(bool bShift)
{
	if (AAntPawn* Ant = DropRequest.Get())
	{
		DropRequest = nullptr;
		if (bShift) DoDrop(Ant);
	}
	DropRequest = nullptr;
	if (bDiveRequested)
	{
		bDiveRequested = false;
		if (bShift) DoDiveNow();
		else UE_LOG(LogLeafline, Warning, TEXT("Leaf.BirdNow: only during a shift"));
	}
}

void ABirdSystem::DoDiveNow()
{
	if (!Tuning.bBird)
	{
		UE_LOG(LogLeafline, Warning, TEXT("Leaf.BirdNow: the bird is off (Leaf.Bird 1)"));
		return;
	}
	if (State == EBirdState::Diving)
	{
		UE_LOG(LogLeafline, Log, TEXT("Leaf.BirdNow: already diving"));
		return;
	}
	if (bGoneForDay)
	{
		UE_LOG(LogLeafline, Log, TEXT("Leaf.BirdNow: the bird left for the day after a puffball burst; it does not dive"));
		return;
	}
	AAntPawn* Ant = nullptr;
	int32 Bait = INDEX_NONE, Laden = 0, InArea = 0;
	float Exposure = 0.f;
	if (!ChooseTarget(Ant, Bait, Exposure, Laden, InArea))
	{
		UE_LOG(LogLeafline, Log, TEXT("Leaf.BirdNow: no target (%d laden ants%s, none on exposed bark with a clear way in); the bird does not dive"), Laden,
			HasHuntArea() ? *FString::Printf(TEXT(", %d of them in its area"), InArea) : TEXT(""));
		return;
	}
	if (!bActiveToday)
	{
		bActiveToday = true;
		bDaySummaryLogged = false;
	}
	UE_LOG(LogLeafline, Log, TEXT("Leaf.BirdNow (at sim %.3f)"), Lines ? Lines->GetSimTime() : 0.0);
	StartDive(Ant, Bait);
}

void ABirdSystem::LogInfo() const
{
	UE_LOG(LogLeafline, Log, TEXT("Bird: %s, day %d %s%s, state %s for %.1f s (next look at %.1f), %d swoops left, today %d swoops, %d knocked off, %d held, %d missed, %d of %d dropped pieces taken, bait %s, %s, visible %d at %s"),
		Tuning.bBird ? TEXT("on") : TEXT("off"), Day, bActiveToday ? TEXT("active") : TEXT("inactive"), bFirstBirdDay ? TEXT(" (first bird day)") : TEXT(""),
		*UEnum::GetValueAsString(State), StateTime, NextLook, SwoopsLeft, Swoops, PiecesTaken, Held, Missed, BaitsTaken, BaitsTaken + Baits.Num(),
		IsBaitOn() ? TEXT("on") : TEXT("off"), bPlaceholder ? TEXT("placeholder") : TEXT("SM_Bird"), bVisShown ? 1 : 0, *VisPos.ToCompactString());
	UE_LOG(LogLeafline, Log, TEXT("Bird: flap amount %.2f, phase %.2f, visible mode %d"), FlapAmount, FMath::Fmod(FlapPhase, 2.f * PI), (int32)VisMode);
	if (Tuning.bHuntOldLines) LogHunt();
	if (Puffballs.Num() > 0 || bGoneForDay) LogPuffballs();
}

// ---------------------------------------------------------------------------------------------------------------------
// Where it hunts (bHuntOldLines): the boughs of the colony's lines, one group per swoop

int32 ABirdSystem::BoughOf(const ATreeActor* InTree, int32 Branch)
{
	if (!InTree) return INDEX_NONE;
	const TArray<FTreeBranch>& Br = InTree->GetSkeleton().Branches;
	if (!Br.IsValidIndex(Branch)) return INDEX_NONE;
	if (Br[Branch].Level >= 3 && Br.IsValidIndex(Br[Branch].Parent)) Branch = Br[Branch].Parent;
	return Br[Branch].Level == 2 ? Branch : INDEX_NONE;
}

void ABirdSystem::LineBoughs(const ATreeActor* InTree, const TArray<FColonyLine>& InLines, TArray<int32>& Out)
{
	Out.Reset();
	for (const FColonyLine& L : InLines)
	{
		const int32 B = LineBoughOf(InTree, L);
		if (B != INDEX_NONE) Out.Add(B);
	}
}

void ABirdSystem::AddHuntBough(int32 Bough, bool bToday)
{
	for (FHuntBough& H : HuntBoughs)
	{
		if (H.Bough != Bough) continue;
		++(bToday ? H.TodayLines : H.YesterdayLines);
		return;
	}
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	if (!Br.IsValidIndex(Bough)) return;
	FHuntBough& H = HuntBoughs.AddDefaulted_GetRef();
	H.Bough = Bough;
	H.Branches.Add(Bough);
	for (int32 c = 0; c < Br.Num(); ++c)
	{
		if (Br[c].Parent == Bough && Br[c].Level > Br[Bough].Level) H.Branches.Add(c);
	}
	FVector Sum = FVector::ZeroVector;
	int32 N = 0;
	for (int32 b : H.Branches)
	{
		for (const FVector& S : Br[b].Samples)
		{
			Sum += S;
			++N;
		}
	}
	H.Mid = N > 0 ? Sum / N : Br[Bough].Bounds.GetCenter();
	// The route stretch: the limb it grows from, from the trunk out to the bough (its ants walk home along it).
	const int32 L = Br[Bough].Parent;
	if (Br.IsValidIndex(L) && Br[L].Level == 1 && Br[L].Samples.Num() > 1)
	{
		H.Limb = L;
		H.LimbEnd = FMath::Clamp(FMath::RoundToInt(Br[Bough].ParentT * float(Br[L].Samples.Num() - 1)), 1, Br[L].Samples.Num() - 1);
	}
	++(bToday ? H.TodayLines : H.YesterdayLines);
}

void ABirdSystem::RefreshHunt()
{
	if (!Lines || !Tree) return;
	const TArray<FColonyLine>& Today = Lines->GetLines();
	if (Today.Num() == HuntLinesSeen) return;
	if (Today.Num() < HuntLinesSeen)
	{
		// Today's lines were cleared without a new day (a debug restart): count them again from none.
		for (FHuntBough& H : HuntBoughs) H.TodayLines = 0;
		HuntBoughs.RemoveAll([](const FHuntBough& H) { return H.YesterdayLines == 0; });
		HuntLinesSeen = 0;
		HuntFocus = INDEX_NONE;
		AreaBranches.Reset();
		AreaBoughs.Reset();
		bWholeCrownLook = false;
	}
	bool bAdded = false;
	for (int32 i = HuntLinesSeen; i < Today.Num(); ++i)
	{
		const int32 B = LineBoughOf(Tree, Today[i]);
		if (B == INDEX_NONE) continue;
		AddHuntBough(B, true);
		bAdded = true;
		if (Tuning.bHuntOldLines) UE_LOG(LogLeafline, Log, TEXT("Bird: line %d's bough %d is watched from now on"), Today[i].Number, B);
	}
	HuntLinesSeen = Today.Num();
	if (!bAdded || !Tuning.bHuntOldLines) return;
	if (HuntFocus == INDEX_NONE) ChooseHuntFocus(TEXT("today's first line to watch"));
	else BuildHuntArea(); // a new bough close to the focus joins its group now; others wait for the next swoop
}

void ABirdSystem::ChooseHuntFocus(const TCHAR* Why)
{
	HuntFocus = INDEX_NONE;
	bWholeCrownLook = false;
	int32 Total = 0;
	for (const FHuntBough& H : HuntBoughs) Total += H.YesterdayLines + H.TodayLines;
	if (Total > 0)
	{
		// Seeded and weighted by lines: a bough with more of the colony's lines is watched more often.
		int32 Pick = Rand.RandRange(0, Total - 1);
		for (int32 i = 0; i < HuntBoughs.Num(); ++i)
		{
			Pick -= HuntBoughs[i].YesterdayLines + HuntBoughs[i].TodayLines;
			if (Pick < 0)
			{
				HuntFocus = i;
				break;
			}
		}
	}
	BuildHuntArea();
	if (!HuntBoughs.IsValidIndex(HuntFocus) || !Tree) return;
	const FVector Base = Tree->GetSkeleton().TrunkBase;
	const FVector Focus = HuntBoughs[HuntFocus].Mid;
	int32 Group = 0, Yest = 0, Tod = 0;
	for (const FHuntBough& H : HuntBoughs)
	{
		if (FVector::Dist(H.Mid, Focus) > FMath::Max(Tuning.HuntGroupRadius, 0.f)) continue;
		++Group;
		Yest += H.YesterdayLines;
		Tod += H.TodayLines;
	}
	UE_LOG(LogLeafline, Log, TEXT("Bird: watches bough %d and %d more near it (%d lines: %d yesterday's, %d today's), %.0f m up, %.0f m out from the trunk, of %d watched boughs (%s)"),
		HuntBoughs[HuntFocus].Bough, Group - 1, Yest + Tod, Yest, Tod, (AreaMid.Z - Base.Z) / 100.0, FVector::Dist2D(AreaMid, Base) / 100.0,
		HuntBoughs.Num(), Why);
}

void ABirdSystem::BuildHuntArea()
{
	AreaBranches.Reset();
	AreaBoughs.Reset();
	AreaBox = FBox(ForceInit);
	AreaMid = FVector::ZeroVector;
	if (!Tree || !HuntBoughs.IsValidIndex(HuntFocus)) return;
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	const FVector Focus = HuntBoughs[HuntFocus].Mid;
	FVector Sum = FVector::ZeroVector;
	float W = 0.f;
	for (int32 h = 0; h < HuntBoughs.Num(); ++h)
	{
		const FHuntBough& H = HuntBoughs[h];
		if (FVector::Dist(H.Mid, Focus) > FMath::Max(Tuning.HuntGroupRadius, 0.f)) continue;
		AreaBoughs.Add(h);
		for (int32 b : H.Branches)
		{
			if (!Br.IsValidIndex(b)) continue;
			AreaBranches.AddUnique(b);
			AreaBox += Br[b].Bounds;
		}
		const float Wt = float(FMath::Max(H.YesterdayLines + H.TodayLines, 1));
		Sum += H.Mid * Wt;
		W += Wt;
	}
	AreaMid = W > 0.f ? Sum / W : Focus;
}

int32 ABirdSystem::GetHuntBandFor(const FVector& AntPos) const
{
	if (!HasHuntArea()) return -1;
	if (IsInHuntArea(AntPos)) return 0;
	const float Dz = float(AreaMid.Z - AntPos.Z);
	const float Around = FMath::Max(Tuning.HuntBandAround, 0.f);
	return Dz < -Around ? 1 : Dz <= Around ? 2 : 3;
}

bool ABirdSystem::GetFocusBoughSpot(FVector& OutPos, FVector& OutAlong) const
{
	if (!Tree || !HuntBoughs.IsValidIndex(HuntFocus)) return false;
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	const int32 B = HuntBoughs[HuntFocus].Bough;
	if (!Br.IsValidIndex(B) || Br[B].Samples.Num() < 3) return false;
	const int32 i = Br[B].Samples.Num() / 2;
	OutAlong = (Br[B].Samples[i + 1] - Br[B].Samples[i - 1]).GetSafeNormal();
	OutPos = Br[B].Samples[i] + FVector(0.f, 0.f, Br[B].SampleRadius[i] + 20.f);
	return true;
}

bool ABirdSystem::IsInHuntArea(const FVector& P) const
{
	if (Tuning.bHuntFollowsLaden)
	{
		// The group's boughs, their twigs and their route stretches.
		if (!HasHuntArea() || !Tree) return false;
		for (int32 h : AreaBoughs)
		{
			if (IsOnHuntBough(h, P, true)) return true;
		}
		return false;
	}
	if (!HasHuntArea() || !Tree || !AreaBox.IsValid) return false;
	const float M = FMath::Max(Tuning.HuntAreaMargin, 0.f);
	if (!AreaBox.ExpandBy(M).IsInsideOrOn(P)) return false;
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	for (int32 b : AreaBranches)
	{
		if (!Br.IsValidIndex(b)) continue;
		const FTreeBranch& B = Br[b];
		if (!B.Bounds.ExpandBy(M).IsInsideOrOn(P)) continue;
		for (int32 i = 1; i < B.Samples.Num(); ++i)
		{
			const FVector C = FMath::ClosestPointOnSegment(P, B.Samples[i - 1], B.Samples[i]);
			const float R = B.SampleRadius.IsValidIndex(i) ? FMath::Max(B.SampleRadius[i - 1], B.SampleRadius[i]) : 0.f;
			if (FVector::Dist(P, C) - R <= M) return true;
		}
	}
	return false;
}

namespace
{
	/** P within Margin of the bark of branch B between samples First and Last. */
	bool NearBranchStretch(const FTreeBranch& B, const FVector& P, float Margin, int32 First, int32 Last)
	{
		First = FMath::Max(First, 1);
		Last = FMath::Min(Last, B.Samples.Num() - 1);
		for (int32 i = First; i <= Last; ++i)
		{
			const FVector C = FMath::ClosestPointOnSegment(P, B.Samples[i - 1], B.Samples[i]);
			const float R = B.SampleRadius.IsValidIndex(i) ? FMath::Max(B.SampleRadius[i - 1], B.SampleRadius[i]) : 0.f;
			if (FVector::Dist(P, C) - R <= Margin) return true;
		}
		return false;
	}
}

bool ABirdSystem::IsOnHuntBough(int32 HuntIndex, const FVector& P, bool bRoute) const
{
	if (!Tree || !HuntBoughs.IsValidIndex(HuntIndex)) return false;
	const FHuntBough& H = HuntBoughs[HuntIndex];
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	const float M = FMath::Max(Tuning.HuntAreaMargin, 0.f);
	for (int32 b : H.Branches)
	{
		if (!Br.IsValidIndex(b) || !Br[b].Bounds.ExpandBy(M).IsInsideOrOn(P)) continue;
		if (NearBranchStretch(Br[b], P, M, 1, Br[b].Samples.Num() - 1)) return true;
	}
	if (bRoute && Br.IsValidIndex(H.Limb) && Br[H.Limb].Bounds.ExpandBy(M).IsInsideOrOn(P))
	{
		if (NearBranchStretch(Br[H.Limb], P, M, 1, H.LimbEnd)) return true;
	}
	return false;
}

void ABirdSystem::ChooseFocusByLaden(bool bAtLook, const TCHAR* Why)
{
	if (!Tree || !Wind || HuntBoughs.Num() == 0) return;
	// Each laden ant: which watched boughs it is on (bark, twigs or route stretch) and whether the bird can reach it, by the
	// target pick's own test (exposed, a clear way in).
	TArray<AAntPawn*> Laden;
	GatherLaden(Laden);
	const int32 NB = HuntBoughs.Num();
	TArray<int32> OnBough;       // laden ants on each bough
	TArray<TArray<int32>> Ants;  // which ants, per bough
	OnBough.SetNumZeroed(NB);
	Ants.SetNum(NB);
	TArray<bool> Reach;
	Reach.SetNumZeroed(Laden.Num());
	int32 OnAny = 0;
	for (int32 a = 0; a < Laden.Num(); ++a)
	{
		const UAntMovementComponent* M = Laden[a]->GetAntMovement();
		const FVector P = M->GetSurfacePosition();
		bool bOn = false;
		for (int32 h = 0; h < NB; ++h)
		{
			if (!IsOnHuntBough(h, P, true)) continue;
			++OnBough[h];
			Ants[h].Add(a);
			bOn = true;
		}
		if (!bOn) continue;
		++OnAny;
		const float E = Wind->GetExposure(P, M->GetSurfaceNormal());
		FVector Dir;
		Reach[a] = LeafExposure::IsExposed(E) && FindApproach(P, M->GetSurfaceNormal(), PassGapAt(P, false), Dir);
	}
	// A focus is eligible when its group (watched boughs within HuntGroupRadius) holds a reachable laden ant; it is weighted
	// by the laden ants on its own bough, so a group is chosen in proportion to the ants in it.
	const float Rad = FMath::Max(Tuning.HuntGroupRadius, 0.f);
	TArray<int32> Weight, GroupLaden, GroupReach;
	Weight.SetNumZeroed(NB);
	GroupLaden.SetNumZeroed(NB);
	GroupReach.SetNumZeroed(NB);
	int32 Total = 0;
	for (int32 i = 0; i < NB; ++i)
	{
		TSet<int32> InGroup;
		for (int32 h = 0; h < NB; ++h)
		{
			if (FVector::Dist(HuntBoughs[h].Mid, HuntBoughs[i].Mid) > Rad) continue;
			for (int32 a : Ants[h]) InGroup.Add(a);
		}
		GroupLaden[i] = InGroup.Num();
		for (int32 a : InGroup) GroupReach[i] += Reach[a] ? 1 : 0;
		if (GroupReach[i] > 0) Weight[i] = OnBough[i];
		Total += Weight[i];
	}
	FString Counts;
	for (int32 i = 0; i < NB; ++i)
	{
		if (OnBough[i] > 0 || GroupLaden[i] > 0) Counts += FString::Printf(TEXT(" %d:%d/%d/%d"), HuntBoughs[i].Bough, OnBough[i], GroupLaden[i], GroupReach[i]);
	}
	if (Total <= 0)
	{
		if (!bAtLook)
		{
			// Nobody laden on any group at the circle's start: watch by lines, as before, until the first look.
			ChooseHuntFocus(Why);
			return;
		}
		if (!bWholeCrownLook)
		{
			UE_LOG(LogLeafline, Log, TEXT("Bird look: no watched group holds a laden ant it can reach (%d laden, %d on watched boughs); the whole crown this look (bough:on/group/reachable%s)"),
				Laden.Num(), OnAny, Counts.IsEmpty() ? TEXT(" none") : *Counts);
		}
		bWholeCrownLook = true;
		return;
	}
	int32 Pick = Rand.RandRange(0, Total - 1);
	int32 Chosen = INDEX_NONE;
	for (int32 i = 0; i < NB; ++i)
	{
		Pick -= Weight[i];
		if (Pick < 0)
		{
			Chosen = i;
			break;
		}
	}
	const bool bChanged = Chosen != HuntFocus || bWholeCrownLook;
	HuntFocus = Chosen;
	bWholeCrownLook = false;
	BuildHuntArea();
	const FVector Base = Tree->GetSkeleton().TrunkBase;
	UE_LOG(LogLeafline, Log, TEXT("Bird look: watches bough %d's group%s (%d laden in it, %d it can reach; %d laden, %d on watched boughs), %.0f m up, %.0f m out (%s; bough:on/group/reachable%s)"),
		HuntBoughs[Chosen].Bough, bChanged ? TEXT("") : TEXT(" again"), GroupLaden[Chosen], GroupReach[Chosen], Laden.Num(), OnAny,
		(AreaMid.Z - Base.Z) / 100.0, FVector::Dist2D(AreaMid, Base) / 100.0, Why, *Counts);
}

void ABirdSystem::LogHunt() const
{
	const FVector Base = Tree ? Tree->GetSkeleton().TrunkBase : FVector::ZeroVector;
	UE_LOG(LogLeafline, Log, TEXT("Bird area: bHuntOldLines %d, %d boughs watched (%d from yesterday's lines, %d of today's lines counted), %s, margin %.0f cm, group radius %.0f cm"),
		Tuning.bHuntOldLines ? 1 : 0, HuntBoughs.Num(), NumYesterdayBoughs, HuntLinesSeen,
		HasHuntArea() ? *FString::Printf(TEXT("area of %d branches round %s (%.0f m up, %.0f m out)"), AreaBranches.Num(), *AreaMid.ToCompactString(),
			(AreaMid.Z - Base.Z) / 100.0, FVector::Dist2D(AreaMid, Base) / 100.0) : TEXT("no area: the whole crown"),
		Tuning.HuntAreaMargin, Tuning.HuntGroupRadius);
	for (int32 i = 0; i < HuntBoughs.Num(); ++i)
	{
		const FHuntBough& H = HuntBoughs[i];
		UE_LOG(LogLeafline, Log, TEXT("  bough %d: %d yesterday's lines, %d today's, %d twigs, middle %.0f m up, %.0f m out%s"), H.Bough, H.YesterdayLines,
			H.TodayLines, H.Branches.Num() - 1, (H.Mid.Z - Base.Z) / 100.0, FVector::Dist2D(H.Mid, Base) / 100.0,
			i == HuntFocus ? TEXT(" (focus)") : AreaBranches.Contains(H.Bough) ? TEXT(" (in the focus group)") : TEXT(""));
	}
	TArray<AAntPawn*> Laden;
	GatherLaden(Laden);
	for (const AAntPawn* A : Laden)
	{
		const FVector P = A->GetAntMovement()->GetSurfacePosition();
		const float E = Wind ? Wind->GetExposure(P, A->GetAntMovement()->GetSurfaceNormal()) : 0.f;
		UE_LOG(LogLeafline, Log, TEXT("  laden %s at %.0f m up: exposure %.2f, %s"), *Describe(A), (P.Z - Base.Z) / 100.0, E,
			HasHuntArea() ? (IsInHuntArea(P) ? TEXT("in the area") : TEXT("outside the area")) : TEXT("(no area)"));
	}
}

void ABirdSystem::LogTargetChoice() const
{
	TArray<AAntPawn*> Laden;
	GatherLaden(Laden);
	const float Pref = FMath::Clamp(Tuning.PlayerPreference, 0.f, 1.f);
	for (AAntPawn* A : Laden)
	{
		const UAntMovementComponent* M = A->GetAntMovement();
		const FVector P = M->GetSurfacePosition();
		const float E = Wind ? Wind->GetExposure(P, M->GetSurfaceNormal()) : 0.f;
		const bool bOwn = IsPlayersOwn(A);
		FVector Dir;
		const bool bWay = FindApproach(P, M->GetSurfaceNormal(), PassGapAt(P, false), Dir);
		UE_LOG(LogLeafline, Log, TEXT("Bird pick: candidate %s: exposure %.2f (%s), %s, rank %.2f, way in %s%s"), *Describe(A), E,
			LeafExposure::IsExposed(E) ? TEXT("exposed") : TEXT("not exposed"), bOwn ? TEXT("the player's own") : TEXT("not the player's"),
			E + (bOwn ? Pref : 0.f), bWay ? TEXT("clear") : TEXT("blocked"),
			!HasHuntArea() ? TEXT("") : IsInHuntArea(P) ? TEXT(", in the area") : TEXT(", outside the area"));
	}
	AAntPawn* Ant = nullptr;
	int32 Bait = INDEX_NONE, NumLaden = 0, InArea = 0;
	float E = 0.f;
	if (ChooseTarget(Ant, Bait, E, NumLaden, InArea))
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird pick: would dive at %s (exposure %.2f)"), Bait != INDEX_NONE ? TEXT("the dropped piece") : *Describe(Ant), E);
	}
	else
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird pick: no target (%d laden ants)"), NumLaden);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Cover (Leaf.BirdCover): which bark the bird can reach, by the schedule's own checks

namespace
{
	struct FBarkSample
	{
		FVector P = FVector::ZeroVector;
		FVector N = FVector::UpVector;
		FVector Along = FVector::ForwardVector;
		int32 Branch = INDEX_NONE;
	};

	/** The survey's branches: 0 the trunk, 1 limbs (no stubs), 2 leafy boughs and twigs (where lines and laden ants are). */
	void CoverPools(const ATreeActor* Tree, TArray<int32> (&Pools)[3])
	{
		const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
		for (int32 b = 0; b < Br.Num(); ++b)
		{
			const FTreeBranch& B = Br[b];
			if (B.Samples.Num() < 3) continue;
			if (B.Level == 0) Pools[0].Add(b);
			else if (B.Level == 1 && !B.bStub) Pools[1].Add(b);
			else if ((B.Level == 2 || B.Level == 3) && B.bLeafy) Pools[2].Add(b);
		}
	}

	/** A random point on the bark of a random branch of Pool (uniform over the pool, along it and round it), on the walking
	 *  field, kept only where that branch's own surface is the one underneath (not a neighbour, a junction or the ground). */
	bool SampleBark(const ATreeActor* Tree, const TArray<int32>& Pool, FRandomStream& R, double MinZ, FBarkSample& Out)
	{
		if (Pool.Num() == 0) return false;
		const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
		const FTreeField& F = Tree->GetField();
		for (int32 Try = 0; Try < 20; ++Try)
		{
			const int32 b = Pool[R.RandRange(0, Pool.Num() - 1)];
			const FTreeBranch& B = Br[b];
			const int32 i = R.RandRange(1, B.Samples.Num() - 2);
			const float A = R.FRandRange(0.f, 2.f * PI);
			if (B.Samples[i].Z < MinZ) continue;
			const FVector Axis = (B.Samples[i + 1] - B.Samples[i - 1]).GetSafeNormal();
			FVector U = FVector::CrossProduct(Axis, FVector::UpVector);
			if (U.SizeSquared() < 1e-4) U = FVector::CrossProduct(Axis, FVector::RightVector);
			U.Normalize();
			const FVector V = FVector::CrossProduct(Axis, U).GetSafeNormal();
			FVector P = B.Samples[i] + (U * FMath::Cos(A) + V * FMath::Sin(A)) * (B.SampleRadius[i] + 30.f);
			FVector N;
			if (!F.Project(P, N, 0.0)) continue;
			if (FMath::Abs(F.BranchDistance(b, P)) > 20.0) continue;
			Out.P = P;
			Out.N = N;
			Out.Along = Axis;
			Out.Branch = b;
			return true;
		}
		return false;
	}

	/** Which way the bark faces: 0 down (the underside), 1 lower flank, 2 side, 3 top. */
	int32 FacingKind(const FVector& N) { return N.Z <= -0.7f ? 0 : N.Z <= -0.25f ? 1 : N.Z < 0.25f ? 2 : 3; }
	/** 0 windward, 1 across the wind, 2 lee. */
	int32 WindKind(const FVector& N, const FVector& W)
	{
		const float F = FVector::DotProduct(N, -W);
		return F > 0.25f ? 0 : F >= -0.25f ? 1 : 2;
	}
	/** Wood straight above the point within 15 m (a bough overhead, or the point's own branch when it is the underside). */
	bool WoodAbove(const ATreeActor* Tree, const FBarkSample& S)
	{
		double Hit = 1.0;
		const FVector From = S.P + S.N * 15.f;
		return Tree->GetField().March(From, From + FVector(0.f, 0.f, 1500.f), 5.0, Hit);
	}
}

void ABirdSystem::LogCoverSurvey(int32 Samples, int32 InSeed) const
{
	if (!Tree || !Wind || !Tree->GetField().IsValid())
	{
		UE_LOG(LogLeafline, Warning, TEXT("Leaf.BirdCover: needs a grown tree and the wind"));
		return;
	}
	const double T0 = FPlatformTime::Seconds();
	const FVector W = Wind->GetDirection().GetSafeNormal2D();
	const double MinZ = Tree->GetSkeleton().TrunkBase.Z + 500.0;
	TArray<int32> Pools[3];
	CoverPools(Tree, Pools);
	FRandomStream R(InSeed);
	struct FRow { int32 N = 0, Exposed = 0, Target = 0, Blocked = 0, Below = 0, Level = 0, Above = 0; };
	FRow Rows[3][7];
	FRow Overhead[2][2]; // limbs, boughs and twigs: [bark facing down or not][wood within 15 m straight above or not]
	const float Gap = Tuning.PassHeight;
	for (int32 s = 0; s < FMath::Max(Samples, 1); ++s)
	{
		const int32 G = s % 3;
		FBarkSample S;
		if (!SampleBark(Tree, Pools[G], R, MinZ, S)) continue;
		const float E = Wind->GetExposure(S.P, S.N);
		const bool bExp = LeafExposure::IsExposed(E);
		FVector Dir = S.N;
		const bool bWay = FindApproach(S.P, S.N, Gap, Dir);
		const bool bTarget = bExp && bWay;
		auto Add = [&](FRow& Row)
		{
			++Row.N;
			Row.Exposed += bExp ? 1 : 0;
			Row.Target += bTarget ? 1 : 0;
			Row.Blocked += bExp && !bWay ? 1 : 0;
			if (bTarget) ++(Dir.Z < -0.17f ? Row.Below : Dir.Z <= 0.17f ? Row.Level : Row.Above);
		};
		Add(Rows[G][FacingKind(S.N)]);
		Add(Rows[G][4 + WindKind(S.N, W)]);
		if (G > 0) Add(Overhead[S.N.Z <= -0.25f ? 1 : 0][WoodAbove(Tree, S) ? 1 : 0]);
	}
	UE_LOG(LogLeafline, Log, TEXT("Bird cover survey: %d bark points (seed %d) in %.1f s, wind toward yaw %.0f. exposed: exposure >= %.2f, what the bird sees; way in: a corridor clear of wood to the pass (FindApproach, gap %.0f cm); target: both. Of the targets, the bird comes from below / level / above: the corridor rises from the pass toward the bird by < -10, -10..10, > 10 degrees."),
		Samples, InSeed, FPlatformTime::Seconds() - T0, FMath::RadiansToDegrees(FMath::Atan2(W.Y, W.X)), LeafExposure::PartlyBelow, Gap);
	const TCHAR* Groups[] = { TEXT("trunk"), TEXT("limbs"), TEXT("boughs and twigs") };
	const TCHAR* Kinds[] = { TEXT("facing down (underside)"), TEXT("lower flank"), TEXT("side"), TEXT("top"), TEXT("windward"), TEXT("across the wind"), TEXT("lee") };
	auto Line = [](const FString& Label, const FRow& Row)
	{
		if (Row.N == 0) return;
		UE_LOG(LogLeafline, Log, TEXT("  %-46s %5d points: exposed %3d%%, target %3d%% (%d), exposed but no way in %d; targets from below %d, level %d, above %d"),
			*Label, Row.N, 100 * Row.Exposed / Row.N, 100 * Row.Target / Row.N, Row.Target, Row.Blocked, Row.Below, Row.Level, Row.Above);
	};
	for (int32 G = 0; G < 3; ++G)
	{
		for (int32 K = 0; K < 7; ++K) Line(FString::Printf(TEXT("%s, %s"), Groups[G], Kinds[K]), Rows[G][K]);
	}
	const TCHAR* Down[] = { TEXT("limbs to twigs, facing up or sideways"), TEXT("limbs to twigs, facing down") };
	for (int32 D = 0; D < 2; ++D)
	{
		Line(FString::Printf(TEXT("%s, no wood above"), Down[D]), Overhead[D][0]);
		Line(FString::Printf(TEXT("%s, wood above"), Down[D]), Overhead[D][1]);
	}
}

bool ABirdSystem::FindCoverSpot(const FString& Kind, int32 Index, int32 InSeed, FVector& OutPos, FVector& OutNormal, FVector& OutAlong) const
{
	if (!Tree || !Wind || !Tree->GetField().IsValid()) return false;
	const FString K = Kind.ToLower();
	const FVector W = Wind->GetDirection().GetSafeNormal2D();
	TArray<int32> Pools[3];
	CoverPools(Tree, Pools);
	const bool bTrunk = K == TEXT("lee") || K == TEXT("windward");
	const double MinZ = Tree->GetSkeleton().TrunkBase.Z + 500.0;
	FRandomStream R(InSeed);
	int32 Found = 0;
	for (int32 s = 0; s < 20000; ++s)
	{
		FBarkSample S;
		if (!SampleBark(Tree, Pools[bTrunk ? 0 : 2], R, MinZ, S)) continue;
		const float E = Wind->GetExposure(S.P, S.N);
		const float Fw = FVector::DotProduct(S.N, -W);
		bool bOk = false;
		if (K == TEXT("under")) bOk = S.N.Z <= -0.8f;
		else if (K == TEXT("flank")) bOk = S.N.Z <= -0.25f && S.N.Z > -0.7f && LeafExposure::IsExposed(E);
		else if (K == TEXT("top")) bOk = S.N.Z >= 0.7f && LeafExposure::IsExposed(E);
		else if (K == TEXT("lee")) bOk = Fw < -0.6f;
		else if (K == TEXT("windward")) bOk = Fw > 0.6f && LeafExposure::IsExposed(E);
		else if (K == TEXT("overhead")) bOk = S.N.Z > 0.3f && LeafExposure::IsExposed(E) && WoodAbove(Tree, S);
		if (!bOk || Found++ < Index) continue;
		OutPos = S.P;
		OutNormal = S.N;
		OutAlong = S.Along;
		FVector Dir = S.N;
		const bool bWay = FindApproach(S.P, S.N, Tuning.PassHeight, Dir);
		UE_LOG(LogLeafline, Log, TEXT("Leaf.BirdCover try %s %d: branch %d (level %d) at %s, normal %s, exposure %.2f (%s), way in %s%s"), *K, Index, S.Branch,
			Tree->GetSkeleton().Branches[S.Branch].Level, *S.P.ToCompactString(), *S.N.ToCompactString(), E,
			LeafExposure::IsExposed(E) ? TEXT("exposed") : TEXT("not exposed"), bWay ? TEXT("clear along ") : TEXT("blocked"),
			bWay ? *Dir.ToCompactString() : TEXT(""));
		return true;
	}
	return false;
}

bool ABirdSystem::FindRoundSpots(int32 Index, int32 InSeed, FVector& OutSide, FVector& OutSideN, FVector& OutUnder, FVector& OutUnderN, FVector& OutAlong) const
{
	if (!Tree || !Wind || !Tree->GetField().IsValid()) return false;
	const FVector W = Wind->GetDirection().GetSafeNormal2D();
	TArray<int32> Pools[3];
	CoverPools(Tree, Pools);
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	const FTreeField& F = Tree->GetField();
	const double MinZ = Tree->GetSkeleton().TrunkBase.Z + 500.0;
	FRandomStream R(InSeed);
	int32 Found = 0;
	auto OnBranch = [&](int32 b, const FVector& C, const FVector& Radial, float Rad, FVector& P, FVector& N)
	{
		P = C + Radial * (Rad + 30.f);
		return F.Project(P, N, 0.0) && FMath::Abs(F.BranchDistance(b, P)) <= 20.0;
	};
	for (int32 s = 0; s < 40000 && Pools[2].Num() > 0; ++s)
	{
		const int32 b = Pools[2][R.RandRange(0, Pools[2].Num() - 1)];
		const FTreeBranch& B = Br[b];
		const int32 i = R.RandRange(1, B.Samples.Num() - 2);
		if (B.Samples[i].Z < MinZ) continue;
		const FVector Axis = (B.Samples[i + 1] - B.Samples[i - 1]).GetSafeNormal();
		const FVector Wp = FVector::VectorPlaneProject(-W, Axis).GetSafeNormal();
		const FVector Dn = FVector::VectorPlaneProject(-FVector::UpVector, Axis).GetSafeNormal();
		if (Wp.IsNearlyZero() || Dn.IsNearlyZero()) continue;
		FVector P1, N1, P2, N2;
		if (!OnBranch(b, B.Samples[i], Wp, B.SampleRadius[i], P1, N1)) continue;
		if (!OnBranch(b, B.Samples[i], (Dn * 0.85f + Wp * 0.35f).GetSafeNormal(), B.SampleRadius[i], P2, N2)) continue;
		if (N2.Z > -0.7f || FVector::Dist(P1, P2) > 100.f) continue;
		const float E1 = Wind->GetExposure(P1, N1), E2 = Wind->GetExposure(P2, N2);
		if (!LeafExposure::IsExposed(E1) || !LeafExposure::IsExposed(E2)) continue;
		FVector D1;
		const float Gap = Tuning.PassHeight;
		if (!FindApproach(P1, N1, Gap, D1)) continue;
		const bool bOldClear = IsCorridorClear(P2 + N2 * (Gap + BirdBelow()), D1);
		const bool bNewClear = IsWayInClear(P2, N2, Gap, D1);
		if (!bOldClear || bNewClear) continue;
		if (Found++ < Index) continue;
		OutSide = P1;
		OutSideN = N1;
		OutUnder = P2;
		OutUnderN = N2;
		OutAlong = Axis;
		UE_LOG(LogLeafline, Log, TEXT("Leaf.BirdCover spots %d: branch %d (level %d, radius %.0f cm); side %s normal %s exposure %.2f, way in %s; underside %s normal %s exposure %.2f, %.0f cm away: the old corridor check %s, the cover rule %s"),
			Index, b, B.Level, B.SampleRadius[i], *P1.ToCompactString(), *N1.ToCompactString(), E1, *D1.ToCompactString(), *P2.ToCompactString(),
			*N2.ToCompactString(), E2, FVector::Dist(P1, P2), bOldClear ? TEXT("passes") : TEXT("fails"), bNewClear ? TEXT("passes") : TEXT("fails"));
		return true;
	}
	return false;
}

// ---------------------------------------------------------------------------------------------------------------------
// Bait (tier 2)

bool ABirdSystem::CanDrop(const AAntPawn* Ant) const
{
	if (!IsBaitOn() || !IsPresent() || !InShift() || !Ant || !Ant->IsCarrying() || Ant->IsVanishing() || Ant->IsRecruit()) return false;
	const UAntMovementComponent* M = Ant->GetAntMovement();
	const EAntState S = M ? M->GetState() : EAntState::Falling;
	return S == EAntState::Walking || S == EAntState::Gripping || S == EAntState::Riding;
}

bool ABirdSystem::DropPiece(AAntPawn* Ant)
{
	if (!CanDrop(Ant)) return false;
	DropRequest = Ant;
	return true;
}

void ABirdSystem::DoDrop(AAntPawn* Ant)
{
	if (!CanDrop(Ant))
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird bait: the drop is no longer possible at this step"));
		return;
	}
	const UAntMovementComponent* M = Ant->GetAntMovement();
	FBirdBait B;
	B.Normal = M->GetSurfaceNormal();
	B.Pos = M->GetSurfacePosition();
	B.Diameter = Ant->DiameterForSize(Ant->GetCarriedSize());
	B.Exposure = Wind ? Wind->GetExposure(B.Pos, B.Normal) : 0.f;
	if (CylinderMesh)
	{
		// The piece lying flat on the bark: a thin green disc.
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(CylinderMesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetAbsolute(true, true, true);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		const float S = B.Diameter / 100.f;
		C->SetWorldLocationAndRotation(B.Pos + B.Normal * 2.5f, FRotationMatrix::MakeFromZ(B.Normal).ToQuat());
		C->SetWorldScale3D(FVector(S, S * 0.85f, 0.03f));
		if (BasicMaterial)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BasicMaterial, C);
			MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.12f, 0.36f, 0.06f));
			C->SetMaterial(0, MID);
		}
		B.Mesh = C;
	}
	UE_LOG(LogLeafline, Log, TEXT("Bird bait: %s drops its piece (%.1f) at %s, exposure %.2f (%s)"), *Describe(Ant), Ant->GetCarriedMass(),
		*B.Pos.ToCompactString(), B.Exposure, LeafExposure::IsExposed(B.Exposure) ? TEXT("in the bird's view") : TEXT("sheltered: the bird does not see it"));
	Baits.Add(B);
	Ant->DropCarried();
	const double PassIn = FMath::Max(DiveWarn - StateTime, 0.0);
	// The cover rule: a piece under cover (exposed to the wind, but no way in from above) does not turn the bird.
	FVector BaitDir;
	const bool bReach = !Tuning.bCoverAtPass || FindApproach(B.Pos, B.Normal, PassGapAt(B.Pos, true), BaitDir);
	if (State == EBirdState::Diving && TargetBait == INDEX_NONE && LeafExposure::IsExposed(B.Exposure) && !bReach)
	{
		UE_LOG(LogLeafline, Log, TEXT("Bird: no way in to the dropped piece (it lies under cover); it keeps to its target and the piece stays"));
	}
	else if (State == EBirdState::Diving && TargetBait == INDEX_NONE && LeafExposure::IsExposed(B.Exposure) && PassIn < Tuning.CommitSeconds)
	{
		// Too late to turn (decided on the fixed step, so the same in every run): the pass goes on at its target, and the
		// piece stays on the bark for the bird's next look.
		UE_LOG(LogLeafline, Log, TEXT("Bird: too late to turn (pass in %.2f s, committed in the last %.1f s); the dropped piece stays as bait"),
			PassIn, Tuning.CommitSeconds);
	}
	else if (State == EBirdState::Diving && TargetBait == INDEX_NONE && LeafExposure::IsExposed(B.Exposure))
	{
		// A piece lying in the open beats every ant, also in the middle of a dive: the bird takes it and stays away.
		// The visible curve is read where it is now, before the target and approach change.
		const bool bVisDive = VisMode == VisDive && VisDiveSerial == DiveSerial;
		FVector CurVel = FVector::ZeroVector;
		const FVector CurPos = bVisDive ? DiveCurveAt(StateTime, &CurVel) : FVector::ZeroVector;
		TargetBait = Baits.Num() - 1;
		Target = nullptr;
		TargetLastPos = B.Pos;
		TargetLastNormal = B.Normal;
		ChooseApproach();
		if (bVisDive)
		{
			// Continue from here with the curve's own velocity, reaching the new pass at the original scheduled time.
			DiveRetargetTime = StateTime;
			DiveFrom = CurPos;
			DiveFromVel = CurVel;
			const float Remaining = FMath::Max(float(DiveWarn - DiveRetargetTime), 0.35f);
			DiveCtrl = DiveFrom + DiveFromVel * (Remaining / 3.f);
		}
		if (bVisDive)
		{
			// Display check: where the drawn bird was last frame against the curve now, and the speed it carries into the turn.
			UE_LOG(LogLeafline, Log, TEXT("Bird: turns to the dropped piece (pass in %.1f s; curve %.0f cm from the drawn bird, %.1f m/s into the turn, last frame %.1f m/s)"),
				PassIn, FVector::Dist(CurPos, VisPos), CurVel.Size() / 100.f, VisVel.Size() / 100.f);
		}
		else
		{
			UE_LOG(LogLeafline, Log, TEXT("Bird: turns to the dropped piece (pass in %.1f s)"), PassIn);
		}
		OnTargetPicked.Broadcast(this, nullptr, float(PassIn));
	}
}

void ABirdSystem::ClearBaits()
{
	for (FBirdBait& B : Baits)
	{
		if (UStaticMeshComponent* C = B.Mesh.Get()) C->DestroyComponent();
	}
	Baits.Reset();
	if (TargetBait != INDEX_NONE) TargetBait = INDEX_NONE;
}

// ---------------------------------------------------------------------------------------------------------------------
// The visible bird: follows the schedule, never feeds back into it.

void ABirdSystem::PlaySound(const TCHAR* Name, const TCHAR* Fallback, float Volume, const FVector& At) const
{
	if (Lines && Lines->GetSpeedFactor() > 20.f) return; // a fast-forward runs many seconds a frame
	const bool bHave = FCString::Strcmp(Name, TEXT("bird_call")) == 0 ? bHasCallSound : bHasPassSound;
	LeafSound::PlayAt(this, bHave ? Name : Fallback, At, Volume);
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const FVector Ear = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : At;
	UE_LOG(LogLeafline, Log, TEXT("Bird: sound %s at the bird, %.0f m from the camera"), bHave ? Name : Fallback, FVector::Dist(At, Ear) / 100.0);
}

float ABirdSystem::BirdHalfSpan() const
{
	// The placeholder has no wings, but keeps the room the real bird needs.
	const FVector Ext = ModelBox.GetExtent();
	return FMath::Max(Ext.X, Ext.Y) * FMath::Max(Tuning.BirdScale, 0.1f);
}

float ABirdSystem::BirdBelow() const
{
	const float S = FMath::Max(Tuning.BirdScale, 0.1f);
	return bPlaceholder ? 7.f * S : FMath::Max(-ModelBox.Min.Z, 1.f) * S;
}

float ABirdSystem::BirdTipFall() const
{
	// M_Bird at FlapAmount 1: the tips fall to 30 cm below the shoulder line at the nominal size (Art/Blender/README.md).
	return 30.f * FMath::Max(Tuning.BirdScale, 0.1f);
}

float ABirdSystem::PassGapAt(const FVector& At, bool bBait) const
{
	// Never closer than PassHeight to the bark, and always clear of the tallest piece carried near the target.
	float Gap = Tuning.PassHeight;
	if (!bBait)
	{
		TArray<AAntPawn*> Laden;
		GatherLaden(Laden);
		for (const AAntPawn* A : Laden)
		{
			if (FVector::Dist(A->GetAntMovement()->GetSurfacePosition(), At) > 2.f * Tuning.HitRadius + 200.f) continue;
			Gap = FMath::Max(Gap, A->DiameterForSize(A->GetCarriedSize()) + 10.f + Tuning.PieceClearance);
		}
	}
	return Gap;
}

FVector ABirdSystem::TargetSurfacePos(FVector* OutNormal) const
{
	if (Baits.IsValidIndex(TargetBait))
	{
		if (OutNormal) *OutNormal = Baits[TargetBait].Normal;
		return Baits[TargetBait].Pos;
	}
	if (const AAntPawn* A = Target.Get())
	{
		if (const UAntMovementComponent* M = A->GetAntMovement())
		{
			if (OutNormal) *OutNormal = M->GetSurfaceNormal();
			return M->GetSurfacePosition();
		}
	}
	if (OutNormal) *OutNormal = TargetLastNormal;
	return TargetLastPos;
}

bool ABirdSystem::CircleAnchorNow(FVector& OutAnchor, FVector& OutDir) const
{
	FVector Upwind = Wind ? -Wind->GetDirection().GetSafeNormal2D() : FVector::ForwardVector;
	if (Upwind.IsNearlyZero()) Upwind = FVector::ForwardVector;
	if (HasHuntArea())
	{
		// Beside the watched part of the tree: out from the trunk through the area's middle, leaning upwind.
		const FVector Base = Tree ? Tree->GetSkeleton().TrunkBase : FVector::ZeroVector;
		FVector Radial = (AreaMid - Base).GetSafeNormal2D();
		if (Radial.IsNearlyZero()) Radial = Upwind;
		const FVector Dir = (Radial + Upwind * FMath::Max(Tuning.HuntCircleUpwind, 0.f)).GetSafeNormal2D();
		OutAnchor = AreaMid;
		OutDir = Dir.IsNearlyZero() ? Radial : Dir;
		return true;
	}
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Followed = PC ? PC->GetPawn() : nullptr;
	OutDir = Upwind;
	if (!Followed) return false;
	OutAnchor = Followed->GetActorLocation();
	return true;
}

void ABirdSystem::ComputeCircle(const FVector& Anchor, const FVector& Dir)
{
	// Out from the anchor (upwind of the followed ant, not the trunk: from the nest that was 40 m and more away; or out
	// beyond the watched area), a little above it, out until the whole circle keeps clear of branches and their leaves.
	// The grove stands 220 m and more out, far beyond.
	const FVector Base = Tree ? Tree->GetSkeleton().TrunkBase : FVector::ZeroVector;
	CircleAnchor = Anchor;
	CircleHeight = FMath::Max(Tuning.MinCircleHeight, float(Anchor.Z - Base.Z) + Tuning.CircleAbove);
	CircleR = FMath::Max(Tuning.CircleRadius, 300.f);
	const FVector Axis(Anchor.X, Anchor.Y, Base.Z + CircleHeight);
	FVector Upwind = Dir.GetSafeNormal2D();
	if (Upwind.IsNearlyZero()) Upwind = FVector::ForwardVector;
	float Dist = Tuning.CircleDistance;
	if (Tree && Tree->GetField().IsValid())
	{
		const double Need = Tuning.ClearMargin + BirdHalfSpan();
		for (int32 k = 0; k < 24; ++k)
		{
			const FVector C = Axis + Upwind * Dist;
			bool bClear = true;
			for (int32 i = 0; i < 24 && bClear; ++i)
			{
				const float A = 2.f * PI * i / 24.f;
				bClear = Tree->GetField().DistanceMT(C + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * CircleR) >= Need;
			}
			if (bClear) break;
			Dist += 500.f;
		}
	}
	CircleCenter = Axis + Upwind * Dist;
}

void ABirdSystem::SetVisible(bool bVisible)
{
	if (bVisShown == bVisible) return;
	bVisShown = bVisible;
	BirdMesh->SetHiddenInGame(!bVisible);
}

void ABirdSystem::BeginVisualDive()
{
	// The way in (ApproachDir) and the pull-up distance (DiveGap) are the schedule's (ChooseApproach): the visible bird
	// only flies them.
	FVector N;
	TargetSurfacePos(&N);
	const FVector Pp = PassPoint();
	UpdateExitTangent(N);
	if (!bVisShown || VisMode == VisHidden)
	{
		// Out of sight (away): it comes in from far upwind of its target.
		VisPos = Pp + ApproachDir * (Tuning.ApproachDistance * 2.5f) + FVector(0, 0, 900);
		VisVel = -ApproachDir * Tuning.GlideSpeed;
		VisRot = FRotationMatrix::MakeFromXZ(-ApproachDir, FVector::UpVector).ToQuat();
	}
	DiveFrom = VisPos;
	DiveFromVel = VisVel;
	DiveRetargetTime = -1.0;
	DiveCtrl = DiveFrom + DiveFromVel.GetSafeNormal() * FMath::Min(FVector::Dist(DiveFrom, Pp) * 0.35f, 1500.f);
	if (Tree && Tree->GetField().IsValid())
	{
		// Sweep the turn-in (the curve out to the start of the straight run in) with the bird's half span: if it would
		// pass near wood, swing wide, out along the approach first.
		const FVector B2 = Pp + ApproachDir * Tuning.ApproachDistance;
		const float Need = BirdHalfSpan() * 0.8f;
		for (int32 i = 0; i <= 24; ++i)
		{
			const float U = i / 24.f;
			if (Tree->GetField().DistanceMT(Bezier(DiveFrom, DiveCtrl, B2, B2, U)) < Need)
			{
				DiveCtrl = Pp + ApproachDir * (Tuning.ApproachDistance * 2.f) + FVector(0, 0, 600);
				break;
			}
		}
	}
	VisMode = VisDive;
	VisModeTime = 0.f;
	SetVisible(true);
	PlaySound(TEXT("bird_call"), TEXT("gust_warning"), Tuning.CallVolume, VisPos);
}

FVector ABirdSystem::DiveCurveAt(double T, FVector* OutVel, float* OutS) const
{
	const FVector Pp = PassPoint();
	const bool bRetargeted = DiveRetargetTime >= 0.0;
	const float Duration = bRetargeted ? FMath::Max(float(DiveWarn - DiveRetargetTime), 0.35f)
		: FMath::Max(DiveWarn, 0.1f);
	const float SRaw = float((T - (bRetargeted ? DiveRetargetTime : 0.0)) / Duration);
	const float S = FMath::Clamp(SRaw, 0.f, 1.f);
	const FVector B2 = Pp + ApproachDir * Tuning.ApproachDistance;
	const float L = FMath::Max(FVector::Dist(DiveFrom, Pp), 1.f);
	// The rebuilt curve's first control already encodes velocity over its remaining duration.
	const float M0 = bRetargeted ? 1.f : FMath::Clamp(DiveFromVel.Size() * DiveWarn / L, 0.f, 1.5f);
	// Hermite in time: it leaves the circle at its gliding speed, speeds up, and flares to a stop at the pass.
	const float UH = (3.f * S * S - 2.f * S * S * S) + M0 * (S * S * S - 2.f * S * S + S);
	const float U = FMath::Clamp(UH, 0.f, 1.f);
	if (OutVel)
	{
		// d/dt of Bezier(U(S(t))); the pass point's own motion (a walking target) is left out.
		const float W = 1.f - U;
		const FVector DB = (DiveCtrl - DiveFrom) * (3.f * W * W) + (B2 - DiveCtrl) * (6.f * W * U) + (Pp - B2) * (3.f * U * U);
		const float DU = (6.f * S - 6.f * S * S) + M0 * (3.f * S * S - 4.f * S + 1.f);
		const bool bMoving = SRaw > 0.f && SRaw < 1.f && UH > 0.f && UH < 1.f;
		*OutVel = bMoving ? DB * (DU / Duration) : FVector::ZeroVector;
	}
	if (OutS) *OutS = S;
	return Bezier(DiveFrom, DiveCtrl, B2, Pp, U);
}

void ABirdSystem::UpdateExitTangent(const FVector& N)
{
	// Where it leaves after the pass: upward along the surface (or up and upwind off a flat top), never on through the wood.
	const FVector W = Wind ? Wind->GetDirection().GetSafeNormal() : FVector::ForwardVector;
	const FVector Tup = FVector::UpVector - N * FVector::DotProduct(N, FVector::UpVector);
	ExitNormal = N;
	ExitTangent = Tup.SizeSquared() > 0.09 ? Tup.GetSafeNormal() : FVector::CrossProduct(N, FVector::CrossProduct(-W, N)).GetSafeNormal();
	if (ExitTangent.IsNearlyZero()) ExitTangent = FVector::CrossProduct(N, FVector::RightVector).GetSafeNormal();
}

void ABirdSystem::BeginVisualExit()
{
	// Climb away along the surface and off it; fall back to the approach corridor if that is blocked.
	ExitFrom = VisPos;
	ExitDir = (ExitTangent + ExitNormal * 0.6f).GetSafeNormal();
	if (Tree && Tree->GetField().IsValid())
	{
		double Hit = 1.0;
		if (Tree->GetField().March(ExitFrom + ExitDir * 80.f, ExitFrom + ExitDir * Tuning.ExitDistance, 70.0, Hit))
		{
			ExitDir = Tree->GetField().March(ExitFrom + ExitNormal * 80.f, ExitFrom + ExitNormal * Tuning.ExitDistance, 70.0, Hit) ? ApproachDir : ExitNormal;
		}
	}
	VisMode = VisExit;
	VisModeTime = 0.f;
	SetVisible(true);
	PlaySound(TEXT("bird_pass"), TEXT("shift_whoosh"), Tuning.PassVolume, VisPos);
}

float ABirdSystem::GetCameraNudge(const AAntPawn* Ant, float Dt, bool bPlayerLook, FVector& OutLookAt)
{
	if (NudgeDiveSerial != DiveSerial || (Ant && NudgeAnt.Get() != Ant && IsDivingAt(Ant)))
	{
		// A new dive, or the player shifted to the dive's target mid-dive (P1): the nudge starts for this ant, eased in
		// from nothing, and earlier look input no longer counts.
		if (NudgeDiveSerial == DiveSerial) NudgeWeight = 0.f;
		NudgeDiveSerial = DiveSerial;
		bNudgeCancelled = false;
		NudgeAnt = IsDivingAt(Ant) ? Ant : nullptr;
	}
	if (NudgeAnt.Get() != Ant)
	{
		NudgeWeight = 0.f;
		return 0.f;
	}
	// On while the dive targets this ant and until the visible pass is over (its exit); off for any other dive.
	// A puffball burst (N2) ends it too: the bird has gone for the day, also during the exit after a pass.
	const bool bOurDive = Ant && NudgeAnt.Get() == Ant && (IsDivingAt(Ant) || (VisMode == VisExit && State == EBirdState::Away && !bGoneForDay && !bScaredAway));
	if (bPlayerLook && NudgeWeight > 0.f) bNudgeCancelled = true;
	const float Want = (bOurDive && !bNudgeCancelled && bVisShown && Tuning.bBird) ? FMath::Clamp(Tuning.NudgeMax, 0.f, 1.f) : 0.f;
	const float Rate = Want > NudgeWeight ? FMath::Max(Tuning.NudgeMax, 0.01f) / FMath::Max(Tuning.NudgeIn, 0.05f)
		: FMath::Max(Tuning.NudgeMax, 0.01f) / FMath::Max(Tuning.NudgeOut, 0.05f);
	NudgeWeight = FMath::FInterpConstantTo(NudgeWeight, Want, Dt, Rate);
	if (NudgeWeight <= 0.f || !Ant) return 0.f;
	OutLookAt = FMath::Lerp(Ant->GetActorLocation(), VisPos, FMath::Clamp(Tuning.NudgeBlend, 0.f, 1.f));
	return FMath::SmoothStep(0.f, 1.f, NudgeWeight);
}

void ABirdSystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateAimSlow();
	UpdateVisual(FMath::Min(DeltaTime, 0.1f));
	UpdatePuffballVisual(FMath::Min(DeltaTime, 0.1f));
}

void ABirdSystem::UpdateVisual(float Dt)
{
	if (!Tree || !Wind) return;
	if (DiveSerial != VisDiveSerial)
	{
		VisDiveSerial = DiveSerial;
		if (State == EBirdState::Diving) BeginVisualDive();
	}
	if (PassSerial != VisPassSerial)
	{
		VisPassSerial = PassSerial;
		if (VisMode == VisDive || bVisShown) BeginVisualExit();
	}
	if (BreakSerial != VisBreakSerial)
	{
		// Broke off: it pulls back out the way it came, and up.
		VisBreakSerial = BreakSerial;
		if (bVisShown)
		{
			VisMode = VisLeave;
			VisModeTime = 0.f;
			LeaveDir = (ApproachDir + FVector(0, 0, 0.8)).GetSafeNormal();
		}
	}
	VisModeTime += Dt;
	const bool bShift = InShift();
	const FVector Base = Tree->GetSkeleton().TrunkBase;

	// What the visible bird should be doing for the schedule's state.
	if (State == EBirdState::Circling && bShift)
	{
		if (VisMode == VisHidden || VisMode == VisLeave)
		{
			FVector Anchor = Base, OutDir;
			CircleAnchorNow(Anchor, OutDir);
			ComputeCircle(Anchor, OutDir);
			const FVector Out = (CircleCenter - FVector(Base.X, Base.Y, CircleCenter.Z)).GetSafeNormal2D();
			if (VisMode == VisHidden)
			{
				// It glides in from far out on the upwind side.
				VisPos = CircleCenter + Out * (CircleR * 2.5f) + FVector(0, 0, 1200);
				VisVel = -Out * Tuning.GlideSpeed;
				VisRot = FRotationMatrix::MakeFromXZ(-Out, FVector::UpVector).ToQuat();
			}
			CircleAngle = FMath::Atan2(VisPos.Y - CircleCenter.Y, VisPos.X - CircleCenter.X);
			CircleSign = ((Day + Seed) & 1) ? 1.f : -1.f;
			VisMode = VisCircle;
			VisModeTime = 0.f;
			SetVisible(true);
		}
	}
	else if (VisMode == VisCircle || (VisMode == VisDive && State != EBirdState::Diving))
	{
		// The shift ended (or the switch went off): it flies off.
		VisMode = VisLeave;
		VisModeTime = 0.f;
		LeaveDir = ((VisPos - FVector(Base.X, Base.Y, VisPos.Z)).GetSafeNormal2D() + FVector(0, 0, 0.5)).GetSafeNormal();
	}

	FVector NewPos = VisPos;
	float FlapWant = 0.f;
	float FlareW = 0.f;
	switch (VisMode)
	{
	case VisHidden:
		SetVisible(false);
		return;
	case VisCircle:
	{
		FVector Anchor = CircleAnchor, OutDir;
		CircleAnchorNow(Anchor, OutDir);
		CircleCheckTimer -= Dt;
		if (CircleHeight < 0.f || FVector::Dist(Anchor, CircleAnchor) > 800.f || CircleCheckTimer <= 0.f)
		{
			ComputeCircle(Anchor, OutDir);
			CircleCheckTimer = 2.f;
		}
		CircleAngle += CircleSign * Tuning.GlideSpeed / CircleR * Dt;
		const FVector Goal = CircleCenter + FVector(FMath::Cos(CircleAngle), FMath::Sin(CircleAngle), 0.f) * CircleR +
			FVector(0.f, 0.f, 150.f * FMath::Sin(VisModeTime * 0.5f));
		const FVector ToGoal = Goal - VisPos;
		const float D = ToGoal.Size();
		const FVector WantVel = D > 1.f ? ToGoal / D * FMath::Min(Tuning.GlideSpeed * 2.f, Tuning.GlideSpeed * 0.8f + D * 0.8f) : FVector::ZeroVector;
		VisVel = FMath::VInterpTo(VisVel, WantVel, Dt, 2.f);
		NewPos = VisPos + VisVel * Dt;
		// Mostly gliding, a few wing beats now and then, and while it catches up.
		FlapWant = (FMath::Sin(VisModeTime * 0.8f) > 0.65f || D > CircleR) ? 1.f : 0.f;
		break;
	}
	case VisDive:
	{
		FVector N;
		TargetSurfacePos(&N);
		UpdateExitTangent(N);
		float S = 0.f;
		NewPos = DiveCurveAt(StateTime, nullptr, &S);
		VisVel = (NewPos - VisPos) / FMath::Max(Dt, 1e-3f);
		FlareW = FMath::SmoothStep(0.55f, 0.88f, S);
		FlapWant = (S < 0.35f || S > 0.75f) ? 1.f : 0.f;
		break;
	}
	case VisExit:
	{
		const float S = FMath::Clamp(VisModeTime / FMath::Max(Tuning.ExitSeconds, 0.1f), 0.f, 1.f);
		NewPos = ExitFrom + ExitDir * Tuning.ExitDistance * S * S;
		VisVel = ExitDir * (2.f * Tuning.ExitDistance * FMath::Max(S, 0.15f) / FMath::Max(Tuning.ExitSeconds, 0.1f));
		FlareW = 1.f - FMath::SmoothStep(0.f, 0.5f, S);
		FlapWant = 1.f;
		if (S >= 1.f)
		{
			VisMode = VisLeave;
			VisModeTime = 0.f;
			LeaveDir = (ExitDir + (ExitFrom - FVector(Base.X, Base.Y, ExitFrom.Z)).GetSafeNormal2D() * 0.6f + FVector(0, 0, 0.3)).GetSafeNormal();
		}
		break;
	}
	case VisLeave:
	{
		VisVel = FMath::VInterpTo(VisVel, LeaveDir * Tuning.GlideSpeed * 2.f, Dt, 1.5f);
		NewPos = VisPos + VisVel * Dt;
		FlapWant = 1.f;
		if (VisModeTime > Tuning.LeaveSeconds)
		{
			VisMode = VisHidden;
			SetVisible(false);
			return;
		}
		break;
	}
	default:
		break;
	}
	VisPos = NewPos;

	// Attitude: nose along the flight, banked into turns; near the pass it flares, belly to the bark and wings along it.
	const FVector Fwd = VisVel.SizeSquared() > 400.f ? VisVel.GetSafeNormal() : VisRot.GetForwardVector();
	const FVector PrevFwd = VisRot.GetForwardVector();
	const float YawRate = FMath::Atan2(FVector::CrossProduct(PrevFwd.GetSafeNormal2D(), Fwd.GetSafeNormal2D()).Z,
		FVector::DotProduct(PrevFwd.GetSafeNormal2D(), Fwd.GetSafeNormal2D())) / FMath::Max(Dt, 1e-3f);
	const float Bank = FMath::Clamp(YawRate * 25.f, -40.f, 40.f);
	FQuat Want = FRotationMatrix::MakeFromXZ(Fwd, FVector::UpVector).ToQuat() * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Bank));
	if (FlareW > 0.f)
	{
		const FQuat Flare = FRotationMatrix::MakeFromXZ(ExitTangent, ExitNormal).ToQuat();
		Want = FQuat::Slerp(Want, Flare, FlareW);
	}
	VisRot = FQuat::Slerp(VisRot, Want, 1.f - FMath::Exp(-Dt * (FlareW > 0.f ? 14.f : 5.f)));
	VisRot.Normalize();
	// N2b: startled by a puff shot, it shakes (a quick roll and pitch wobble that dies away) as it flies off.
	if (ScareSerial != VisScareSerial)
	{
		VisScareSerial = ScareSerial;
		VisShake = bVisShown ? 0.f : -1.f;
		FlapAmount = 1.f;
	}
	FQuat ShakeRot = FQuat::Identity;
	if (VisShake >= 0.f)
	{
		VisShake += Dt;
		const float K = FMath::Max(1.f - VisShake / 0.9f, 0.f);
		ShakeRot = FQuat(FVector::ForwardVector, FMath::DegreesToRadians(28.f * K * FMath::Sin(VisShake * 2.f * PI * 7.f)))
			* FQuat(FVector::RightVector, FMath::DegreesToRadians(12.f * K * FMath::Sin(VisShake * 2.f * PI * 5.f + 1.f)));
		if (K <= 0.f) VisShake = -1.f;
	}

	// Wing beats only where the wings have room: never a downstroke into the bark.
	const float Room = float(Tree->GetField().DistanceMT(VisPos));
	FlapWant = FMath::Min(FlapWant, FMath::Clamp((Room - 30.f) / FMath::Max(BirdTipFall(), 1.f), 0.f, 1.f));
	FlapAmount = FMath::FInterpTo(FlapAmount, FlapWant, Dt, 6.f);
	FlapPhase = FMath::Fmod(FlapPhase + 2.f * PI * Tuning.FlapHz * Dt, 2.f * PI * 64.f);

	// Never within CameraClearance of the camera (visual only): pushed off the bark, or sideways if the camera is the
	// farther out. Points of the bird: beak, tail, wing tips, mid wings, belly, centre.
	if (const APlayerController* CamPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (CamPC->PlayerCameraManager && Tuning.CameraClearance > 0.f)
		{
			const FVector Cam = CamPC->PlayerCameraManager->GetCameraLocation();
			const float Sc = FMath::Max(Tuning.BirdScale, 0.1f);
			const FVector Local[] = { FVector(ModelBox.Max.X, 0, 0), FVector(ModelBox.Min.X, 0, 0), FVector(0, ModelBox.Max.Y, 0), FVector(0, ModelBox.Min.Y, 0),
				FVector(-5, ModelBox.Max.Y * 0.5f, 0), FVector(-5, ModelBox.Min.Y * 0.5f, 0), FVector(0, 0, ModelBox.Min.Z), FVector::ZeroVector };
			float Nearest = TNumericLimits<float>::Max();
			for (const FVector& L : Local) Nearest = FMath::Min(Nearest, float(FVector::Dist(VisPos + VisRot.RotateVector(L * Sc), Cam)));
			if (Nearest < Tuning.CameraClearance)
			{
				const FVector N = ExitNormal.GetSafeNormal();
				const FVector Away = FVector::DotProduct(Cam - VisPos, N) <= 0.0 ? N
					: FVector::VectorPlaneProject(VisPos - Cam, N).GetSafeNormal();
				VisPos += (Away.IsNearlyZero() ? N : Away) * (Tuning.CameraClearance - Nearest);
			}
		}
	}

	const float S = FMath::Max(Tuning.BirdScale, 0.1f);
	if (bPlaceholder)
	{
		// A dark sphere stretched along the flight, as long and deep as the real bird's body (62 x 20 x 14 cm nominal).
		BirdMesh->SetWorldScale3D(FVector(0.62f, 0.2f, 0.14f) * S);
	}
	else
	{
		BirdMesh->SetWorldScale3D(FVector(S));
		if (BirdMID)
		{
			BirdMID->SetScalarParameterValue(TEXT("FlapPhase"), FlapPhase);
			BirdMID->SetScalarParameterValue(TEXT("FlapAmount"), FlapAmount);
		}
	}
	// SM_Bird's origin is the middle of its shoulder line, roughly its centre of mass: the position is that point.
	BirdMesh->SetWorldLocationAndRotation(VisPos, VisRot * ShakeRot);
	SetVisible(true);
}

// ---------------------------------------------------------------------------------------------------------------------
// N2b, the puff shot: where the drawn bird is (the hit test reads the bird where the player sees it)

bool ABirdSystem::GetBirdBody(FVector& OutPos) const
{
	if (!bActiveToday || !bVisShown || !(State == EBirdState::Circling || State == EBirdState::Diving)) return false;
	if (!(VisMode == VisCircle || VisMode == VisDive)) return false;
	OutPos = VisPos;
	return true;
}

FVector ABirdSystem::PredictBirdPos(float Ahead) const
{
	if (State == EBirdState::Diving && VisMode == VisDive)
	{
		// The pass point moves with a walking target: the curve's end shifts with it, more the nearer the pass.
		float S = 0.f;
		const FVector P = DiveCurveAt(StateTime + Ahead, nullptr, &S);
		const float Ahead2 = FMath::Min(Ahead, float(DiveWarn - StateTime));
		return P + TargetVel * FMath::Max(Ahead2, 0.f) * S * S;
	}
	if (State == EBirdState::Circling && VisMode == VisCircle)
	{
		// Replay the drawn bird's own glide (UpdateVisual's circle: it chases a point gliding round the circle, its velocity
		// eased toward it), at 60 steps a second, without the circle's re-centring.
		FVector P = VisPos, V = VisVel;
		float A = CircleAngle, T = VisModeTime;
		const float R = FMath::Max(CircleR, 1.f);
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Ahead * 60.f), 0, 600);
		const float Dt = Steps > 0 ? Ahead / Steps : 0.f;
		for (int32 k = 0; k < Steps; ++k)
		{
			A += CircleSign * Tuning.GlideSpeed / R * Dt;
			T += Dt;
			const FVector Goal = CircleCenter + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * R + FVector(0.f, 0.f, 150.f * FMath::Sin(T * 0.5f));
			const FVector ToGoal = Goal - P;
			const float D = ToGoal.Size();
			const FVector WantVel = D > 1.f ? ToGoal / D * FMath::Min(Tuning.GlideSpeed * 2.f, Tuning.GlideSpeed * 0.8f + D * 0.8f) : FVector::ZeroVector;
			V = FMath::VInterpTo(V, WantVel, Dt, 2.f);
			P += V * Dt;
		}
		return P;
	}
	return VisPos;
}

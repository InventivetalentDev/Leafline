#include "World/FlySystem.h"
#include "AntTreeGame.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Tree/TreeActor.h"
#include "Tree/TreeSkeleton.h"
#include "Colony/NestActor.h"
#include "World/WindSystem.h"
#include "World/DayDirector.h"
#include "Game/LeaflinePlayerController.h"
#include "Ant/AntCamera.h"
#include "World/ExposureOverlay.h"
#include "Containers/Ticker.h"
#include "Colony/LineSystem.h"
#include "Colony/TrailNetwork.h"
#include "Game/LeaflineGameInstance.h"
#include "Game/Upgrades.h"
#include "Audio/LeaflineAudioSubsystem.h"
#include "Audio/LeafSound.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"

namespace
{
	/** Display only: the day the hint showed this game session (reset in Init); never read by the schedule. */
	int32 GFlyHintSessionDay = -1;

	double SegDistSq(const FVector& P, const FVector& A, const FVector& B)
	{
		const FVector AB = B - A;
		const double L2 = AB.SizeSquared();
		const double T = L2 > 1e-6 ? FMath::Clamp(FVector::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
		return FVector::DistSquared(P, A + AB * T);
	}

	/** Exponential ease toward a target (frame-rate independent). */
	float Ease(float From, float To, float Rate, float Dt) { return FMath::Lerp(To, From, FMath::Exp(-Rate * Dt)); }
	FVector EaseV(const FVector& From, const FVector& To, float Rate, float Dt) { return FMath::Lerp(To, From, (double)FMath::Exp(-Rate * Dt)); }
}

AFlySystem::AFlySystem()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Specks"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Mesh->bUseAsyncCooking = false;
	Mesh->SetAbsolute(true, true, true);
	Mesh->SetBoundsScale(1.f);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Soft(TEXT("/Game/Leafline/Materials/M_Exposure.M_Exposure"));
	if (Soft.Succeeded()) SoftMaterial = Soft.Object;
	// O8: the swarm's shadow darkens the bark (Modulate, as the ants' contact shadows); M_Exposure if it is missing.
	ShadowMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Leafline/Materials/M_ContactShadow.M_ContactShadow"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!ShadowMaterial) ShadowMaterial = SoftMaterial;
}

AFlySystem* AFlySystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	for (TActorIterator<AFlySystem> It(const_cast<UWorld*>(World)); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void AFlySystem::Init(ATreeActor* InTree, AWindSystem* InWind, ADayDirector* InDirector, ALineSystem* InLines)
{
	Tree = InTree;
	Wind = InWind;
	Director = InDirector;
	Lines = InLines;
	GFlyHintSessionDay = -1;
	VisRand.Initialize(91357);
}

void AFlySystem::EndPlay(const EEndPlayReason::Type Reason)
{
	for (FSwarm& S : Swarms)
	{
		if (ULeaflineAudioLoop* L = S.Hum.Get()) L->Stop();
	}
	HumRefs.Reset();
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------------------------------------------------------------
// Day and schedule (sim)

bool AFlySystem::HasColonyMetFlies() const
{
	if (!Director) return false;
	if (Tuning.bFliesFromDay) return Director->GetDay() >= Tuning.FirstFlyDay;
	return Director->IsOneTree() ? Director->GetStage() >= Tuning.FirstFlyStage : Director->GetDay() >= Tuning.FirstFlyDayNoOneTree;
}

void AFlySystem::StartDay()
{
	if (!Director) return;
	if (IsActiveToday() && !bSummaryLogged) LogDaySummary();
	ClearAll();
	Dwell.Reset();
	HiddenSeen.Reset();
	for (FSwarm& S : Swarms)
	{
		if (ULeaflineAudioLoop* L = S.Hum.Get()) L->Stop();
		S.Hum = nullptr;
		S.Specks.Reset();
		S.VisAlpha = 0.f;
	}
	HumRefs.Reset();
	Day = Director->GetDay();
	Seed = Director->GetSeed();
	const bool bOneTree = Director->IsOneTree();
	const int32 Stage = Director->GetStage();
	bFlyDay = HasColonyMetFlies();
	bFirstFlyDay = bFlyDay && (Tuning.bFliesFromDay ? Day == Tuning.FirstFlyDay
		: bOneTree ? (Stage == Tuning.FirstFlyStage && Director->GetDayOnTree() == 1) : Day == Tuning.FirstFlyDayNoOneTree);
	// One swarm until tree 3, two there: with the day rule a fly day on tree 1 takes the tree-2 entry (old: FirstFlyStage).
	const int32 Index = bOneTree ? (Tuning.bFliesFromDay ? FMath::Max(Stage, 1) : Stage) : Tuning.FirstFlyStage;
	const int32 ByStage = Tuning.SwarmsByStage.Num() > 0 ? Tuning.SwarmsByStage[FMath::Clamp(Index, 0, Tuning.SwarmsByStage.Num() - 1)] : 1;
	SwarmsToday = !bFlyDay ? 0 : FMath::Max(bFirstFlyDay ? Tuning.FirstDaySwarms : ByStage, 0);
	Swarms.SetNum(SwarmsToday);
	// Its own stream, so the wind's gusts and the bird's swoops come out the same with flies on and off. (Nothing in the
	// schedule draws from it yet; it is here for anything that ever needs chance.)
	Rand.Initialize((int32)(HashCombine(GetTypeHash(Seed), GetTypeHash(Day * 104723 + 2917)) & 0x7fffffff));
	Clock = 0.0;
	LastShifts = 0; // the director resets its count after this (the first shift is 1)
	LastLineCount = 0;
	LastMine = nullptr;
	bPromptBlocked = false;
	NextBlockedRetry = 0.0;
	bWasHidden = false;
	Placements = Scatters = PiecesDropped = RecruitPiecesDropped = GuardedPasses = HiddenPasses = QuickPasses = 0;
	bSummaryLogged = false;
	bEarlyDone = false;
	DayStartBall.Reset();
	bHintSeen = false;
	if (IsActiveToday() && SwarmsToday > 0 && GFlyHintSessionDay < 0) GFlyHintSessionDay = Day;
	bHintDay = IsActiveToday() && GFlyHintSessionDay == Day;
	if (bFlyDay)
	{
		UE_LOG(LogLeafline, Log, TEXT("Flies: day %d, %d swarm%s today%s%s (tree %d, day %d on it)"), Day, SwarmsToday, SwarmsToday == 1 ? TEXT("") : TEXT("s"),
			bFirstFlyDay ? TEXT(", first fly day") : TEXT(""), Tuning.bFlies ? TEXT("") : TEXT(", but Leaf.Tune flies bFlies is off"),
			Stage + 1, Director->GetDayOnTree());
	}
	else
	{
		UE_LOG(LogLeafline, Log, TEXT("Flies: day %d, no flies (%s)"), Day,
			Tuning.bFliesFromDay ? *FString::Printf(TEXT("tree %d; they come from day %d"), Stage + 1, Tuning.FirstFlyDay) :
			bOneTree ? *FString::Printf(TEXT("tree %d; they come from tree %d"), Stage + 1, Tuning.FirstFlyStage + 1)
			: *FString::Printf(TEXT("one tree off; they come from day %d"), Tuning.FirstFlyDayNoOneTree));
	}
}

bool AFlySystem::InSimPhase() const
{
	if (!Director) return false;
	const EDayPhase Ph = Director->GetPhase();
	return Ph == EDayPhase::Shift || Ph == EDayPhase::Harvest;
}

bool AFlySystem::IsHiddenByWind() const
{
	if (!Wind) return false;
	if (Wind->GetPhase() != EWindPhase::Calm) return true;
	return Wind->GetPhaseDuration() - Wind->GetPhaseTimeLeft() < Tuning.CalmReturnSeconds;
}

bool AFlySystem::ShouldShowHint() const
{
	if (!IsActiveToday() || !(bFirstFlyDay || bHintDay)) return false;
	// O2b: only once a swarm has been on screen nearby or close to the controlled ant (UpdateHintSeen).
	if (Tuning.bEarlySwarm && !bHintSeen) return false;
	for (const FSwarm& S : Swarms)
	{
		if (S.State == ESwarmState::Present) return true;
	}
	return false;
}

void AFlySystem::GetSwarmLines(TArray<int32>& Out) const
{
	Out.Reset();
	// While a gust hides the swarms ants pass freely, so the row says nothing then; clinging (O2) they stay in sight and
	// the row stays ("down in the gust", GetRowText).
	if (!Tuning.bFlies || (IsHiddenByWind() && !Tuning.bClingInGust)) return;
	for (const FSwarm& S : Swarms)
	{
		if (S.State == ESwarmState::Present && S.Line != INDEX_NONE) Out.AddUnique(S.Line);
	}
}

int32 AFlySystem::NearestRoutePoint(const TArray<FTrailPoint>& R, const FVector& P, double& OutDist) const
{
	int32 Best = INDEX_NONE;
	double BestD = 1e18;
	for (int32 k = 0; k < R.Num(); ++k)
	{
		const double D = FVector::DistSquared(P, R[k].Pos);
		if (D < BestD)
		{
			BestD = D;
			Best = k;
		}
	}
	OutDist = Best == INDEX_NONE ? 1e9 : FMath::Sqrt(BestD);
	return Best;
}

void AFlySystem::UpdateHintSeen()
{
	// O8: the gust hint's sight test, through every gust while the swarms are down.
	if (!AreSwarmsDown())
	{
		bGustSeen = false;
	}
	else if (!bGustSeen && Tuning.bHarmHints && IsActiveToday() && InSimPhase())
	{
		const APlayerController* GPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		const AAntPawn* GAnt = GPC ? Cast<AAntPawn>(GPC->GetPawn()) : nullptr;
		if (GAnt && GAnt->GetAntMovement() && GPC->PlayerCameraManager)
		{
			const FVector P = GAnt->GetAntMovement()->GetSurfacePosition();
			const FVector Cam = GPC->PlayerCameraManager->GetCameraLocation();
			int32 SizeX = 0, SizeY = 0;
			GPC->GetViewportSize(SizeX, SizeY);
			for (int32 i = 0; i < Swarms.Num() && !bGustSeen; ++i)
			{
				const FSwarm& S = Swarms[i];
				if (S.State != ESwarmState::Present || S.VisAlpha < 0.5f || S.VisDown < 0.5f) continue;
				const FVector C = S.Center;
				FVector2D Scr;
				const bool bOnScreen = FVector::Dist(Cam, C) <= Tuning.HintSeeDistance && GPC->ProjectWorldLocationToScreen(C, Scr) &&
					Scr.X >= 0.0 && Scr.Y >= 0.0 && Scr.X <= SizeX && Scr.Y <= SizeY;
				if (FVector::Dist(P, C) <= Tuning.HintNearDistance || bOnScreen)
				{
					bGustSeen = true;
					UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d seen down in a gust (day %d, %s, %.0f m from the controlled ant): the gust hint is due"), i, Day,
						bOnScreen ? TEXT("on screen") : TEXT("near"), FVector::Dist(P, C) / 100.0);
				}
			}
		}
	}
	if (bHintSeen || !Tuning.bEarlySwarm || !IsActiveToday() || !(bFirstFlyDay || bHintDay) || !InSimPhase() || IsHiddenByWind() && !Tuning.bClingInGust) return;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	if (!Ant || !Ant->GetAntMovement() || !PC->PlayerCameraManager) return;
	const FVector P = Ant->GetAntMovement()->GetSurfacePosition();
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	int32 SizeX = 0, SizeY = 0;
	PC->GetViewportSize(SizeX, SizeY);
	for (int32 i = 0; i < Swarms.Num(); ++i)
	{
		const FSwarm& S = Swarms[i];
		if (S.State != ESwarmState::Present || S.VisAlpha < 0.5f) continue;
		const FVector C = S.VisCenter;
		const double Near = FVector::Dist(P, C);
		FVector2D Scr;
		const bool bOnScreen = FVector::Dist(Cam, C) <= Tuning.HintSeeDistance && PC->ProjectWorldLocationToScreen(C, Scr) &&
			Scr.X >= 0.0 && Scr.Y >= 0.0 && Scr.X <= SizeX && Scr.Y <= SizeY;
		if (Near <= Tuning.HintNearDistance || bOnScreen)
		{
			bHintSeen = true;
			UE_LOG(LogLeafline, Log, TEXT("Flies hint shown (day %d): swarm %d %s, %.0f m from the controlled ant"), Day, i,
				bOnScreen ? TEXT("on screen") : TEXT("near"), Near / 100.0);
			return;
		}
	}
}

void AFlySystem::UpdateRowTracking()
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	if (Ant != RowAnt.Get())
	{
		RowAnt = Ant;
		RowTrack.Reset();
	}
	if (!Ant || !Ant->GetAntMovement() || !Lines || !IsActiveToday()) return;
	const FVector P = Ant->GetAntMovement()->GetSurfacePosition();
	for (const FSwarm& S : Swarms)
	{
		const TArray<FTrailPoint>* Route = S.State == ESwarmState::Present ? SwarmRoute(S) : nullptr;
		if (!Route) continue;
		double D = 0.0;
		const int32 k = NearestRoutePoint(*Route, P, D);
		FRowTrack& T = RowTrack.FindOrAdd(S.bOld ? -1000 - (int32)(&S - Swarms.GetData()) : S.Line);
		// Moved two route points or more along it: that is the way it is going; jitter in place is not.
		if (k != INDEX_NONE && D < 300.0)
		{
			if (T.LastIdx == INDEX_NONE) T.LastIdx = k;
			else if (FMath::Abs(k - T.LastIdx) >= 2)
			{
				T.Sign = k > T.LastIdx ? 1 : -1;
				T.LastIdx = k;
			}
		}
		else T.LastIdx = INDEX_NONE;
	}
}

void AFlySystem::GetRows(const AAntPawn* Ant, TArray<FFlyRow>& Out) const
{
	Out.Reset();
	const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
	if (!M || !Lines || !Director || !IsActiveToday() || (IsHiddenByWind() && !Tuning.bClingInGust)) return;
	const FVector P = M->GetSurfacePosition();
	const double Reach = Tuning.RowOnTrailReach > 0.f ? Tuning.RowOnTrailReach : Director->Tuning.RideReach;
	const bool bDown = AreSwarmsDown();
	for (const FSwarm& S : Swarms)
	{
		const TArray<FTrailPoint>* RouteP = S.State == ESwarmState::Present ? SwarmRoute(S) : nullptr;
		if (!RouteP) continue;
		struct { const TArray<FTrailPoint>& Route; } L{ *RouteP };
		FFlyRow Row;
		Row.Line = S.Line;
		Row.bOld = S.bOld;
		Row.Number = S.bOld ? 0 : Lines->GetLines()[S.Line].Number;
		Row.bDown = bDown;
		Row.Pos = S.Center + S.CenterN * Tuning.HoverHeight;
		Row.Dist = FVector::Dist(P, Row.Pos);
		double D = 0.0;
		const int32 k = NearestRoutePoint(L.Route, P, D);
		if (k != INDEX_NONE && D <= Reach)
		{
			Row.bOnTrail = true;
			const FRowTrack* T = RowTrack.Find(S.bOld ? -1000 - (int32)(&S - Swarms.GetData()) : S.Line);
			// Not moved along it yet: a laden ant heads home (toward the nest), an empty one out (toward the patch).
			const int32 Sign = T && T->Sign != 0 ? T->Sign : (Ant->IsCarrying() ? -1 : 1);
			const bool bTowardPatch = k < S.From; // the stretch lies on the patch side of the ant
			if (k >= S.From && k <= S.To) Row.Dir = 0;
			else Row.Dir = (bTowardPatch == (Sign > 0)) ? 1 : -1;
			if (Row.Dir == 1)
			{
				double Along = 0.0;
				if (bTowardPatch)
				{
					for (int32 j = k; j < S.From && j + 1 < L.Route.Num(); ++j) Along += FVector::Dist(L.Route[j].Pos, L.Route[j + 1].Pos);
				}
				else
				{
					for (int32 j = k; j > S.To && j > 0; --j) Along += FVector::Dist(L.Route[j].Pos, L.Route[j - 1].Pos);
				}
				Row.Metres = (float)(Along / 100.0);
			}
		}
		else
		{
			const double Dz = S.Center.Z - P.Z;
			Row.Height = Dz > Tuning.RowHeightAround ? 1 : (Dz < -Tuning.RowHeightAround ? -1 : 0);
		}
		Out.Add(Row);
	}
	Out.Sort([](const FFlyRow& A, const FFlyRow& B) { return A.Dist < B.Dist; });
	if (Out.Num() > 2) Out.SetNum(2);
}

const TCHAR* AFlySystem::GetTrailColourName(int32 Number)
{
	// FLineTuning::LineColors, in order (cyan is called blue-green: the plain word).
	static const TCHAR* Names[] = { TEXT("blue-green"), TEXT("pink"), TEXT("violet"), TEXT("blue"), TEXT("white") };
	return Names[FMath::Max(Number - 1, 0) % UE_ARRAY_COUNT(Names)];
}

FString AFlySystem::GetRowText(const FFlyRow& Row)
{
	// Old trails (the faint ones) are "old" everywhere the player reads about them (overseer, 28 Nov).
	FString T;
	const TCHAR* This = Row.bOld ? TEXT("this old trail") : TEXT("this trail");
	if (Row.bOnTrail)
	{
		if (Row.Dir > 0) T = FString::Printf(TEXT("Flies ahead on %s, %d m"), This, FMath::Max(FMath::RoundToInt(Row.Metres), 1));
		else if (Row.Dir < 0) T = FString::Printf(TEXT("Flies behind you on %s"), This);
		else T = FString::Printf(TEXT("Flies right here on %s"), This);
	}
	else
	{
		T = FString::Printf(TEXT("Flies on %s, %s"), Row.bOld ? TEXT("an old trail") : *FString::Printf(TEXT("the %s trail"), GetTrailColourName(Row.Number)),
			Row.Height > 0 ? TEXT("above you") : (Row.Height < 0 ? TEXT("below you") : TEXT("at your height")));
	}
	if (Row.bDown) T += TEXT(", down in the gust");
	return T;
}

bool AFlySystem::GetPointerTarget(const AAntPawn* Ant, FVector& OutPos, float& OutMetres) const
{
	const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
	// O8: no screen-edge pointer unless bFlyPointer (the swarm is found by its look and its hum).
	if (!Tuning.bFlyPointer || !M || !IsActiveToday() || (IsHiddenByWind() && !Tuning.bClingInGust)) return false;
	const FVector P = M->GetSurfacePosition();
	double Best = 1e18;
	for (const FSwarm& S : Swarms)
	{
		if (S.State != ESwarmState::Present) continue;
		if (!S.bFixed && !SwarmRoute(S)) continue;
		const FVector C = S.Center + S.CenterN * Tuning.HoverHeight;
		const double D = FVector::Dist(P, C);
		if (D < Best)
		{
			Best = D;
			OutPos = C;
		}
	}
	if (Best > 1e17) return false;
	OutMetres = (float)(Best / 100.0);
	return true;
}

float AFlySystem::GetOwnAntSecondsToSwarm(const AAntPawn* Ant) const
{
	if (!Tuning.bFlies || !IsActiveToday() || !Ant || !IsPlayersAnt(Ant) || !Ant->IsCarrying() || Ant->IsVanishing() || !Lines) return -1.f;
	if (IsHiddenByWind() && !Tuning.bClingInGust) return -1.f;
	const UAntMovementComponent* M = Ant->GetAntMovement();
	if (!M || M->GetState() == EAntState::Falling || M->GetState() == EAntState::WalkingHome) return -1.f;
	// Following a route (the watched scout walking on by itself, P1): the same look ahead as a scout nobody controls.
	if (M->GetState() == EAntState::Returning) return SecondsToSwarm(Ant, Tuning.PromptSeconds);
	const FVector P = M->GetSurfacePosition();
	const double Speed = FMath::Max(M->GetVelocity().Size(), 150.0);
	const double MaxDist = Speed * Tuning.PromptSeconds;
	float Best = -1.f;
	for (const FSwarm& S : Swarms)
	{
		if (S.State != ESwarmState::Present || !Lines->GetLines().IsValidIndex(S.Line)) continue;
		if (FVector::Dist(P, S.BoundsCenter) - S.BoundsRadius > MaxDist + 200.0) continue;
		const TArray<FTrailPoint>& R = Lines->GetLines()[S.Line].Route;
		// The ant on this trail (within 1.5 m of a route point) on the patch side of the stretch's nest end: home lies through it.
		int32 Near = INDEX_NONE;
		double NearD = 150.0 * 150.0;
		for (int32 k = 0; k < R.Num(); ++k)
		{
			const double D = FVector::DistSquared(P, R[k].Pos);
			if (D < NearD)
			{
				NearD = D;
				Near = k;
			}
		}
		if (Near == INDEX_NONE || Near < S.From) continue;
		double Dist = 0.0;
		for (int32 k = Near; k > S.To && Dist <= MaxDist; --k) Dist += FVector::Dist(R[k].Pos, R[k - 1].Pos);
		if (Dist > MaxDist) continue;
		const float T = (float)(Dist / Speed);
		if (Best < 0.f || T < Best) Best = T;
	}
	return Best;
}

FString AFlySystem::Describe(const AAntPawn* A) const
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
	return FString::Printf(TEXT("worker %d%s"), A->GetWorkerIndex(), A->IsPlayerControlled() ? TEXT(" (yours)") : TEXT(""));
}

double AFlySystem::DistToStretch(const FSwarm& S, const FVector& P) const
{
	if (S.Pts.Num() == 0) return 1e9;
	const double ToBounds = FVector::Dist(P, S.BoundsCenter) - S.BoundsRadius;
	if (ToBounds > 400.0) return ToBounds;
	double Best = FVector::DistSquared(P, S.Pts[0]);
	for (int32 k = 1; k < S.Pts.Num(); ++k) Best = FMath::Min(Best, SegDistSq(P, S.Pts[k - 1], S.Pts[k]));
	return FMath::Sqrt(Best);
}

double AFlySystem::DistToStretchFacing(const FSwarm& S, const FVector& P, const FVector& N) const
{
	if (S.Pts.Num() == 0) return 1e9;
	const double ToBounds = FVector::Dist(P, S.BoundsCenter) - S.BoundsRadius;
	if (ToBounds > 400.0) return ToBounds;
	double Best = 1e18;
	for (int32 k = 0; k < S.Pts.Num(); ++k)
	{
		if (FVector::DotProduct(S.Normals[k], N) < 0.0) continue;
		const double D = k > 0 ? SegDistSq(P, S.Pts[k - 1], S.Pts[k]) : FVector::DistSquared(P, S.Pts[0]);
		Best = FMath::Min(Best, D);
	}
	return Best < 1e17 ? FMath::Sqrt(Best) : 1e9;
}

bool AFlySystem::IsPlayersAnt(const AAntPawn* Ant) const
{
	return Ant && Director && Director->GetPhase() == EDayPhase::Shift && Ant->IsPlayerControlled();
}

bool AFlySystem::IsLineBusy(int32 LineIdx) const
{
	if (!Lines || !Lines->GetLines().IsValidIndex(LineIdx)) return false;
	const FColonyLine& L = Lines->GetLines()[LineIdx];
	return L.IsLive() || L.Assigned > 0 || L.Reserved > 0 || L.bScoutPieceInFlight;
}

bool AFlySystem::FindStretchOnLine(int32 LineIdx, int32 SkipSlot, FStretchPick& Out) const
{
	if (!Lines || !Lines->GetLines().IsValidIndex(LineIdx)) return false;
	FStretchPick P = Out;
	if (!FindStretchWithFallback(Lines->GetLines()[LineIdx].Route, SkipSlot, P)) return false;
	Out = P;
	Out.Line = LineIdx;
	return true;
}

bool AFlySystem::FindStretchWithFallback(const TArray<FTrailPoint>& R, int32 SkipSlot, FStretchPick& Out) const
{
	// Whether the line falls back is the route's own matter (exposure, height, distances): a stretch 15 m from the patch
	// that another swarm or a walking scout's warning horizon blocks for now is waited for, not swapped for one nearer
	// the patch (seed 1112 day 7: the scout walking home blocked Trail 2's 15 m stretches and the fallback took 12.9 m).
	FStretchPick Probe;
	if (Tuning.FallbackMinFromPatch >= Tuning.MinFromPatch || FindStretchOnRoute(R, SkipSlot, Probe, Tuning.MinFromPatch, false, true))
	{
		Out.bFallback = false;
		return FindStretchOnRoute(R, SkipSlot, Out);
	}
	if (FindStretchOnRoute(R, SkipSlot, Out, Tuning.FallbackMinFromPatch, true))
	{
		Out.bFallback = true;
		return true;
	}
	return false;
}

void AFlySystem::LogLineCheck(int32 LineIdx) const
{
	if (!Lines || !Lines->GetLines().IsValidIndex(LineIdx) || !Director) return;
	const FColonyLine& L = Lines->GetLines()[LineIdx];
	double Len = 0.0;
	for (int32 k = 1; k < L.Route.Num(); ++k) Len += FVector::Dist(L.Route[k - 1].Pos, L.Route[k].Pos);
	FStretchPick P;
	const bool bAt = FindStretchOnRoute(L.Route, INDEX_NONE, P, Tuning.MinFromPatch, false, true);
	const bool b12 = FindStretchOnRoute(L.Route, INDEX_NONE, P, 1200.f, false, true);
	const bool bFb = FindStretchOnRoute(L.Route, INDEX_NONE, P, Tuning.FallbackMinFromPatch, true, true);
	UE_LOG(LogLeafline, Log, TEXT("Flies: line check: day %d, tree %d, Trail %d, route %.1f m: at %.0f m from the patch %s, at 12 m %s, fallback range (%.0f m) %s -> %s"),
		Director->GetDay(), Director->GetStage() + 1, L.Number, Len / 100.0, Tuning.MinFromPatch / 100.f, bAt ? TEXT("yes") : TEXT("no"),
		b12 ? TEXT("yes") : TEXT("no"), Tuning.FallbackMinFromPatch / 100.f, bFb ? TEXT("yes") : TEXT("no"),
		bAt ? TEXT("normal") : (bFb ? TEXT("fallback") : TEXT("none")));
}

bool AFlySystem::FindStretchOnRoute(const TArray<FTrailPoint>& R, int32 SkipSlot, FStretchPick& Out, float MinPatch,
	bool bFarthestFromPatch, bool bRulesOnly) const
{
	if (!Wind || !Tree || R.Num() < 2) return false;
	TArray<double> S;
	S.SetNumUninitialized(R.Num());
	S[0] = 0.0;
	for (int32 k = 1; k < R.Num(); ++k) S[k] = S[k - 1] + FVector::Dist(R[k - 1].Pos, R[k].Pos);
	const double Len = S.Last();
	const double Lo = Tuning.MinFromNest, Hi = Len - (MinPatch >= 0.f ? MinPatch : Tuning.MinFromPatch);
	const double Spacing = FMath::Max(Tuning.SampleSpacing, 10.f);
	const int32 W = FMath::Max(FMath::RoundToInt(Tuning.StretchLength / Spacing), 1);
	if (Hi - Lo < W * Spacing) return false;
	struct FSample { int32 Index; float E; bool bOk; };
	TArray<FSample> Samples;
	const double GroundZ = Tree->GetSkeleton().TrunkBase.Z;
	int32 k = 0;
	for (double At = Lo; At <= Hi + 1e-3; At += Spacing)
	{
		while (k + 1 < R.Num() && S[k + 1] < At) ++k;
		const int32 Idx = (k + 1 < R.Num() && S[k + 1] - At < At - S[k]) ? k + 1 : k;
		FSample Sm;
		Sm.Index = Idx;
		Sm.bOk = R[Idx].Pos.Z - GroundZ >= Tuning.MinHeight;
		Sm.E = Sm.bOk ? Wind->GetExposure(R[Idx].Pos, R[Idx].Normal) : 1.f;
		Samples.Add(Sm);
	}
	const double Apart = Tuning.StretchLength + 2.0 * Tuning.PesterRadius;
	TArray<FTrailPoint> Horizon;
	if (!bRulesOnly) GatherPromptHorizons(Horizon);
	const double PR2 = FMath::Square((double)Tuning.PesterRadius);
	bool bFound = false;
	for (int32 i = 0; i + W < Samples.Num(); ++i)
	{
		float Sum = 0.f, Max = 0.f;
		bool bOk = true;
		for (int32 j = i; j <= i + W && bOk; ++j)
		{
			bOk = Samples[j].bOk && Samples[j].E < Tuning.MaxExposure;
			Sum += Samples[j].E;
			Max = FMath::Max(Max, Samples[j].E);
		}
		if (!bOk) continue;
		const FVector Mid = R[Samples[i + W / 2].Index].Pos;
		bool bNear = false;
		for (int32 s = 0; s < Swarms.Num() && !bNear && !bRulesOnly; ++s)
		{
			if (s == SkipSlot || Swarms[s].State != ESwarmState::Present) continue;
			bNear = FVector::Dist(Swarms[s].Center, Mid) < Apart;
		}
		if (bNear) continue;
		// Not right in front of a laden scout walking home on its own: the shift prompt needs its PromptSeconds of warning.
		bool bAhead = false;
		for (int32 j = i; j <= i + W && !bAhead && Horizon.Num() > 0; ++j)
		{
			const FTrailPoint& Wp = R[Samples[j].Index];
			for (const FTrailPoint& H : Horizon)
			{
				if (FVector::DistSquared(H.Pos, Wp.Pos) < PR2 && FVector::DotProduct(H.Normal, Wp.Normal) >= 0.0)
				{
					bAhead = true;
					break;
				}
			}
		}
		if (bAhead)
		{
			bPromptBlocked = true;
			continue;
		}
		const float Mean = Sum / (W + 1);
		if (!bFound || Mean < Out.Exposure - 1e-5f)
		{
			bFound = true;
			Out.From = Samples[i].Index;
			Out.To = Samples[i + W].Index;
			Out.Exposure = Mean;
		}
		// The fallback: windows run from the nest outward, so the first that qualifies is the one farthest from the patch.
		if (bFarthestFromPatch) break;
	}
	return bFound;
}

bool AFlySystem::FindStretch(int32 LineIdx, int32 SkipSlot, bool bPreferFreeLines, FStretchPick& Out) const
{
	if (!Lines) return false;
	if (LineIdx != INDEX_NONE) return FindStretchOnLine(LineIdx, SkipSlot, Out);
	for (int32 Pass = bPreferFreeLines ? 0 : 1; Pass < 2; ++Pass)
	{
		bool bFound = false;
		for (int32 i = 0; i < Lines->GetLines().Num(); ++i)
		{
			if (!IsLineBusy(i)) continue;
			if (Pass == 0)
			{
				bool bTaken = false;
				for (int32 s = 0; s < Swarms.Num(); ++s) bTaken |= s != SkipSlot && Swarms[s].State == ESwarmState::Present && Swarms[s].Line == i;
				if (bTaken) continue;
			}
			FStretchPick P;
			if (FindStretchOnLine(i, SkipSlot, P) && (!bFound || P.Exposure < Out.Exposure - 1e-5f))
			{
				Out = P;
				bFound = true;
			}
		}
		if (bFound) return true;
	}
	return false;
}

int32 AFlySystem::BusiestLiveLine(int32 SkipSlot) const
{
	if (!Lines) return INDEX_NONE;
	// Busiest first: most recruits on it, then most pieces left, then the lower number. The first with a stretch wins.
	TArray<int32> Order;
	for (int32 i = 0; i < Lines->GetLines().Num(); ++i)
	{
		if (IsLineBusy(i)) Order.Add(i);
	}
	const TArray<FColonyLine>& All = Lines->GetLines();
	Order.StableSort([&All](int32 A, int32 B)
	{
		if (All[A].Assigned != All[B].Assigned) return All[A].Assigned > All[B].Assigned;
		if (All[A].PatchRemaining != All[B].PatchRemaining) return All[A].PatchRemaining > All[B].PatchRemaining;
		return A < B;
	});
	for (int32 i : Order)
	{
		FStretchPick P;
		if (FindStretchOnLine(i, SkipSlot, P)) return i;
	}
	return INDEX_NONE;
}

void AFlySystem::Place(int32 Slot, const FStretchPick& Pick, const TCHAR* Why)
{
	if (!Swarms.IsValidIndex(Slot) || !Lines || !Lines->GetLines().IsValidIndex(Pick.Line)) return;
	PlaceOnRoute(Slot, Lines->GetLines()[Pick.Line].Route, Pick, INDEX_NONE, Why);
}

const TArray<FTrailPoint>* AFlySystem::SwarmRoute(const FSwarm& S) const
{
	if (S.bOld) return &S.OldRoute;
	return Lines && Lines->GetLines().IsValidIndex(S.Line) ? &Lines->GetLines()[S.Line].Route : nullptr;
}

void AFlySystem::PlaceWaitingOnOld(const TCHAR* Why)
{
	if (!Tuning.bEarlySwarm || !IsActiveToday() || !Director || !Director->GetTrails()) return;
	// O8b: the day-start swarms wait where every scout going up passes.
	if (Tuning.bWaitOnShared && FCString::Strcmp(Why, TEXT("the day starts")) == 0)
	{
		PlaceWaitingOnShared(Why);
		DayStartBall.Reset();
		for (const FSwarm& S : Swarms)
		{
			if (S.State == ESwarmState::Present && S.bOld) DayStartBall.Add(S.Center + S.CenterN * Tuning.HoverHeight);
		}
		return;
	}
	const ATrailNetwork* Trails = Director->GetTrails();
	for (int32 i = 0; i < Swarms.Num(); ++i)
	{
		if (Swarms[i].State != ESwarmState::Waiting) continue;
		FStretchPick Best;
		int32 BestPath = INDEX_NONE;
		for (int32 p = 0; p < Trails->NumPaths(); ++p)
		{
			if (!Trails->IsYesterdayPath(p) || Trails->GetPoints(p).Num() < 2) continue;
			FStretchPick P;
			if (FindStretchWithFallback(Trails->GetPoints(p), i, P) && (BestPath == INDEX_NONE || P.Exposure < Best.Exposure))
			{
				Best = P;
				BestPath = p;
			}
		}
		if (BestPath != INDEX_NONE) PlaceOnRoute(i, Trails->GetPoints(BestPath), Best, BestPath, Why);
		else UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d finds no stretch on yesterday's trails (%s; %d of them)"), i, Why, Trails->NumYesterdayPaths());
	}
	// O8, log only: where the swarms are out at the day's start (the seen check of the day's first line).
	if (FCString::Strcmp(Why, TEXT("the day starts")) == 0)
	{
		DayStartBall.Reset();
		for (const FSwarm& S : Swarms)
		{
			if (S.State == ESwarmState::Present && S.bOld) DayStartBall.Add(S.Center + S.CenterN * Tuning.HoverHeight);
		}
	}
}

double AFlySystem::SharedPrefix(int32 Path, const TArray<int32>& Others, TArray<FTrailPoint>& Out) const
{
	Out.Reset();
	const ATrailNetwork* Trails = Director ? Director->GetTrails() : nullptr;
	if (!Trails) return 0.0;
	const TArray<FTrailPoint>& A = Trails->GetPoints(Path);
	const double R2 = FMath::Square((double)Tuning.SharedRadius);
	double Along = 0.0, SharedTo = 0.0;
	int32 LastShared = INDEX_NONE, Misses = 0;
	for (int32 k = 0; k < A.Num(); ++k)
	{
		if (k > 0) Along += FVector::Dist(A[k - 1].Pos, A[k].Pos);
		bool bAll = true;
		for (int32 o : Others)
		{
			bool bNear = false;
			for (const FTrailPoint& Q : Trails->GetPoints(o))
			{
				if (FVector::DistSquared(Q.Pos, A[k].Pos) < R2) { bNear = true; break; }
			}
			if (!bNear) { bAll = false; break; }
		}
		// Ends where another trail has not been alongside for a few points (a single stray point does not end it).
		if (bAll)
		{
			Misses = 0;
			LastShared = k;
			SharedTo = Along;
		}
		else if (++Misses >= 4 || k == 0)
		{
			break;
		}
	}
	for (int32 j = 0; j <= LastShared; ++j) Out.Add(A[j]);
	return SharedTo;
}

bool AFlySystem::BuildNestSideRoute(TArray<FTrailPoint>& Out) const
{
	Out.Reset();
	if (!Tree || !Director || !Director->GetNest()) return false;
	const FTreeField& F = Tree->GetField();
	const FTreeSkeleton& Sk = Tree->GetSkeleton();
	int32 TrunkIdx = INDEX_NONE;
	for (int32 b = 0; b < Sk.Branches.Num(); ++b)
	{
		if (Sk.Branches[b].Level == 0) { TrunkIdx = b; break; }
	}
	if (TrunkIdx == INDEX_NONE) return false;
	const FTreeBranch& Trunk = Sk.Branches[TrunkIdx];
	auto Project = [&F](FVector P)
	{
		for (int32 k = 0; k < 6; ++k) P -= F.Gradient(P).GetSafeNormal() * F.Distance(P);
		return P;
	};
	const FVector NestPos = Project(Director->GetNest()->GetActorLocation() + FVector(0, 0, 20));
	float TStart = 0.f, TEnd = 1.f;
	bool bStart = false;
	for (int32 k = 0; k < Trunk.Samples.Num(); ++k)
	{
		const float T = Trunk.SampleDist[k] / FMath::Max(Trunk.Length(), 1.f);
		if (!bStart && Trunk.Samples[k].Z > NestPos.Z + 60.0) { TStart = T; bStart = true; }
		if (Trunk.Samples[k].Z > Sk.TrunkBase.Z + Tuning.NestSideClimb) { TEnd = T; break; }
	}
	if (TEnd <= TStart) return false;
	FVector Dir = (NestPos - TreeSkeleton::SampleAt(Trunk, TStart, nullptr, nullptr)).GetSafeNormal2D();
	if (Dir.IsNearlyZero()) Dir = FVector::ForwardVector;
	TArray<FVector> Guides;
	Guides.Add(NestPos);
	const int32 Steps = FMath::Max(8, FMath::CeilToInt((TEnd - TStart) * Trunk.Length() / 40.f));
	for (int32 k = 0; k <= Steps; ++k)
	{
		float R = 0.f;
		const FVector C = TreeSkeleton::SampleAt(Trunk, FMath::Lerp(TStart, TEnd, float(k) / Steps), &R, nullptr);
		Guides.Add(Project(C + Dir * (R + 60.0)));
	}
	Out.Add({ Guides[0], F.Gradient(Guides[0]).GetSafeNormal() });
	for (int32 g = 1; g < Guides.Num(); ++g)
	{
		const FVector A = Out.Last().Pos, B = Guides[g];
		const int32 N = FMath::Max(1, FMath::CeilToInt(FVector::Dist(A, B) / 12.0));
		for (int32 k = 1; k <= N; ++k)
		{
			const FVector P = Project(FMath::Lerp(A, B, double(k) / N));
			Out.Add({ P, F.Gradient(P).GetSafeNormal() });
		}
	}
	return Out.Num() > 2;
}

bool AFlySystem::PickWaitWindow(const TArray<FTrailPoint>& R, int32 Slot, FStretchPick& Out) const
{
	// The first qualifying window from the nest: low, where every scout going up passes (not the least exposed one
	// anywhere on a long shared stretch, which can be 30 m up).
	if (FindStretchOnRoute(R, Slot, Out, 0.f, true)) return true;
	if (!Tree || R.Num() < 2) return false;
	// Red bark all along: the first window that is far and high enough and apart from the other swarms.
	const double GroundZ = Tree->GetSkeleton().TrunkBase.Z;
	const double Apart = Tuning.StretchLength + 2.0 * Tuning.PesterRadius;
	double Along = 0.0;
	for (int32 i = 0; i < R.Num(); ++i)
	{
		if (i > 0) Along += FVector::Dist(R[i - 1].Pos, R[i].Pos);
		if (Along < Tuning.MinFromNest || R[i].Pos.Z - GroundZ < Tuning.MinHeight) continue;
		double W = 0.0;
		int32 j = i;
		while (j + 1 < R.Num() && W < Tuning.StretchLength) { W += FVector::Dist(R[j].Pos, R[j + 1].Pos); ++j; }
		if (W < Tuning.StretchLength * 0.9) return false;
		const FVector Mid = R[(i + j) / 2].Pos;
		bool bNear = false;
		for (int32 s = 0; s < Swarms.Num() && !bNear; ++s)
		{
			if (s != Slot && Swarms[s].State == ESwarmState::Present) bNear = FVector::Dist(Swarms[s].Center, Mid) < Apart;
		}
		if (bNear) continue;
		Out.From = i;
		Out.To = j;
		Out.Exposure = Wind ? Wind->GetExposure(Mid, R[(i + j) / 2].Normal) : 0.f;
		return true;
	}
	return false;
}

void AFlySystem::PlaceWaitingOnShared(const TCHAR* Why)
{
	const ATrailNetwork* Trails = Director->GetTrails();
	TArray<int32> Old;
	for (int32 p = 0; p < Trails->NumPaths(); ++p)
	{
		if (Trails->IsYesterdayPath(p) && Trails->GetPoints(p).Num() >= 2) Old.Add(p);
	}
	// The longest stretch from the nest that every old trail shares (each of them tried as the reference).
	TArray<FTrailPoint> Shared, Try;
	double SharedLen = 0.0;
	int32 SharedPath = INDEX_NONE;
	for (int32 a : Old)
	{
		TArray<int32> Others = Old;
		Others.Remove(a);
		const double L = SharedPrefix(a, Others, Try);
		if (L > SharedLen) { SharedLen = L; Shared = Try; SharedPath = a; }
	}
	const bool bShared = SharedPath != INDEX_NONE && SharedLen >= Tuning.MinFromNest + Tuning.StretchLength;
	TArray<FTrailPoint> NestSide;
	const bool bNestSide = !bShared && BuildNestSideRoute(NestSide);
	const TArray<FTrailPoint>& Route = bShared ? Shared : NestSide;
	const FString Where = bShared ? FString::Printf(TEXT("the %.1f m that yesterday's %d trails share from the nest"), SharedLen / 100.0, Old.Num())
		: Old.Num() > 0 ? FString::Printf(TEXT("the nest's side of the trunk (yesterday's %d trails share only %.1f m)"), Old.Num(), SharedLen / 100.0)
		: FString(TEXT("the nest's side of the trunk (no trail from yesterday)"));
	for (int32 i = 0; i < Swarms.Num(); ++i)
	{
		if (Swarms[i].State != ESwarmState::Waiting) continue;
		FStretchPick P;
		if ((bShared || bNestSide) && PickWaitWindow(Route, i, P))
		{
			UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d waits on %s"), i, *Where);
			// An old-trail placement (bOld), so it moves to a live trail's stretch as soon as one qualifies (TryMoveOld).
			PlaceOnRoute(i, Route, P, bShared ? SharedPath : 9999, Why);
		}
		else
		{
			UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d finds no waiting stretch on %s"), i, *Where);
		}
	}
}

void AFlySystem::TryMoveOld(const TCHAR* Why)
{
	if (!Tuning.bEarlySwarm) return;
	for (int32 i = 0; i < Swarms.Num(); ++i)
	{
		if (Swarms[i].State != ESwarmState::Present || !Swarms[i].bOld) continue;
		FStretchPick P;
		if (FindStretch(INDEX_NONE, i, true, P)) Place(i, P, Why);
	}
}

void AFlySystem::PlaceOnRoute(int32 Slot, const TArray<FTrailPoint>& Route, const FStretchPick& Pick, int32 OldPath, const TCHAR* Why)
{
	if (!Swarms.IsValidIndex(Slot) || Route.Num() < 2) return;
	const TArray<FTrailPoint> RouteCopy = Route; // Route may be this swarm's own OldRoute
	const TArray<FTrailPoint>& R = RouteCopy;
	FSwarm& S = Swarms[Slot];
	// Moving from a place in sight (O2b): the look flies over instead of starting afresh.
	S.bMoved = Tuning.bEarlySwarm && S.State == ESwarmState::Present && !S.bFixed;
	S.MoveFrom = S.Center + S.CenterN * Tuning.HoverHeight;
	// In flight it does nothing: no pestering, no scattering, until it has arrived (or faded in).
	S.ArriveAt = S.bMoved ? Clock + FMath::Max(Tuning.FlightSeconds, 2.f) : 0.0;
	S.State = ESwarmState::Present;
	S.bFixed = false;
	S.bOld = OldPath != INDEX_NONE;
	S.Line = S.bOld ? INDEX_NONE : Pick.Line;
	if (S.bOld) S.OldRoute = R;
	else S.OldRoute.Reset();
	struct FL { const TArray<FTrailPoint>& Route; int32 Number; } L{ R, S.bOld ? 0 : (Lines && Lines->GetLines().IsValidIndex(Pick.Line) ? Lines->GetLines()[Pick.Line].Number : 0) };
	S.From = FMath::Clamp(FMath::Min(Pick.From, Pick.To), 0, L.Route.Num() - 1);
	S.To = FMath::Clamp(FMath::Max(Pick.From, Pick.To), 0, L.Route.Num() - 1);
	S.Exposure = Pick.Exposure;
	S.Pts.Reset();
	S.Normals.Reset();
	double Since = 1e9;
	for (int32 k = S.From; k <= S.To; ++k)
	{
		if (k > S.From) Since += FVector::Dist(L.Route[k - 1].Pos, L.Route[k].Pos);
		if (Since >= 20.0 || k == S.To)
		{
			S.Pts.Add(L.Route[k].Pos);
			S.Normals.Add(L.Route[k].Normal);
			Since = 0.0;
		}
	}
	const int32 Mid = (S.From + S.To) / 2;
	S.Center = L.Route[Mid].Pos;
	S.CenterN = L.Route[Mid].Normal.GetSafeNormal();
	FBox B(ForceInit);
	for (const FVector& P : S.Pts) B += P;
	S.BoundsCenter = B.GetCenter();
	S.BoundsRadius = B.GetExtent().Size();
	++S.Serial;
	++Placements;
	double FromNest = 0.0;
	for (int32 k = 1; k <= Mid; ++k) FromNest += FVector::Dist(L.Route[k - 1].Pos, L.Route[k].Pos);
	double RouteLen = FromNest;
	for (int32 k = Mid + 1; k < L.Route.Num(); ++k) RouteLen += FVector::Dist(L.Route[k - 1].Pos, L.Route[k].Pos);
	UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d settles on %s (%s), %.1f m along it from the nest (%.1f m from the patch) at %s, exposure %.2f (route points %d..%d)%s%s"),
		Slot, *(S.bOld ? (OldPath == 9999 ? FString(TEXT("the nest's side of the trunk (waiting)")) : FString::Printf(TEXT("old trail %d (yesterday's)"), OldPath)) : FString::Printf(TEXT("Trail %d"), L.Number)), Why, FromNest / 100.0, (RouteLen - FromNest) / 100.0, *S.Center.ToCompactString(), S.Exposure, S.From, S.To,
		Pick.bFallback ? TEXT(", fallback: a short trail, the stretch farthest from the patch") : TEXT(""),
		S.bMoved ? *FString::Printf(TEXT(", flying over from %s"), *S.MoveFrom.ToCompactString()) : TEXT(""));
}

void AFlySystem::TryPlaceWaiting(const TCHAR* Why, bool bQuiet)
{
	for (int32 i = 0; i < Swarms.Num(); ++i)
	{
		if (Swarms[i].State != ESwarmState::Waiting) continue;
		FStretchPick P;
		if (FindStretch(INDEX_NONE, i, true, P))
		{
			Place(i, P, Why);
		}
		else if (Lines && Lines->NumLiveLines() > 0 && !bQuiet)
		{
			UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d finds no stretch (%s): no live trail with %.0f m of bark under exposure %.2f, %.0f m from the nest and %.0f m from the leaves"),
				i, Why, Tuning.StretchLength / 100.f, Tuning.MaxExposure, Tuning.MinFromNest / 100.f,
				FMath::Min(Tuning.MinFromPatch, Tuning.FallbackMinFromPatch) / 100.f);
		}
	}
}

void AFlySystem::ReForm(int32 Slot, const TCHAR* Why)
{
	if (!Swarms.IsValidIndex(Slot)) return;
	FSwarm& S = Swarms[Slot];
	S.State = ESwarmState::Waiting;
	S.Line = INDEX_NONE;
	const int32 Line = BusiestLiveLine(Slot);
	FStretchPick P;
	if (Line != INDEX_NONE && FindStretchOnLine(Line, Slot, P))
	{
		Place(Slot, P, Why);
	}
	else
	{
		UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d (%s) finds no live trail with a sheltered stretch; it waits for the next shift"), Slot, Why);
		PlaceWaitingOnOld(Why);
	}
}

void AFlySystem::Scatter(int32 Slot, const AAntPawn* By)
{
	FSwarm& S = Swarms[Slot];
	const int32 Number = Lines && Lines->GetLines().IsValidIndex(S.Line) ? Lines->GetLines()[S.Line].Number : 0;
	S.State = ESwarmState::Scattered;
	S.Until = Clock + FMath::Max(Tuning.ScatterSeconds, 0.f);
	++S.ScatterSerial;
	++Scatters;
	UE_LOG(LogLeafline, Log, TEXT("Flies: %s scatters swarm %d on Trail %d; it re-forms in %.0f s"), *Describe(By), Slot, Number, Tuning.ScatterSeconds);
}

void AFlySystem::ScatterNear(const FVector& P, float Radius, const TCHAR* Why)
{
	if (!Tuning.bFlies) return;
	for (int32 i = 0; i < Swarms.Num(); ++i)
	{
		FSwarm& S = Swarms[i];
		if (S.State != ESwarmState::Present) continue;
		const double D = DistToStretch(S, P);
		if (D >= Radius) continue;
		const int32 Number = Lines && Lines->GetLines().IsValidIndex(S.Line) ? Lines->GetLines()[S.Line].Number : 0;
		S.State = ESwarmState::Scattered;
		S.Until = Clock + FMath::Max(Tuning.ScatterSeconds, 0.f);
		++S.ScatterSerial;
		++Scatters;
		UE_LOG(LogLeafline, Log, TEXT("Flies: %s scatter swarm %d on Trail %d (%.1f m away); it re-forms in %.0f s"), Why, i, Number, D / 100.0, Tuning.ScatterSeconds);
	}
}

void AFlySystem::Clear(int32 Slot)
{
	if (!Swarms.IsValidIndex(Slot)) return;
	FSwarm& S = Swarms[Slot];
	S.State = ESwarmState::Waiting;
	S.Line = INDEX_NONE;
	S.bFixed = false;
	S.bOld = false;
	S.bMoved = false;
	S.OldRoute.Reset();
	S.Pts.Reset();
	S.Normals.Reset();
}

void AFlySystem::ClearAll()
{
	for (int32 i = 0; i < Swarms.Num(); ++i) Clear(i);
}

void AFlySystem::GatherLaden(TArray<AAntPawn*>& Out) const
{
	Out.Reset();
	// Scouts walking home on their own (by roster index), then recruits walking back laden (by pool index): a fixed order.
	if (Director)
	{
		for (int32 i = 0; i < Director->NumWorkers(); ++i)
		{
			AAntPawn* A = Director->GetWorkerPawn(i);
			// Left out: only the ant the player holds in a shift (it scatters swarms instead). In the harvest the controller can
			// stay on the last scout walking home; possession alone is no protection then.
			if (!A || A->IsVanishing() || !A->IsCarrying() || IsPlayersAnt(A) || Director->GetWorkerState(i) != EWorkerState::Returning) continue;
			const UAntMovementComponent* M = A->GetAntMovement();
			if (M && M->GetState() == EAntState::Returning) Out.Add(A);
		}
	}
	if (Lines)
	{
		for (int32 i = 0; i < Lines->GetPoolSize(); ++i)
		{
			AAntPawn* A = Lines->GetRecruitPawn(i);
			if (A && !A->IsVanishing() && A->IsCarrying() && Lines->GetRecruitState(i) == ERecruitState::Laden) Out.Add(A);
		}
	}
}

bool AFlySystem::IsGuarded(const AAntPawn* Ant) const
{
	return Ant && AreGuardsOn() && Ant->IsPieceGuarded();
}

namespace
{
	int32 GuardLevel(const UObject* Context)
	{
		const UWorld* World = Context ? Context->GetWorld() : nullptr;
		const ULeaflineGameInstance* GI = World ? Cast<ULeaflineGameInstance>(World->GetGameInstance()) : nullptr;
		return GI ? GI->GetUpgradeLevel(static_cast<int32>(ELeaflineUpgrade::Guards)) : 0;
	}
}

bool AFlySystem::IsRecruitTripGuarded(int32 TripCount) const
{
	if (!AreGuardsOn() || TripCount < 0) return false;
	const int32 Every = FMath::RoundToInt(LeaflineUpgrades::GetEffect(static_cast<int32>(ELeaflineUpgrade::Guards), GuardLevel(this)));
	// By count, never by chance: level 1 the 3rd, 6th, 9th ... trip of the day, level 2 every second, level 3 all.
	return Every > 0 && (TripCount + 1) % Every == 0;
}

bool AFlySystem::AreScoutPiecesGuarded() const
{
	return AreGuardsOn() && GuardLevel(this) >= 1;
}

void AFlySystem::GatherPromptHorizons(TArray<FTrailPoint>& Out) const
{
	Out.Reset();
	if (!Director || !Director->Tuning.bShiftToReturning || bIgnorePromptHorizon) return;
	for (int32 i = 0; i < Director->NumWorkers(); ++i)
	{
		const AAntPawn* A = Director->GetWorkerPawn(i);
		// Also one the player is still on: right after a send-home the player stays with it for a moment (the hand-off),
		// then it walks on alone; one the player has shifted to scatters a swarm anyway.
		if (!A || A->IsVanishing() || !A->IsCarrying() || IsGuarded(A)) continue;
		const UAntMovementComponent* M = A->GetAntMovement();
		if (Director->GetWorkerState(i) != EWorkerState::Returning || !M || M->GetState() != EAntState::Returning) continue;
		const TArray<FTrailPoint>& R = M->GetFollowPoints();
		if (R.Num() < 2) continue;
		const int32 Dir = M->GetFollowDir() >= 0 ? 1 : -1;
		// PromptSeconds plus 2 s: the hand-off after a send-home (1.4 s) comes off the warning.
		const double MaxDist = FMath::Max(M->GetVelocity().Size(), 150.0) * (Tuning.PromptSeconds + 2.0);
		FVector Prev = M->GetSurfacePosition();
		double Dist = 0.0;
		for (int32 k = FMath::Clamp(M->GetFollowIndex(), 0, R.Num() - 1); k >= 0 && k < R.Num(); k += Dir)
		{
			Dist += FVector::Dist(Prev, R[k].Pos);
			Prev = R[k].Pos;
			if (Dist > MaxDist) break;
			Out.Add(R[k]);
		}
	}
}

float AFlySystem::SecondsToSwarm(const AAntPawn* Ant, float Horizon) const
{
	const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
	if (!M) return -1.f;
	const TArray<FTrailPoint>& R = M->GetFollowPoints();
	if (R.Num() < 2) return -1.f;
	const int32 Dir = M->GetFollowDir() >= 0 ? 1 : -1;
	// Its speed along the route now (a laden scout walks home at a steady pace); a floor (a laden scout walks home at 120 to 180 cm/s) so a pause, or the moment it turns for home, does not shorten the warning.
	const double Speed = FMath::Max(M->GetVelocity().Size(), 150.0);
	const double MaxDist = Speed * Horizon;
	FVector Prev = M->GetSurfacePosition();
	double Dist = 0.0;
	for (int32 k = FMath::Clamp(M->GetFollowIndex(), 0, R.Num() - 1); k >= 0 && k < R.Num(); k += Dir)
	{
		Dist += FVector::Dist(Prev, R[k].Pos);
		Prev = R[k].Pos;
		if (Dist > MaxDist) return -1.f;
		for (const FSwarm& S : Swarms)
		{
			if (S.State == ESwarmState::Present && DistToStretchFacing(S, R[k].Pos, R[k].Normal) < Tuning.PesterRadius) return (float)(Dist / Speed);
		}
	}
	return -1.f;
}

int32 AFlySystem::GetPromptWorker(float* OutSeconds) const
{
	if (OutSeconds) *OutSeconds = -1.f;
	if (!Tuning.bFlies || !Director || Director->GetPhase() != EDayPhase::Shift || IsHiddenByWind()) return INDEX_NONE;
	bool bAny = false;
	for (const FSwarm& S : Swarms) bAny |= S.State == ESwarmState::Present;
	if (!bAny) return INDEX_NONE;
	int32 Best = INDEX_NONE;
	float BestT = 1e9f;
	for (int32 i = 0; i < Director->NumWorkers(); ++i)
	{
		const AAntPawn* A = Director->GetWorkerPawn(i);
		if (!A || A->IsVanishing() || !A->IsCarrying() || A->IsPlayerControlled() || IsGuarded(A)) continue;
		if (Director->GetWorkerState(i) != EWorkerState::Returning || !A->GetAntMovement() || A->GetAntMovement()->GetState() != EAntState::Returning) continue;
		const float T = SecondsToSwarm(A, Tuning.PromptSeconds);
		if (T >= 0.f && T < BestT)
		{
			BestT = T;
			Best = i;
		}
	}
	if (OutSeconds && Best != INDEX_NONE) *OutSeconds = BestT;
	return Best;
}

double AFlySystem::DistToNearestStretch(const FVector& P) const
{
	double Best = 1e9;
	for (const FSwarm& S : Swarms)
	{
		if (S.State != ESwarmState::Waiting) Best = FMath::Min(Best, DistToStretch(S, P));
	}
	return Best;
}

void AFlySystem::RequestSwarmNow(int32 LineNumber, bool bHere)
{
	bRequest = true;
	RequestLine = LineNumber;
	bRequestHere = bHere;
	bRequestAtAnt = false;
}

void AFlySystem::RequestSwarmAtAnt(float UpCm)
{
	bRequest = true;
	bRequestAtAnt = true;
	RequestUp = UpCm;
}

void AFlySystem::LogTrailExposure(int32 LineNumber) const
{
	if (!Lines || !Wind) return;
	for (const FColonyLine& L : Lines->GetLines())
	{
		if (LineNumber > 0 && L.Number != LineNumber) continue;
		int32 Bands[3] = { 0, 0, 0 };
		float Min = 1.f, Max = 0.f;
		double Since = 1e9, Len = 0.0;
		int32 N = 0;
		for (int32 k = 0; k < L.Route.Num(); ++k)
		{
			const double Step = k > 0 ? FVector::Dist(L.Route[k - 1].Pos, L.Route[k].Pos) : 0.0;
			Since += Step;
			Len += Step;
			if (Since < 50.0) continue;
			Since = 0.0;
			const float E = Wind->GetExposure(L.Route[k].Pos, L.Route[k].Normal);
			Min = FMath::Min(Min, E);
			Max = FMath::Max(Max, E);
			++Bands[E < 0.25f ? 0 : (E < 0.6f ? 1 : 2)];
			++N;
		}
		UE_LOG(LogLeafline, Log, TEXT("Flies: Trail %d exposure along its %.1f m route (every 50 cm, %d samples): min %.2f, max %.2f; sheltered %d, partly %d, exposed %d"),
			L.Number, Len / 100.0, N, Min, Max, Bands[0], Bands[1], Bands[2]);
	}
}

void AFlySystem::DebugRouteTest(float Deg) const
{
	if (!Tree || !Wind) return;
	// A straight climb: points every 10 cm up the trunk's face at Deg from windward, each projected onto the walking field.
	const FTreeField& Field = Tree->GetField();
	const FVector Base = Tree->GetSkeleton().TrunkBase;
	const FVector Side = FRotator(0.f, Deg, 0.f).RotateVector(-Wind->GetDirection().GetSafeNormal2D());
	TArray<FTrailPoint> Route;
	for (float Z = 200.f; Z <= 3200.f; Z += 10.f)
	{
		FTrailPoint T;
		T.Pos = Base + FVector(0.0, 0.0, Z) + Side * 1100.0;
		T.Normal = Side;
		if (!Field.Project(T.Pos, T.Normal, 1.5f)) continue;
		Route.Add(T);
	}
	int32 Bands[3] = { 0, 0, 0 };
	float Min = 1.f, Max = 0.f;
	for (int32 k = 0; k < Route.Num(); k += 5)
	{
		const float E = Wind->GetExposure(Route[k].Pos, Route[k].Normal);
		Min = FMath::Min(Min, E);
		Max = FMath::Max(Max, E);
		++Bands[E < 0.25f ? 0 : (E < 0.6f ? 1 : 2)];
	}
	FStretchPick P;
	const bool bFound = FindStretchWithFallback(Route, INDEX_NONE, P);
	UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesRedTest %.0f deg from windward: a %d-point climb up the trunk (2 to 32 m), exposure every 50 cm min %.2f, max %.2f; sheltered %d, partly %d, exposed %d -> %s"),
		Deg, Route.Num(), Min, Max, Bands[0], Bands[1], Bands[2],
		bFound ? *FString::Printf(TEXT("a swarm would settle at %.1f m up (exposure %.2f)"), (Route[(P.From + P.To) / 2].Pos.Z - Base.Z) / 100.0, P.Exposure)
		: TEXT("no swarm (no 3 m stretch under the exposure limit)"));
}

void AFlySystem::DebugGoto(int32 Slot, float Metres, bool bAim)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	if (!Ant || !Ant->GetAntMovement() || !Swarms.IsValidIndex(Slot) || Swarms[Slot].Pts.Num() == 0)
	{
		UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesGoto: no controlled ant or no swarm %d placed"), Slot);
		return;
	}
	const FSwarm& S = Swarms[Slot];
	FVector P = S.Pts[0], Facing = S.Pts.Num() > 1 ? S.Pts[1] - S.Pts[0] : FVector::UpVector;
	if (const TArray<FTrailPoint>* RouteP = SwarmRoute(S))
	{
		const TArray<FTrailPoint>& R = *RouteP;
		if (Metres < 0.f)
		{
			// O2: negative, on the patch side of the stretch, facing home down the trail (the own-ant prompt's test).
			int32 k = FMath::Clamp(S.To, 0, R.Num() - 1);
			double Fwd = 0.0;
			while (k + 1 < R.Num() && Fwd < -Metres * 100.0)
			{
				Fwd += FVector::Dist(R[k].Pos, R[k + 1].Pos);
				++k;
			}
			P = R[k].Pos;
			Facing = R[FMath::Max(k - 1, 0)].Pos - P;
		}
		else
		{
		int32 k = FMath::Clamp(S.From, 0, R.Num() - 1);
		double Back = 0.0;
		while (k > 0 && Back < Metres * 100.0)
		{
			Back += FVector::Dist(R[k - 1].Pos, R[k].Pos);
			--k;
		}
		P = R[k].Pos;
		Facing = R[FMath::Min(k + 1, R.Num() - 1)].Pos - P;
		}
	}
	Ant->GetAntMovement()->TeleportTo(P, Facing.GetSafeNormal());
	UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesGoto: worker %d put %.1f m before swarm %d at %s"), Ant->GetWorkerIndex(), Metres, Slot, *P.ToCompactString());
	if (bAim)
	{
		// The camera turns along the bark toward the swarm (after its next tick has caught up with the teleport).
		const FVector D = ((S.Center + S.CenterN * Tuning.HoverHeight) - P).GetSafeNormal();
		TWeakObjectPtr<ALeaflinePlayerController> WeakPC(Cast<ALeaflinePlayerController>(PC));
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakPC, D](float)
		{
			if (ALeaflinePlayerController* C = WeakPC.Get())
			{
				if (AAntCamera* Cam = C->GetAntCamera()) Cam->DebugAimDirection(D, 12.f);
			}
			return false;
		}), 0.4f);
	}
}

void AFlySystem::DoRequest()
{
	bRequest = false;
	if (!Tuning.bFlies || !Lines)
	{
		UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesNow: flies are off (Leaf.Tune flies bFlies True)"));
		return;
	}
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const AAntPawn* Ant = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	const FVector AntPos = Ant && Ant->GetAntMovement() ? Ant->GetAntMovement()->GetSurfacePosition() : FVector::ZeroVector;
	if (bRequestAtAnt)
	{
		// A test swarm over the bark at the ant: points every 20 cm along the bark's "up" through a centre UpCm above it.
		if (!Ant || !Tree) return;
		const FTreeField& Field = Tree->GetField();
		const FVector N0 = Ant->GetAntMovement()->GetSurfaceNormal();
		FVector Up = FVector::UpVector - N0 * FVector::DotProduct(FVector::UpVector, N0);
		if (Up.SizeSquared() < 0.01) Up = Ant->GetActorForwardVector() - N0 * FVector::DotProduct(Ant->GetActorForwardVector(), N0);
		Up = Up.GetSafeNormal();
		if (Swarms.Num() == 0) Swarms.SetNum(1);
		FSwarm& S = Swarms[0];
		S.Pts.Reset();
		S.Normals.Reset();
		const int32 Steps = FMath::Max(FMath::RoundToInt(Tuning.StretchLength / 20.f), 1);
		for (int32 k = 0; k <= Steps; ++k)
		{
			FVector P = AntPos + Up * (RequestUp - Tuning.StretchLength * 0.5f + Tuning.StretchLength * k / Steps) + N0 * 5.0;
			FVector Nn = N0;
			Field.Project(P, Nn, 1.5f);
			S.Pts.Add(P);
			S.Normals.Add(Nn);
		}
		S.State = ESwarmState::Present;
		S.bFixed = true;
		S.Line = INDEX_NONE;
		S.Center = S.Pts[Steps / 2];
		S.CenterN = S.Normals[Steps / 2].GetSafeNormal();
		S.Exposure = Wind ? Wind->GetExposure(S.Center, S.CenterN) : 0.f;
		FBox B(ForceInit);
		for (const FVector& P : S.Pts) B += P;
		S.BoundsCenter = B.GetCenter();
		S.BoundsRadius = B.GetExtent().Size();
		++S.Serial;
		UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesNow ant: test swarm at %s (%.0f cm up the bark from worker %d), exposure %.2f"),
			*S.Center.ToCompactString(), RequestUp, Ant->GetWorkerIndex(), S.Exposure);
		return;
	}
	int32 LineIdx = INDEX_NONE;
	int32 NearestPt = INDEX_NONE;
	const TArray<FColonyLine>& All = Lines->GetLines();
	if (RequestLine > 0)
	{
		for (int32 i = 0; i < All.Num(); ++i) if (All[i].Number == RequestLine) LineIdx = i;
	}
	double Best = 1e18;
	for (int32 i = 0; i < All.Num(); ++i)
	{
		if (LineIdx != INDEX_NONE && i != LineIdx) continue;
		for (int32 k = 0; k < All[i].Route.Num(); ++k)
		{
			const double D = FVector::DistSquared(All[i].Route[k].Pos, AntPos);
			if (D < Best)
			{
				Best = D;
				if (RequestLine <= 0) LineIdx = i;
				NearestPt = k;
			}
		}
	}
	if (LineIdx == INDEX_NONE)
	{
		UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesNow: no trail %s"), RequestLine > 0 ? *FString::Printf(TEXT("%d today"), RequestLine) : TEXT("laid today"));
		return;
	}
	if (Swarms.Num() == 0) Swarms.SetNum(1);
	FStretchPick P;
	if (bRequestHere)
	{
		// The stretch centred on the route point nearest the controlled ant (tests: ignores exposure and the 8 m rule).
		const TArray<FTrailPoint>& R = All[LineIdx].Route;
		int32 A = NearestPt, B = NearestPt;
		double Half = 0.0;
		while (Half < Tuning.StretchLength * 0.5 && (A > 0 || B + 1 < R.Num()))
		{
			if (A > 0) { Half += 0.5 * FVector::Dist(R[A - 1].Pos, R[A].Pos); --A; }
			if (B + 1 < R.Num()) { Half += 0.5 * FVector::Dist(R[B].Pos, R[B + 1].Pos); ++B; }
		}
		P.Line = LineIdx;
		P.From = A;
		P.To = B;
		P.Exposure = Wind ? Wind->GetExposure(R[NearestPt].Pos, R[NearestPt].Normal) : 0.f;
	}
	else
	{
		// A test placement: the prompt's warning horizon does not apply (tests put a swarm in a scout's way on purpose).
		bIgnorePromptHorizon = true;
		const bool bFound = FindStretchOnLine(LineIdx, 0, P);
		bIgnorePromptHorizon = false;
		if (bFound)
		{
			Place(0, P, TEXT("Leaf.FliesNow"));
			return;
		}
		UE_LOG(LogLeafline, Log, TEXT("Leaf.FliesNow: Trail %d has no stretch under exposure %.2f, %.0f m from the nest and %.0f m from the leaves: no swarm"),
			All[LineIdx].Number, Tuning.MaxExposure, Tuning.MinFromNest / 100.f, FMath::Min(Tuning.MinFromPatch, Tuning.FallbackMinFromPatch) / 100.f);
		return;
	}
	Place(0, P, TEXT("Leaf.FliesNow"));
}

void AFlySystem::LogDaySummary()
{
	bSummaryLogged = true;
	UE_LOG(LogLeafline, Log, TEXT("Flies: day %d summary: %d swarm placements, %d scattered, %d pieces dropped (%d recruits', %d scouts'), %d guarded pieces passed, %d laden ants passed while a gust hid the swarm, %d passed through in time"),
		Day, Placements, Scatters, PiecesDropped, RecruitPiecesDropped, PiecesDropped - RecruitPiecesDropped, GuardedPasses, HiddenPasses, QuickPasses);
}

void AFlySystem::LogSeenCheck(int32 LineIdx) const
{
	if (!Lines || !Lines->GetLines().IsValidIndex(LineIdx) || !Director || !Tree) return;
	const FColonyLine& L = Lines->GetLines()[LineIdx];
	const TArray<FTrailPoint>& R = L.Route;
	if (R.Num() < 2) return;
	const double SeeDist = 1200.0;
	double RouteLen = 0.0;
	for (int32 k = 1; k < R.Num(); ++k) RouteLen += FVector::Dist(R[k - 1].Pos, R[k].Pos);
	// One ball against the way up: the nearest approach, and whether any point within 12 m has a clear line from about
	// where the follow camera looks from (80 cm off the bark over the trail) to the ball.
	auto Check = [&](const FVector& Ball, const FString& Where)
	{
		double Along = 0.0, Best = 1e18, BestAlong = 0.0, BestZ = 0.0, FirstSeen = -1.0;
		bool bBestSight = false;
		for (int32 k = 0; k < R.Num(); ++k)
		{
			if (k > 0) Along += FVector::Dist(R[k - 1].Pos, R[k].Pos);
			const double D = FVector::Dist(R[k].Pos, Ball);
			if (D > SeeDist && D > Best) continue;
			const FVector Eye = R[k].Pos + R[k].Normal.GetSafeNormal() * 80.0;
			double Hit = 1.0;
			const bool bSight = !Tree->GetField().March(Eye, Ball, 5.0, Hit);
			if (D < Best)
			{
				Best = D;
				BestAlong = Along;
				BestZ = R[k].Pos.Z;
				bBestSight = bSight;
			}
			if (D <= SeeDist && bSight && FirstSeen < 0.0) FirstSeen = Along;
		}
		UE_LOG(LogLeafline, Log, TEXT("Flies: seen check: day %d, tree %d, Trail %d (route %.1f m): %s at %.1f m up: nearest %.1f m, %.1f m along the way up (%.1f m up), sight %s; within 12 m with sight: %s"),
			Director->GetDay(), Director->GetStage() + 1, L.Number, RouteLen / 100.0, *Where, Ball.Z / 100.0, Best / 100.0, BestAlong / 100.0, BestZ / 100.0,
			bBestSight ? TEXT("yes") : TEXT("no"),
			FirstSeen >= 0.0 ? *FString::Printf(TEXT("yes (from %.1f m along)"), FirstSeen / 100.0) : TEXT("no"));
	};
	bool bAny = false;
	// The day's first line: its scout walked up while the swarm was still on yesterday's trail (AutoPlay lays every line
	// in one frame, after the shift start has already moved the swarm).
	if (L.Number == 1)
	{
		for (int32 b = 0; b < DayStartBall.Num(); ++b)
		{
			bAny = true;
			Check(DayStartBall[b], FString::Printf(TEXT("swarm on yesterday's trail at the day's start (%d), its scout's walk up"), b));
		}
	}
	for (int32 si = 0; si < Swarms.Num(); ++si)
	{
		const FSwarm& S = Swarms[si];
		if (S.State != ESwarmState::Present || S.bFixed) continue;
		bAny = true;
		const int32 OnNumber = S.bOld ? 0 : (Lines->GetLines().IsValidIndex(S.Line) ? Lines->GetLines()[S.Line].Number : 0);
		Check(S.Center + S.CenterN * Tuning.HoverHeight, FString::Printf(TEXT("swarm %d now on %s"), si,
			S.bOld ? TEXT("yesterday's trail") : *FString::Printf(TEXT("Trail %d"), OnNumber)));
	}
	if (!bAny)
	{
		UE_LOG(LogLeafline, Log, TEXT("Flies: seen check: day %d, tree %d, Trail %d: no swarm out while it was laid"), Director->GetDay(), Director->GetStage() + 1, L.Number);
	}
}

void AFlySystem::LogInfo() const
{
	UE_LOG(LogLeafline, Log, TEXT("Flies: %s, day %d (%s%s), %d swarm slots, hidden by the wind %d, clock %.1f s; today %d dropped (%d recruits'), %d scattered"),
		Tuning.bFlies ? TEXT("on") : TEXT("off"), Day, bFlyDay ? TEXT("fly day") : TEXT("no flies"), bFirstFlyDay ? TEXT(", first") : TEXT(""),
		Swarms.Num(), IsHiddenByWind() ? 1 : 0, Clock, PiecesDropped, RecruitPiecesDropped, Scatters);
	for (int32 i = 0; i < Swarms.Num(); ++i)
	{
		const FSwarm& S = Swarms[i];
		const int32 Number = Lines && Lines->GetLines().IsValidIndex(S.Line) ? Lines->GetLines()[S.Line].Number : 0;
		UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d %s, Trail %d, at %s, exposure %.2f%s"), i,
			S.State == ESwarmState::Present ? TEXT("present") : S.State == ESwarmState::Scattered ? TEXT("scattered") : TEXT("waiting"),
			Number, *S.Center.ToCompactString(), S.Exposure,
			S.State == ESwarmState::Scattered ? *FString::Printf(TEXT(", re-forms in %.0f s"), S.Until - Clock) : TEXT(""));
		UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d look: alpha %.2f, %d specks round %s (%.0f cm from the camera)%s; %d quads drawn last frame"), i,
			S.VisAlpha, S.Specks.Num(), *S.VisCenter.ToCompactString(), FVector::Dist(S.VisCenter, LastCamPos),
			S.Specks.Num() > 0 ? *FString::Printf(TEXT(", first speck at %s"), *S.Specks[0].Pos.ToCompactString()) : TEXT(""), LastUsedQuads);
		UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d hum: %s, %.1f m from the listener, volume %.3f (%s)"), i, S.Hum.IsValid() ? TEXT("playing") : TEXT("silent"),
			S.HumDist / 100.f, S.HumVol, S.bHumCarry ? TEXT("carries, bHumCarries") : TEXT("O2 falloff"));
		UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d shadow: %d disc(s) drawn last frame, material %s, %d points at %s"), i, LastShadows,
			ShadowMaterial ? *ShadowMaterial->GetName() : TEXT("none"), S.ShadowPts.Num(), *S.ShadowAt.ToCompactString());
	}
}

void AFlySystem::Advance(float Dt)
{
	if (!Director) return;
	if (bRequest) DoRequest();
	if (!Tuning.bFlies)
	{
		bool bAny = false;
		for (const FSwarm& S : Swarms) bAny |= S.State != ESwarmState::Waiting;
		if (bAny) ClearAll();
		Dwell.Reset();
		return;
	}
	if (!InSimPhase())
	{
		const EDayPhase Ph = Director->GetPhase();
		if (Ph == EDayPhase::AllHome || Ph == EDayPhase::Recap || Ph == EDayPhase::EndCard || Ph == EDayPhase::Nest)
		{
			if (IsActiveToday() && !bSummaryLogged) LogDaySummary();
			bool bAny = false;
			for (const FSwarm& S : Swarms) bAny |= S.State != ESwarmState::Waiting;
			if (bAny) ClearAll();
		}
		Dwell.Reset();
		return;
	}
	Clock += Dt;
	const bool bShift = Director->GetPhase() == EDayPhase::Shift;

	// At the start of each shift, swarms without a place look at the live lines.
	const int32 Shifts = Director->GetShiftsStarted();
	if (Shifts != LastShifts)
	{
		LastShifts = Shifts;
		// Also in the harvest: AutoPlay's scouts lay their lines in one frame and the harvest starts in the same frame.
		if (IsActiveToday())
		{
			TryMoveOld(TEXT("a shift starts"));
			TryPlaceWaiting(TEXT("a shift starts"));
		}
	}
	// O2b: from the start of a fly day a swarm is out, on yesterday's trails, before any line is live.
	if (Tuning.bEarlySwarm && !bEarlyDone && IsActiveToday() && bShift)
	{
		bEarlyDone = true;
		PlaceWaitingOnOld(TEXT("the day starts"));
	}
	// A new trail is a chance too (the last scout's trail can be the only one with a sheltered stretch, and the harvest
	// starts with no further shift).
	const int32 NumLines = Lines ? Lines->GetLines().Num() : 0;
	if (NumLines != LastLineCount)
	{
		if (IsActiveToday())
		{
			for (int32 k = FMath::Max(LastLineCount, 0); k < NumLines; ++k)
			{
				LogSeenCheck(k); // before the swarms move to it: where they were while its scout walked up
				LogLineCheck(k);
			}
		}
		LastLineCount = NumLines;
		if (IsActiveToday() && NumLines > 0)
		{
			TryMoveOld(TEXT("a trail is laid"));
			TryPlaceWaiting(TEXT("a trail is laid"));
		}
	}
	// A stretch was passed over for a scout walking home towards it: look again every 2 s until it has passed (quietly).
	if (bPromptBlocked && Clock >= NextBlockedRetry)
	{
		bPromptBlocked = false;
		NextBlockedRetry = Clock + 2.0;
		bool bWaiting = false;
		for (const FSwarm& S : Swarms) bWaiting |= S.State == ESwarmState::Waiting || (S.State == ESwarmState::Present && S.bOld);
		if (bWaiting && IsActiveToday())
		{
			TryMoveOld(TEXT("a scout has passed"));
			TryPlaceWaiting(TEXT("a scout has passed"), true);
		}
	}
	// Scatters the frame latched (LatchScatter), taken here so the fixed steps decide; also just as a gust warning starts.
	for (int32 i = 0; i < Swarms.Num(); ++i)
	{
		if (!Swarms[i].bScatterLatched) continue;
		Swarms[i].bScatterLatched = false;
		if (Swarms[i].State == ESwarmState::Present && bShift && Clock >= Swarms[i].ArriveAt) Scatter(i, Swarms[i].ScatterBy.Get());
	}
	for (int32 i = 0; i < Swarms.Num(); ++i)
	{
		FSwarm& S = Swarms[i];
		if (S.State == ESwarmState::Scattered && Clock + 1e-6 >= S.Until && S.bFixed)
		{
			S.State = ESwarmState::Present; // a test swarm re-forms where it was
			++S.Serial;
			UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d re-forms at %s (test swarm)"), i, *S.Center.ToCompactString());
		}
		else if (S.State == ESwarmState::Scattered && Clock + 1e-6 >= S.Until) ReForm(i, TEXT("re-forms after scattering"));
		else if (S.State == ESwarmState::Present && !S.bFixed && !S.bOld && !IsLineBusy(S.Line))
		{
			ReForm(i, TEXT("its trail ran dry"));
		}
	}

	bool bAnyPresent = false;
	for (const FSwarm& S : Swarms) bAnyPresent |= S.State == ESwarmState::Present;
	const bool bGustHidden = IsHiddenByWind();
	if (bGustHidden != bWasHidden)
	{
		bWasHidden = bGustHidden;
		HiddenSeen.Reset();
		if (bAnyPresent) UE_LOG(LogLeafline, Log, TEXT("Flies: %s"), Tuning.bClingInGust
			? (bGustHidden ? TEXT("a gust is coming: the swarms drop to the bark (harmless while down)") : TEXT("calm again: the swarms lift off"))
			: (bGustHidden ? TEXT("a gust is coming: the swarms sink out of sight") : TEXT("calm again: the swarms are back")));
	}
	if (bAnyPresent && bGustHidden)
	{
		// A laden ant passing a swarm the gust hides goes by freely (logged once per ant and gust, for the tests).
		TArray<AAntPawn*> Passing;
		GatherLaden(Passing);
		for (AAntPawn* A : Passing)
		{
			for (int32 i = 0; i < Swarms.Num(); ++i)
			{
				if (Swarms[i].State != ESwarmState::Present || HiddenSeen.Contains(A)) continue;
				const UAntMovementComponent* AM = A->GetAntMovement();
				if (DistToStretchFacing(Swarms[i], AM->GetSurfacePosition(), AM->GetSurfaceNormal()) >= Tuning.PesterRadius) continue;
				HiddenSeen.Add(A);
				++HiddenPasses;
				UE_LOG(LogLeafline, Log, TEXT("Flies: %s passes swarm %d's stretch with its piece while a gust hides the swarm"), *Describe(A), i);
			}
		}
	}
	if (!bAnyPresent || bGustHidden)
	{
		Dwell.Reset();
		return;
	}

	// Laden ants inside a swarm (on its face of the bark): longer than PesterSeconds in one swarm and the piece goes (a
	// guarded piece passes). Every swarm keeps its own timer per ant.
	TArray<AAntPawn*> Laden;
	GatherLaden(Laden);
	TMap<TPair<TWeakObjectPtr<AAntPawn>, int32>, float> Next;
	for (AAntPawn* A : Laden)
	{
		const UAntMovementComponent* AM = A->GetAntMovement();
		const FVector P = AM->GetSurfacePosition();
		const FVector N = AM->GetSurfaceNormal();
		for (int32 i = 0; i < Swarms.Num() && A->IsCarrying(); ++i)
		{
			if (Swarms[i].State != ESwarmState::Present || Clock < Swarms[i].ArriveAt || DistToStretchFacing(Swarms[i], P, N) >= Tuning.PesterRadius) continue;
			const TPair<TWeakObjectPtr<AAntPawn>, int32> Key(A, i);
			const float* Was = Dwell.Find(Key);
			const float T = (Was ? *Was : 0.f) + Dt;
			const int32 Number = Lines && Lines->GetLines().IsValidIndex(Swarms[i].Line) ? Lines->GetLines()[Swarms[i].Line].Number : 0;
			if (IsGuarded(A))
			{
				if (!Was)
				{
					++GuardedPasses;
					UE_LOG(LogLeafline, Log, TEXT("Flies: %s passes the swarm on Trail %d untouched: its piece is guarded"), *Describe(A), Number);
				}
				Next.Add(Key, T);
				continue;
			}
			if (T <= Tuning.PesterSeconds)
			{
				Next.Add(Key, T);
				continue;
			}
			++PiecesDropped;
			if (A->IsRecruit()) ++RecruitPiecesDropped;
			UE_LOG(LogLeafline, Log, TEXT("Flies: %s drops its piece (%.1f) after %.1f s in swarm %d on Trail %d, at %s (cause Flies)"),
				*Describe(A), A->GetCarriedValue(), T, i, Number, *P.ToCompactString());
			A->BlowOff(0.f, 0.f, Swarms[i].Exposure, EBlowOffCause::Flies);
			if (Tuning.SatedSeconds > 0.f && Swarms[i].State == ESwarmState::Present)
			{
				// SatedSeconds (proposal, off): the swarm follows the piece down and is gone a while; it re-forms as after a scatter.
				Swarms[i].State = ESwarmState::Scattered;
				Swarms[i].Until = Clock + Tuning.SatedSeconds;
				++Swarms[i].ScatterSerial;
				UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d follows the piece down; it re-forms in %.0f s"), i, Tuning.SatedSeconds);
			}
		}
	}
	// Laden ants that came out the other side with their piece: how long they were inside (balance tests).
	for (const TPair<TPair<TWeakObjectPtr<AAntPawn>, int32>, float>& D : Dwell)
	{
		const AAntPawn* A = D.Key.Key.Get();
		if (!A || Next.Contains(D.Key) || !A->IsCarrying() || IsGuarded(A)) continue;
		++QuickPasses;
		UE_LOG(LogLeafline, Log, TEXT("Flies: %s passes through swarm %d with its piece in %.2f s"), *Describe(A), D.Key.Value, D.Value);
	}
	Dwell = MoveTemp(Next);
}

void AFlySystem::LatchScatter()
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const AAntPawn* Mine = PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	const UAntMovementComponent* M = Mine ? Mine->GetAntMovement() : nullptr;
	const bool bCan = Tuning.bFlies && IsPlayersAnt(Mine) && M && !Mine->IsVanishing() && M->GetState() != EAntState::Falling &&
		M->GetState() != EAntState::WalkingHome && !IsHiddenByWind();
	if (!bCan)
	{
		LastMine = nullptr;
		return;
	}
	const FVector P = M->GetSurfacePosition(), N = M->GetSurfaceNormal();
	const FVector From = LastMine.Get() == Mine ? LastMinePos : P;
	LastMine = Mine;
	LastMinePos = P;
	// The whole way it moved since the last frame, every 20 cm: a low frame rate does not step over a swarm's edge.
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(FVector::Dist(From, P) / 20.0), 1, 64);
	for (int32 i = 0; i < Swarms.Num(); ++i)
	{
		FSwarm& S = Swarms[i];
		if (S.State != ESwarmState::Present || S.bScatterLatched) continue;
		for (int32 k = 0; k <= Steps; ++k)
		{
			if (DistToStretchFacing(S, FMath::Lerp(From, P, double(k) / Steps), N) < Tuning.ScatterRadius)
			{
				S.bScatterLatched = true;
				S.ScatterBy = Mine;
				break;
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Visible (real time; reads the sim state, never changes it)

void AFlySystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	LatchScatter();
	UpdateRowTracking();
	UpdateHintSeen();
	UpdateVisual(DeltaTime);
}

void AFlySystem::UpdateHum(FSwarm& S, bool bShown)
{
	ULeaflineAudioLoop* Hum = S.Hum.Get();
	if (Hum && S.bHumCarry != Tuning.bHumCarries)
	{
		// The switch changed: restart with the other attenuation.
		Hum->Stop();
		HumRefs.Remove(Hum);
		S.Hum = nullptr;
		Hum = nullptr;
	}
	// Down on the bark (bClingInGust): faint and lower, so the lift-off is heard.
	const float Down = Tuning.bClingInGust ? S.VisDown : 0.f;
	float Vol = Tuning.HumVolume * S.VisAlpha * FMath::Lerp(1.f, Tuning.ClingHumShare, Down);
	const float Pitch = FMath::Lerp(1.f, Tuning.ClingHumPitch, Down);
	// The listener is the camera.
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const FVector Ear = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : S.VisCenter;
	S.HumDist = (float)FVector::Dist(Ear, S.VisCenter);
	const float MaxD = FMath::Max(Tuning.HumCarryMax, 1.f);
	if (Tuning.bHumCarries)
	{
		// O8: flat attenuation (the engine still places it left and right), the distance curve here: about -6 dB per
		// doubling past HumCarryRef, gone at HumCarryMax.
		const float G = FMath::Min(1.f, Tuning.HumCarryRef / FMath::Max(S.HumDist, 1.f)) * FMath::Clamp((MaxD - S.HumDist) / (0.3f * MaxD), 0.f, 1.f);
		Vol = FMath::Min(Tuning.HumCarryVolume * G, 4.f) * S.VisAlpha * FMath::Lerp(1.f, Tuning.ClingHumShare, Down);
	}
	S.HumVol = bShown ? Vol : 0.f;
	if (bShown && Vol > 0.005f)
	{
		if (!Hum)
		{
			if (ULeaflineAudioSubsystem* Audio = LeafSound::Get(this))
			{
				Hum = Tuning.bHumCarries ? Audio->StartLoopAt(FName(TEXT("flies_hum")), S.VisCenter, Vol, MaxD, 1.f)
					: Audio->StartLoopAt(FName(TEXT("flies_hum")), S.VisCenter, Vol, Tuning.HumInner, Tuning.HumFalloff);
				if (Hum)
				{
					S.Hum = Hum;
					S.bHumCarry = Tuning.bHumCarries;
					HumRefs.Add(Hum);
				}
			}
		}
		if (Hum)
		{
			Hum->SetVolume(Vol);
			Hum->SetPitch(Pitch);
			Hum->SetLocation(S.VisCenter);
		}
	}
	else if (Hum)
	{
		Hum->Stop();
		HumRefs.Remove(Hum);
		S.Hum = nullptr;
	}
}

void AFlySystem::UpdateVisual(float Dt)
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const bool bCam = PC && PC->PlayerCameraManager;
	const FVector CamPos = bCam ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	const bool bPhase = InSimPhase() && Tuning.bFlies;
	const bool bGustHidden = IsHiddenByWind();
	FVector Lee = Wind ? Wind->GetDirection().GetSafeNormal() : FVector::ForwardVector;

	TArray<AAntPawn*> Laden;
	if (bPhase) GatherLaden(Laden);
	// O8 (bShowPester): each pestered ant shows how far it is toward dropping its piece (the sim's own timers, read only).
	if (bPhase && Tuning.bShowPester && !bGustHidden)
	{
		TMap<AAntPawn*, float> Share;
		for (const TPair<TPair<TWeakObjectPtr<AAntPawn>, int32>, float>& E : Dwell)
		{
			AAntPawn* A = E.Key.Key.Get();
			if (!A || !A->IsCarrying() || E.Value <= 0.f) continue;
			float& V = Share.FindOrAdd(A);
			V = FMath::Max(V, E.Value / FMath::Max(Tuning.PesterSeconds, 0.1f));
		}
		for (const TPair<AAntPawn*, float>& E : Share) E.Key->SetFliesPester(E.Value, Tuning.PesterShake);
	}

	// Quads: per speck a body and two wings.
	TArray<FVector> V;
	TArray<FLinearColor> C;
	int32 Used = 0;
	// O8 (bSwarmReads): the values that make a swarm read at play distance.
	const bool bReads = Tuning.bSwarmReads;
	const float BallR = bReads ? Tuning.ReadBallRadius : Tuning.BallRadius;
	const float Hover = bReads ? Tuning.ReadHoverHeight : Tuning.HoverHeight;
	const float SizeK = bReads ? FMath::Max(Tuning.ReadBodyScale, 0.1f) : 1.f;
	const float MinPx = bReads ? Tuning.ReadMinBodyPixels : Tuning.MinBodyPixels;
	const float CircleK = bReads ? Tuning.ReadCircleSpeed : Tuning.CircleSpeed;
	const float GlintAmt = bReads ? Tuning.ReadWingGlint : Tuning.WingGlint;
	const int32 PerSwarm = FMath::Max(FMath::Max(Tuning.SpecksMax, Tuning.ReadSpecksMax), 1) * 3;
	const int32 Capacity = FMath::Max(Swarms.Num(), 1) * PerSwarm;
	V.SetNumZeroed(Capacity * 4);
	C.SetNumZeroed(Capacity * 4);
	// O8: the shadow discs (a centre and two rings of 16 per swarm), section 1.
	constexpr int32 ShadowRing = 16;
	constexpr int32 ShadowVerts = 1 + 2 * ShadowRing;
	const int32 ShadowCap = FMath::Max(Swarms.Num(), 1) * ShadowVerts;
	TArray<FVector> SV;
	TArray<FLinearColor> SC;
	SV.SetNumZeroed(ShadowCap);
	SC.Init(FLinearColor(0.f, 0.f, 0.f, 0.f), ShadowCap);
	int32 ShadowsUsed = 0;
	// Centimetres per pixel at 1 cm from the camera (times the distance: the size of a pixel there).
	float PixelAngle = 0.001f;
	if (bCam && GEngine && GEngine->GameViewport)
	{
		FVector2D Viewport(1920.0, 1080.0);
		GEngine->GameViewport->GetViewportSize(Viewport);
		PixelAngle = 2.f * FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle() * 0.5f)) / FMath::Max((float)Viewport.X, 1.f);
	}
	// A quad from A to B, HalfWidth across, facing the camera; never thinner than MinPx pixels (and then as much longer).
	auto AddQuad = [&](const FVector& InA, const FVector& InB, float HalfWidth, const FLinearColor& Col, float MinPx)
	{
		if (Used >= Capacity || !bCam) return;
		const FVector Mid = (InA + InB) * 0.5;
		const FVector ToCam = CamPos - Mid;
		if (ToCam.SizeSquared() < 10.0 * 10.0) return;
		const float Pix = (float)ToCam.Size() * PixelAngle;
		const float Grow = MinPx > 0.f ? FMath::Max(1.f, 0.5f * MinPx * Pix / FMath::Max(HalfWidth, 0.01f)) : 1.f;
		const FVector A = Mid + (InA - Mid) * Grow, B = Mid + (InB - Mid) * Grow;
		const FVector S0 = FVector::CrossProduct(B - A, ToCam).GetSafeNormal();
		if (S0.IsNearlyZero()) return;
		const FVector Sd = S0 * HalfWidth * Grow;
		const int32 I = Used * 4;
		V[I] = A - Sd;
		V[I + 1] = A + Sd;
		V[I + 2] = B - Sd;
		V[I + 3] = B + Sd;
		C[I] = C[I + 1] = C[I + 2] = C[I + 3] = Col;
		++Used;
	};

	for (int32 si = 0; si < Swarms.Num(); ++si)
	{
		FSwarm& S = Swarms[si];
		const bool bPlaced = S.State == ESwarmState::Present;
		if (S.VisSerial != S.Serial && bPlaced && S.bMoved && S.Specks.Num() > 0 && S.VisAlpha > 0.1f && S.VisScatter < 0.f)
		{
			// O2b: moved to a live line from a place in sight. The flight hugs the bark (each point projected onto it at the
			// hover height, with a lift of up to 1 m in the middle) and is checked clear of the wood: no step jumps (round a
			// trunk the projection would) and no segment marches into wood. Clear: the same specks fly over. Not: they fade
			// out where they are and in on the new stretch (overseer: never through the trunk).
			S.bMoved = false;
			const FVector A = S.VisCenter, B = S.Center + S.CenterN * Tuning.HoverHeight;
			const int32 Steps = 24;
			const double Straight = FVector::Dist(A, B);
			const double MaxStep = FMath::Max(3.0 * Straight / Steps, 60.0);
			S.VisPath.Reset();
			S.VisPathN.Reset();
			bool bClear = Tree != nullptr;
			FString Why = Tree ? TEXT("") : TEXT("no tree");
			double Longest = 0.0;
			for (int32 k = 0; k <= Steps && bClear; ++k)
			{
				const float Tk = float(k) / Steps;
				FVector Pk = FMath::Lerp(A, B, (double)Tk);
				FVector Nk = FMath::Lerp(S.VisN, S.CenterN, (double)Tk).GetSafeNormal();
				if (k > 0 && k < Steps && !Tree->GetField().Project(Pk, Nk, Tuning.HoverHeight + FMath::Min(100.f, 0.25f * (float)Straight) * FMath::Sin(PI * Tk)))
				{
					bClear = false;
					Why = FString::Printf(TEXT("point %d does not project onto the bark"), k);
					break;
				}
				if (k > 0)
				{
					const double Step = FVector::Dist(S.VisPath.Last(), Pk);
					double Hit = 1.0;
					Longest = FMath::Max(Longest, Step);
					if (Step > MaxStep)
					{
						bClear = false;
						Why = FString::Printf(TEXT("step %d jumps %.0f cm (most %.0f): round the wood"), k, Step, MaxStep);
					}
					else if (Tree->GetField().March(S.VisPath.Last(), Pk, 5.0, Hit))
					{
						bClear = false;
						Why = FString::Printf(TEXT("step %d runs into the wood"), k);
					}
				}
				S.VisPath.Add(Pk);
				S.VisPathN.Add(Nk);
			}
			if (bClear)
			{
				S.VisSerial = S.Serial;
				S.VisFlightT = 0.f;
				S.VisFlightLog = 0.f;
				S.VisFlightFrom = A;
				UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d flies over along the bark: %.1f m straight, %d steps, longest %.0f cm"), si, Straight / 100.0, Steps, Longest);
			}
			else
			{
				S.bVisFadeMove = true;
				UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d fades out and in on its new stretch (%.1f m away; no clear flight: %s)"), si, Straight / 100.0, *Why);
			}
		}
		else if (S.bVisFadeMove && S.VisAlpha < 0.02f)
		{
			S.bVisFadeMove = false; // faded out: next frame it starts afresh on the new stretch and fades in
		}
		else if (S.VisSerial != S.Serial && bPlaced && !S.bVisFadeMove)
		{
			S.bMoved = false;
			S.VisFlightT = 1.f;
			// A new place: a fresh ball of specks.
			S.VisSerial = S.Serial;
			S.VisScatterSerial = S.ScatterSerial;
			S.VisScatter = -1.f;
			S.VisAlpha = 0.f;
			S.VisN = S.CenterN;
			S.VisCenter = S.Center + S.CenterN * Tuning.HoverHeight * 0.3f;
			const int32 N = bReads ? VisRand.RandRange(FMath::Max(Tuning.ReadSpecksMin, 1), FMath::Max(Tuning.ReadSpecksMax, Tuning.ReadSpecksMin))
				: VisRand.RandRange(FMath::Max(Tuning.SpecksMin, 1), FMath::Max(Tuning.SpecksMax, Tuning.SpecksMin));
			S.Specks.SetNum(N);
			for (FSwarm::FSpeck& K : S.Specks)
			{
				K.Phase = FVector(VisRand.FRandRange(0.f, 2.f * PI), VisRand.FRandRange(0.f, 2.f * PI), VisRand.FRandRange(0.f, 2.f * PI));
				K.Freq = FVector(VisRand.FRandRange(0.35f, 0.75f), VisRand.FRandRange(0.45f, 0.9f), VisRand.FRandRange(0.6f, 1.3f)) * (VisRand.FRand() < 0.5f ? -1.f : 1.f);
				K.WingHz = VisRand.FRandRange(9.f, 14.f);
				K.Wing = VisRand.FRandRange(0.f, 2.f * PI);
				K.Pos = S.VisCenter + VisRand.VRand() * BallR * 0.5f;
				K.DartT = 0.f;
				K.Vel = FVector::ZeroVector;
			}
		}
		if (S.Specks.Num() == 0) continue;
		if (S.VisScatterSerial != S.ScatterSerial)
		{
			// Scattered: every speck darts outward and fades.
			S.VisScatterSerial = S.ScatterSerial;
			S.VisScatter = 0.f;
			for (FSwarm::FSpeck& K : S.Specks)
			{
				K.Out = (K.Pos - S.VisCenter).GetSafeNormal() * VisRand.FRandRange(250.f, 450.f) + S.VisN * VisRand.FRandRange(80.f, 200.f);
				if (K.Out.IsNearlyZero()) K.Out = VisRand.VRand() * 300.f;
			}
		}
		const FVector N = S.VisN;
		FVector T1 = FVector::CrossProduct(N, FMath::Abs(N.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
		const FVector T2 = FVector::CrossProduct(N, T1);
		const FVector LeeOnBark = (Lee - N * FVector::DotProduct(Lee, N)).GetSafeNormal();

		float Target = 0.f;
		FVector CenterTarget = S.Center + N * Hover;
		if (S.bVisFadeMove)
		{
			// Fading out where it was (the new stretch is elsewhere): hold the ball, alpha to 0.
			CenterTarget = S.VisCenter;
		}
		else if (S.VisScatter >= 0.f)
		{
			S.VisScatter += Dt;
			Target = 0.f;
		}
		else if (bPlaced && bPhase && !bGustHidden)
		{
			Target = 1.f;
		}
		else if (bPlaced && bPhase && bGustHidden && Tuning.bClingInGust)
		{
			// O2: a gust pins them to the bark of their stretch; they stay in sight (the specks go to their crawl spots below).
			Target = 1.f;
		}
		else if (bPlaced && bPhase && bGustHidden)
		{
			// A gust: the ball sinks toward the bark's lee and fades.
			CenterTarget = S.Center + N * (Tuning.MinSpeckHeight * 0.3f) + LeeOnBark * 60.f;
		}
		// Down on the bark (bClingInGust) or flying: eased, about a second down and a second up.
		const float DownTarget = Tuning.bClingInGust && bPlaced && bPhase && bGustHidden && S.VisScatter < 0.f ? 1.f : 0.f;
		S.VisDown = Ease(S.VisDown, DownTarget, DownTarget > S.VisDown ? 2.5f : 2.f, Dt);
		const bool bCling = Tuning.bClingInGust && S.VisDown > 0.001f && !S.bVisFadeMove;
		float Rate = Target > S.VisAlpha ? 3.f / FMath::Max(Tuning.FadeInSeconds, 0.05f) : 3.f / FMath::Max(Tuning.FadeOutSeconds, 0.05f);
		if (S.bVisFadeMove) Rate = 4.5f; // out in about a second, then in (FadeInSeconds): about 2 s in all
		S.VisAlpha = S.VisScatter >= 0.f ? Ease(S.VisAlpha, 0.f, 2.5f, Dt) : Ease(S.VisAlpha, Target, Rate, Dt);
		S.VisCenter = EaseV(S.VisCenter, CenterTarget, 2.5f, Dt);
		if (S.VisFlightT < 1.f && bPlaced && S.VisPath.Num() >= 2)
		{
			// The flight along the checked path (eased in and out).
			S.VisFlightT = FMath::Min(1.f, S.VisFlightT + Dt / FMath::Max(Tuning.FlightSeconds, 0.2f));
			const float Tf = S.VisFlightT * S.VisFlightT * (3.f - 2.f * S.VisFlightT);
			const float Fi = Tf * (S.VisPath.Num() - 1);
			const int32 I0 = FMath::Clamp(FMath::FloorToInt(Fi), 0, S.VisPath.Num() - 2);
			const float Fr = Fi - I0;
			S.VisCenter = FMath::Lerp(S.VisPath[I0], S.VisPath[I0 + 1], (double)Fr);
			S.VisN = FMath::Lerp(S.VisPathN[I0], S.VisPathN[I0 + 1], (double)Fr).GetSafeNormal();
			if (S.VisFlightT >= 1.f) S.VisN = S.CenterN;
			// Frame log for the tests: where the ball is and how far it is from the wood.
			S.VisFlightLog -= Dt;
			if ((S.VisFlightLog <= 0.f || S.VisFlightT >= 1.f) && Tree)
			{
				S.VisFlightLog = 0.25f;
				UE_LOG(LogLeafline, Log, TEXT("Flies: swarm %d in flight, %.0f%%, at %s, %.0f cm clear of the wood"), si, S.VisFlightT * 100.f,
					*S.VisCenter.ToCompactString(), Tree->GetField().Distance(S.VisCenter));
			}
		}

		// Drift toward a laden ant inside the swarm (the nearest one).
		float ChaseW = 0.f;
		FVector Chase = S.VisCenter;
		if (bPlaced && !bGustHidden && S.VisScatter < 0.f)
		{
			double Best = Tuning.PesterRadius + 60.0;
			for (AAntPawn* A : Laden)
			{
				const UAntMovementComponent* M = A->GetAntMovement();
				const double D = DistToStretchFacing(S, M->GetSurfacePosition(), M->GetSurfaceNormal());
				if (D < Best)
				{
					Best = D;
					Chase = M->GetShownPosition() + M->GetSurfaceNormal() * 18.0;
					ChaseW = Tuning.bShowPester ? 1.f : FMath::Clamp(Tuning.ChaseShare, 0.f, 1.f);
				}
			}
		}
		S.VisChaseW = Ease(S.VisChaseW, ChaseW, 3.f, Dt);
		if (ChaseW > 0.f) S.VisChase = Chase;
		const FVector Ball = FMath::Lerp(S.VisCenter, S.VisChase, (double)S.VisChaseW);
		// O8 (bShowPester): the flies close in tight round the piece.
		const float R = BallR * FMath::Lerp(1.f, Tuning.bShowPester ? Tuning.PesterBallShare : 0.45f, S.VisChaseW);

		if (S.VisAlpha < 0.004f)
		{
			UpdateHum(S, false);
			continue;
		}
		UpdateHum(S, true);
		const FTreeField* Field = Tree ? &Tree->GetField() : nullptr;
		const float ShadowA = bReads && S.VisScatter < 0.f && !S.bVisFadeMove ? Tuning.ReadShadowAlpha * S.VisAlpha * (1.f - S.VisDown) : 0.f;
		if (ShadowA > 0.004f && Tuning.ReadShadowRadius > 1.f)
		{
			// The ball's shadow straight under it on the bark, each vertex projected onto the bark (again only when the ball
			// has moved), so it lies on a trunk or wraps a branch instead of floating.
			const FVector Pc = Ball - N * FVector::DotProduct(Ball - S.Center, N);
			if (S.ShadowPts.Num() != ShadowVerts || FVector::DistSquared(Pc, S.ShadowAt) > 8.0 * 8.0)
			{
				S.ShadowAt = Pc;
				S.ShadowPts.SetNum(ShadowVerts);
				for (int32 v = 0; v < ShadowVerts; ++v)
				{
					const int32 Ring = v == 0 ? 0 : (v <= ShadowRing ? 1 : 2);
					const float Ang = 2.f * PI * ((v - 1) % ShadowRing) / ShadowRing + (Ring == 2 ? PI / ShadowRing : 0.f);
					const float Rr = Tuning.ReadShadowRadius * (Ring == 0 ? 0.f : (Ring == 1 ? 0.5f : 1.f));
					FVector P = Pc + (T1 * FMath::Cos(Ang) + T2 * FMath::Sin(Ang)) * Rr + N * 20.0;
					FVector Nn = N;
					if (!(Field && Field->Project(P, Nn, 1.0))) P = Pc + (T1 * FMath::Cos(Ang) + T2 * FMath::Sin(Ang)) * Rr + N * 1.0;
					S.ShadowPts[v] = P;
				}
			}
			const int32 B0 = ShadowsUsed * ShadowVerts;
			for (int32 v = 0; v < ShadowVerts; ++v)
			{
				SV[B0 + v] = S.ShadowPts[v];
				SC[B0 + v] = FLinearColor(0.f, 0.f, 0.f, v == 0 ? ShadowA : (v <= ShadowRing ? ShadowA * 0.75f : 0.f));
			}
			++ShadowsUsed;
		}
		for (FSwarm::FSpeck& K : S.Specks)
		{
			if (bCling && K.SpotSerial != S.Serial)
			{
				// Its crawl spot for this placement: somewhere over the middle of the stretch, either side of the trail, on the bark.
				K.SpotSerial = S.Serial;
				const float Spread = FMath::Clamp(Tuning.ClingSpread, 0.f, 1.f);
				K.Along = VisRand.FRandRange(0.5f - 0.5f * Spread, 0.5f + 0.5f * Spread);
				K.Across = VisRand.FRandRange(-1.f, 1.f) * Tuning.ClingWidth;
				K.Spot = S.Center;
				K.SpotN = S.CenterN;
				if (S.Pts.Num() >= 2 && S.Normals.Num() == S.Pts.Num())
				{
					const int32 Ki = FMath::Clamp(FMath::RoundToInt(K.Along * (S.Pts.Num() - 1)), 0, S.Pts.Num() - 1);
					const FVector Tan = (S.Pts[FMath::Min(Ki + 1, S.Pts.Num() - 1)] - S.Pts[FMath::Max(Ki - 1, 0)]).GetSafeNormal();
					const FVector Nk = S.Normals[Ki].GetSafeNormal();
					const FVector SideK = FVector::CrossProduct(Nk, Tan).GetSafeNormal();
					FVector P = S.Pts[Ki] + SideK * K.Across + Nk * 10.0;
					FVector Nn = Nk;
					if (Field && Field->Project(P, Nn, 2.f))
					{
						K.Spot = P;
						K.SpotN = Nn.GetSafeNormal();
					}
					else
					{
						K.Spot = S.Pts[Ki];
						K.SpotN = Nk;
					}
				}
			}
			FVector Want;
			if (S.VisScatter >= 0.f)
			{
				Want = K.Pos + K.Out * Dt;
				K.Out *= FMath::Pow(0.4f, Dt);
			}
			else
			{
				const float Tm = (float)Now * CircleK;
				const FVector Off = T1 * FMath::Sin(Tm * K.Freq.X + K.Phase.X) + T2 * FMath::Sin(Tm * K.Freq.Y + K.Phase.Y)
					+ N * (0.45f * FMath::Sin(Tm * K.Freq.Z + K.Phase.Z));
				Want = Ball + Off * R;
				// Never below MinSpeckHeight over the bark plane at the stretch (the sinking ball goes lower).
				const double H = FVector::DotProduct(Want - S.Center, N);
				const double Floor = bGustHidden && !Tuning.bClingInGust ? 3.0 : Tuning.MinSpeckHeight;
				if (H < Floor) Want += N * (Floor - H);
				if (bReads && Tuning.ReadDartDistance > 0.f && Tuning.ReadDartSeconds > 0.01f)
				{
					// O8: now and then a fly darts out of the ball and back (not while down or chasing a laden ant).
					if (K.DartT <= 0.f && !bCling && S.VisChaseW < 0.2f && VisRand.FRand() < Tuning.ReadDartRate * Dt)
					{
						K.DartT = Tuning.ReadDartSeconds;
						K.DartDir = ((Want - Ball).GetSafeNormal() + VisRand.VRand() * 0.6f + N * 0.3f).GetSafeNormal();
					}
					if (K.DartT > 0.f)
					{
						K.DartT = FMath::Max(0.f, K.DartT - Dt);
						const float Ph = 1.f - K.DartT / Tuning.ReadDartSeconds;
						Want += K.DartDir * Tuning.ReadDartDistance * FMath::Sin(PI * Ph);
						const double Hd = FVector::DotProduct(Want - S.Center, N);
						if (Hd < Floor) Want += N * (Floor - Hd);
					}
				}
				if (bCling)
				{
					// Down: crawling slowly round its spot, just over the bark.
					const FVector SN = K.SpotN;
					const FVector S1 = FVector::CrossProduct(SN, FMath::Abs(SN.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
					const FVector S2 = FVector::CrossProduct(SN, S1);
					const float Tc = (float)Now * Tuning.ClingSpeed * 0.35f;
					const FVector Crawl = K.Spot + SN * Tuning.ClingHeight
						+ (S1 * FMath::Sin(Tc * K.Freq.X + K.Phase.X) + S2 * FMath::Sin(Tc * K.Freq.Y + K.Phase.Y)) * Tuning.ClingWander;
					Want = FMath::Lerp(Want, Crawl, (double)S.VisDown);
				}
			}
			const FVector Prev = K.Pos;
			K.Pos = S.VisScatter >= 0.f ? Want : EaseV(K.Pos, Want, bCling ? 3.f : (K.DartT > 0.f ? 14.f : 5.f), Dt);
			K.Vel = Dt > 1e-4f ? (K.Pos - Prev) / Dt : K.Vel;
			K.Wing += Dt * K.WingHz * 2.f * PI;
			if (!bCam) continue;
			const FVector View = (K.Pos - CamPos).GetSafeNormal();
			FVector Axis = K.Vel - View * FVector::DotProduct(K.Vel, View);
			if (Axis.SizeSquared() < 1.0) Axis = FVector::CrossProduct(View, N);
			Axis = Axis.GetSafeNormal();
			const FVector Side = FVector::CrossProduct(View, Axis).GetSafeNormal();
			const float A = S.VisAlpha;
			// Body: a short dark ellipse along its flight.
			FLinearColor BodyC = Tuning.BodyColor;
			BodyC.A *= A;
			// The same growth for body and wings, so a far swarm keeps its shape.
			const float Pix = (float)FVector::Dist(CamPos, K.Pos) * PixelAngle;
			const float Grow = SizeK * FMath::Max(1.f, 0.5f * MinPx * Pix / FMath::Max(Tuning.BodyWidth * SizeK * 0.5f, 0.01f));
			AddQuad(K.Pos - Axis * Tuning.BodyLength * 0.5f * Grow, K.Pos + Axis * Tuning.BodyLength * 0.5f * Grow, Tuning.BodyWidth * 0.5f * Grow, BodyC, 0.f);
			// Wings: two pale quads out to the sides, a little behind the middle; they beat (length) and glint (alpha).
			// Down (VisDown 1): folded back along the body, no beat, the glint only now and then (a twitch).
			const float Dn = bCling ? S.VisDown : 0.f;
			const float Beat = FMath::Lerp(FMath::Abs(FMath::Cos(K.Wing)), 0.75f, Dn);
			const float Len = Tuning.WingLength * (0.55f + 0.45f * Beat) * Grow;
			FLinearColor WingC = Tuning.WingColor;
			const float Glint = GlintAmt * FMath::Pow(FMath::Max(0.f, FMath::Sin(Dn > 0.5f ? K.Wing * 0.05f : K.Wing)), Dn > 0.5f ? 40.f : 6.f);
			if (bReads && GlintAmt > 0.f)
			{
				// O8: the glint is a flash of light, not only a denser grey.
				const float Gk = FMath::Clamp(Glint / GlintAmt, 0.f, 1.f);
				WingC.R = FMath::Lerp(WingC.R, Tuning.ReadGlintColor.R, Gk);
				WingC.G = FMath::Lerp(WingC.G, Tuning.ReadGlintColor.G, Gk);
				WingC.B = FMath::Lerp(WingC.B, Tuning.ReadGlintColor.B, Gk);
			}
			WingC.A = FMath::Clamp(WingC.A + Glint, 0.f, 1.f) * A;
			for (const float Sgn : { -1.f, 1.f })
			{
				const FVector Root = K.Pos + (Side * Sgn * Tuning.BodyWidth * 0.35f - Axis * Tuning.BodyLength * 0.12f) * Grow;
				const FVector Dir = FMath::Lerp((Side * Sgn - Axis * 0.35f).GetSafeNormal(), (Side * Sgn * 0.3f - Axis).GetSafeNormal(), (double)Dn).GetSafeNormal();
				AddQuad(Root, Root + Dir * Len, Tuning.WingWidth * 0.5f * Grow, WingC, 0.f);
			}
		}
	}

	// O8: the shadow section (rebuilt only when its size changes; parked at alpha 0 when unused).
	{
		const FVector ParkS = Swarms.Num() > 0 ? Swarms[0].Center : GetActorLocation();
		for (int32 i = ShadowsUsed * ShadowVerts; i < ShadowCap; ++i) SV[i] = ParkS;
		if (ShadowsUsed == 0 && (BuiltShadowVerts == 0 || bShadowParked))
		{
			// Nothing to draw and already parked.
		}
		else if (BuiltShadowVerts != ShadowCap || !Mesh->GetProcMeshSection(1))
		{
			TArray<int32> Tri;
			TArray<FVector> Nrm;
			Nrm.Init(FVector::UpVector, ShadowCap);
			for (int32 d = 0; d < ShadowCap / ShadowVerts; ++d)
			{
				const int32 B = d * ShadowVerts;
				for (int32 j = 0; j < ShadowRing; ++j)
				{
					const int32 J1 = (j + 1) % ShadowRing;
					const int32 A1 = B + 1 + j, A2 = B + 1 + J1, O1 = B + 1 + ShadowRing + j, O2 = B + 1 + ShadowRing + J1;
					Tri.Append({ B, A2, A1 });
					Tri.Append({ A1, A2, O1, A2, O2, O1 });
				}
			}
			Mesh->CreateMeshSection_LinearColor(1, SV, Tri, Nrm, {}, {}, {}, {}, SC, {}, false, false);
			if (ShadowMaterial) Mesh->SetMaterial(1, ShadowMaterial);
			BuiltShadowVerts = ShadowCap;
		}
		else
		{
			Mesh->UpdateMeshSection_LinearColor(1, SV, {}, {}, {}, {}, {}, SC, {}, false);
		}
		bShadowParked = ShadowsUsed == 0;
		LastShadows = ShadowsUsed;
	}

	const bool bWasEmpty = LastUsedQuads == 0;
	LastUsedQuads = Used;
	LastCamPos = CamPos;
	// Unused quads collapse onto one point; the section is rebuilt only when its size changes.
	const FVector Park = Swarms.Num() > 0 ? Swarms[0].Center : GetActorLocation();
	for (int32 i = Used * 4; i < Capacity * 4; ++i)
	{
		V[i] = Park;
		C[i] = FLinearColor::Transparent;
	}
	if (Used == 0 && (BuiltQuads == 0 || bWasEmpty))
	{
		// Nothing to draw, and the section was already parked last frame (or never built): no upload.
	}
	else if (BuiltQuads != Capacity || !Mesh->GetProcMeshSection(0))
	{
		TArray<int32> Tri;
		TArray<FVector> Nrm;
		TArray<FVector2D> UV;
		Tri.Reserve(Capacity * 6);
		Nrm.Init(FVector::UpVector, Capacity * 4);
		UV.Reserve(Capacity * 4);
		for (int32 q = 0; q < Capacity; ++q)
		{
			const int32 B = q * 4;
			Tri.Append({ B, B + 2, B + 1, B + 1, B + 2, B + 3 });
			UV.Append({ FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) });
		}
		Mesh->CreateMeshSection_LinearColor(0, V, Tri, Nrm, UV, {}, {}, {}, C, {}, false, false);
		if (SoftMaterial) Mesh->SetMaterial(0, SoftMaterial);
		BuiltQuads = Capacity;
	}
	else
	{
		Mesh->UpdateMeshSection_LinearColor(0, V, {}, {}, {}, {}, {}, C, {}, false);
	}

	// The wind map's hatched patch over each swarm's stretch, while the map shows (held Tab or Leaf.WindMap: both go
	// through the overlay, which is found here, never spawned).
	bool bMap = false;
	if (World && bPhase)
	{
		for (TActorIterator<AExposureOverlay> It(const_cast<UWorld*>(World)); It; ++It)
		{
			bMap = It->IsShown();
			break;
		}
	}
	BuildHatch(bMap && (!bGustHidden || Tuning.bClingInGust));
}

void AFlySystem::BuildHatch(bool bShown)
{
	uint32 Key = bShown ? 1u : 0u;
	for (const FSwarm& S : Swarms)
	{
		if (bShown && S.State == ESwarmState::Present) Key = HashCombineFast(Key, uint32(S.Serial * 31 + 7));
	}
	if (Key == HatchKey && bShown == bHatchShown) return;
	HatchKey = Key;
	bHatchShown = bShown;
	Mesh->ClearMeshSection(1);
	if (!bShown || !Tree) return;
	const FTreeField& Field = Tree->GetField();
	TArray<FVector> V;
	TArray<FLinearColor> C;
	TArray<int32> Tri;
	TArray<FVector> Nrm;
	TArray<FVector2D> UV;
	const int32 Across = 4;
	const float Half = Tuning.PesterRadius;
	const float Stripe = FMath::Max(Tuning.HatchStripe, 4.f);
	for (const FSwarm& S : Swarms)
	{
		if (S.State != ESwarmState::Present || S.Pts.Num() < 2) continue;
		// Rows across the route every half stripe; each row is skewed by half a stripe (diagonal hatching).
		TArray<FVector> Rows;
		TArray<FVector> RowN;
		TArray<FVector> RowSide;
		double Acc = 0.0;
		for (int32 k = 0; k < S.Pts.Num(); ++k)
		{
			if (k > 0) Acc += FVector::Dist(S.Pts[k - 1], S.Pts[k]);
			if (k == 0 || Acc >= Stripe * 0.5 || k == S.Pts.Num() - 1)
			{
				const FVector Tan = (S.Pts[FMath::Min(k + 1, S.Pts.Num() - 1)] - S.Pts[FMath::Max(k - 1, 0)]).GetSafeNormal();
				const FVector Nk = S.Normals[k].GetSafeNormal();
				Rows.Add(S.Pts[k]);
				RowN.Add(Nk);
				RowSide.Add(FVector::CrossProduct(Nk, Tan).GetSafeNormal());
				Acc = 0.0;
			}
		}
		for (int32 r = 0; r + 1 < Rows.Num(); ++r)
		{
			const FLinearColor Col = (r % 2 == 0) ? Tuning.HatchDark : Tuning.HatchLight;
			const int32 Base = V.Num();
			for (int32 e = 0; e < 2; ++e)
			{
				const int32 Row = r + e;
				for (int32 a = 0; a <= Across; ++a)
				{
					const float U = -1.f + 2.f * a / Across;
					const FVector Skew = (Rows[FMath::Min(Row + 1, Rows.Num() - 1)] - Rows[FMath::Max(Row - 1, 0)]).GetSafeNormal() * (U * Stripe * 0.5f);
					FVector P = Rows[Row] + RowSide[Row] * (U * Half) + Skew + RowN[Row] * 10.0;
					FVector Nn = RowN[Row];
					if (!Field.Project(P, Nn, 2.f)) P = Rows[Row] + RowSide[Row] * (U * Half) + RowN[Row] * 2.0;
					V.Add(P);
					C.Add(Col);
					Nrm.Add(Nn);
					UV.Add(FVector2D(0, 0));
				}
			}
			for (int32 a = 0; a < Across; ++a)
			{
				const int32 I0 = Base + a, I1 = Base + a + 1, J0 = Base + Across + 1 + a, J1 = J0 + 1;
				Tri.Append({ I0, J0, I1, I1, J0, J1 });
				Tri.Append({ I0, I1, J0, I1, J1, J0 }); // both faces
			}
		}
	}
	if (V.Num() == 0) return;
	Mesh->CreateMeshSection_LinearColor(1, V, Tri, Nrm, UV, {}, {}, {}, C, {}, false, false);
	if (SoftMaterial) Mesh->SetMaterial(1, SoftMaterial);
}

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Colony/ColonyTypes.h"
#include "Tree/TreeTypes.h"
#include "DayDirector.generated.h"

class ATreeActor;
class ATrailNetwork;
class ANestActor;
class AAntPawn;
class APlayerController;
class ADirectionalLight;
class AWindSystem;
class ALineSystem;
enum class EBlowOffCause : uint8;

/**
 * The look of the day: sun warmth through the shifts, sky haze, height fog and light shafts. Applied to the level's
 * sun, sky light, sky atmosphere and height fog when the game starts and whenever Leaf.Tune look changes a value.
 */
USTRUCT(BlueprintType)
struct FLookTuning
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") float SunIntensity = 8.f;
	/** Colour temperature (K) at the first, middle and last shift; lower is warmer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") float SunTemperatureMorning = 4600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") float SunTemperatureNoon = 5600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") float SunTemperatureEvening = 3800.f;
	/** Apparent size of the sun (degrees): larger gives softer shadow edges. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") float SunSourceAngle = 1.f;
	/** Screen-space rays around the sun when it is in view (cheap, works without ray tracing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") float ShaftBloomScale = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") float ShaftBloomThreshold = 4.f;
	/** How strongly the sun lights the volumetric fog (light shafts through the leaves). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") float SunVolumetricScattering = 3.f;
	/** L1 shots: the sun's place in the day, 0 morning, 0.5 noon, 1 evening, held whatever the shift; below 0 (the
	 *  default) the sun follows the shifts as in play. For repeatable before/after shots only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") float SunTimeOverride = -1.f;
	/** L1: the grove's distant trunks and crowns cast shadows like the colony's tree (off: they cast none, as before). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") bool bGroveShadows = false;
	/** L1 leaf material 2 (docs/briefs/leaf-material-2.md): the leaves, grove crowns and carried pieces use M_Leaf2 (a darker,
	 *  creased upper face, tone varied per leaf, darker toward the stalk), loaded by path; without the asset, M_Leaf stays. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun") bool bLeafMaterial2 = false;

	/** 3 since the look pass (13 Nov, was 1), with the cool tint below: shadowed bark gets a visible cool fill. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float SkyLightIntensity = 3.f;
	/** Tint of the sky light: the fill in shadowed bark. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor SkyLightColor = FLinearColor(0.75f, 0.85f, 1.15f, 1.f);
	/** Aerial perspective distance scale: above 1 hazes distant things sooner (the world is at ant scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float AerialPerspectiveScale = 4.f;
	/** Haze in the sky (Mie scattering) and how tightly it glows around the sun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float MieScatteringScale = 0.003996f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") float MieAnisotropy = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FogDensity = 0.06f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FogHeightFalloff = 0.25f;
	/** Height of the fog's base (cm); below -100000 leaves the level's value. With the falloff, the fog thins upward:
	 *  the ground far below hazes over while the canopy keeps enough for light shafts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FogBaseHeight = 0.f;
	/** Distance (cm) from the camera before the height fog starts. 1500 since the floor pass (14 Nov, was 0): ground near
	 *  the camera (the nest view) stays clear while the floor seen from the tree sits behind haze. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FogStartDistance = 1500.f;
	/** Sun-coloured glow in the fog looking toward the sun; black turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") FLinearColor FogSunGlowColor = FLinearColor(0.6f, 0.42f, 0.22f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FogSunGlowExponent = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") bool bVolumetricFog = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float VolumetricFogExtinction = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float VolumetricFogDistance = 9000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float VolumetricFogScattering = 0.7f;
	/** The volumetric fog's own start distance and fade-in (cm); the height fog's start distance does not apply to it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float VolumetricFogStartDistance = 1500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float VolumetricFogNearFadeIn = 600.f;
	/** Scales the sky atmosphere's colour in the height fog (the level leaves the fog's own colour black, so the sky
	 *  gives it): above 1 in blue cools the haze over the distant floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") FLinearColor FogSkyTint = FLinearColor(1.f, 1.f, 1.f, 1.f);
	/** A second, lower fog layer: ground haze. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float GroundHazeDensity = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float GroundHazeFalloff = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float GroundHazeHeightOffset = 0.f;
};

/**
 * Runs a day: grows the tree, sends workers out one shift at a time, brings them home, shows the recap and starts
 * the next day. Owns the worker roster.
 */
UCLASS()
class ANTTREEGAME_API ADayDirector : public AActor
{
	GENERATED_BODY()

public:
	ADayDirector();

	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
	FDayTuning Tuning;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
	FLookTuning Look;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut")
	FCleanCutTuning CleanCut;

	/** Push Look to the level's sun, sky light, atmosphere and fog. */
	void ApplyLook();

	/** The day's tree, e.g. "a spreading giant". */
	const FString& GetTreeName() const { return TreeName; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
	TSubclassOf<AAntPawn> WorkerClass;

	void Init(ATreeActor* InTree, ATrailNetwork* InTrails, ANestActor* InNest, AWindSystem* InWind, ALineSystem* InLines);
	void SetPlayer(APlayerController* InPlayer) { Player = InPlayer; }

	/** Grows the day's tree (seed from the day number unless overridden) and sends out the first worker. */
	void StartDay(int32 InDay, int32 SeedOverride = -1);

	/** The controlled ant goes home on its own; control shifts to the next worker. */
	void SendHome(AAntPawn* Ant);
	/** Wind knocked a worker off; if it was the controlled one, control moves on after a moment. The cause Flies: it only
	 *  lost its piece and walks on home (the line laid at its send-home counts that piece lost). */
	void OnBlownOff(AAntPawn* Ant, EBlowOffCause Cause);
	/** An ant reached the nest: deposit what it carries. */
	void OnAntReachedNest(AAntPawn* Ant);
	/** A piece reached the nest (scout or recruit): today's stats, the colony's haul, milestones. */
	void CreditHaul(float Mass, bool bByRecruit);
	/** A leaf was bitten (scout or recruit): today's cut heights and clean cuts. */
	void NoteCut(int32 Leaf, bool bClean, bool bByRecruit);
	/** W1: a scout cut a prize piece (bHome false), or one reached the nest (true): today's "Prize pieces home: N of M". */
	void NotePrize(bool bHome);
	bool ShouldTeachCleanCut() const { return CleanCut.bCleanCut && ScoutCutsForHint < 2; }
	/** Switch the camera between ants that are out or returning (FDayTuning::bShiftToReturning: while the bird hunts an
	 *  unattended scout, straight to that one; bShiftWalksOn off: a returning one is taken over at once). */
	void CycleWorker();
	/** The scout the bird is diving at while nobody controls it, or while the camera only follows it walking home (the shift
	 *  prompt), or INDEX_NONE. Needs bShiftToReturning. */
	int32 GetBirdPromptWorker() const;
	/** The laden scout walking home on its own that flies wait for on its way, within FFliesTuning::PromptSeconds (the
	 *  same shift prompt), or INDEX_NONE. The bird's prompt wins: none while GetBirdPromptWorker has one. Needs
	 *  bShiftToReturning. */
	int32 GetFliesPromptWorker() const;
	/** The ant was taken over on its way home and carries nothing: Q sends it on home empty (bShiftToReturning). */
	bool CanSendOnEmpty(const AAntPawn* Ant) const;
	/** A scout put its piece down (the bird's bait): a line its piece was on the way home for counts that piece as lost. */
	void OnScoutDroppedPiece(AAntPawn* Ant);
	/** bShiftWalksOn: the ant under control is a scout walking home by itself (shifted to, followed, or just sent home),
	 *  or holding still on its way home while the grip is held. */
	bool IsWatchingReturning(const AAntPawn* Ant) const;
	/** The controller's input each frame of play: on a watched scout walking home, a fresh movement input, a drop or a cut
	 *  takes it over; a grip press holds it where it stands (AAntPawn::PauseReturnForGrip). */
	void UpdateWatchedInput(AAntPawn* Ant, const FVector2D& Move, bool bGripPressed, bool bDropPressed, bool bCutPressed);
	/** Sim time (ALineSystem) the worker reached the nest today, or -1 (tests). */
	double GetWorkerHomeSim(int32 Index) const { return Roster.IsValidIndex(Index) ? Roster[Index].HomeAtSim : -1.0; }
	/** Leave the recap screen for the next day. */
	void ConfirmRecap() { MenuConfirm(); }

	/** Show the title over the first worker; play starts on confirm. */
	void ShowTitle();
	/** Menu input for the title, recap, end card and nest screens. */
	void MenuConfirm();
	void MenuNavigate(int32 Direction);
	void MenuBack();
	bool IsMenuPhase() const { return Phase == EDayPhase::Title || Phase == EDayPhase::Recap || Phase == EDayPhase::EndCard || Phase == EDayPhase::Nest || Phase == EDayPhase::Move; }
	/** Selected row on the nest screen: 0..4 upgrades, 5 = start the next day. */
	int32 GetNestSelection() const { return NestSelection; }
	/** Whether an upgrade's row is on the nest screen (Brood is hidden while recruits are off). */
	bool IsNestRowVisible(int32 Upgrade) const;
	// One tree per stage (FDayTuning::bOneTree, Leaf.OneTree): the tree is kept from day to day and the colony moves to a
	// new tree at the second and third milestones.
	bool IsOneTree() const { return Tuning.bOneTree; }
	/** Takes effect from the next day (the day's mode is latched at dawn, so a day is always saved the way it started). */
	void SetOneTree(bool bOn);
	/** The colony's tree, 0 for the first (one tree on; 0 with it off). */
	int32 GetStage() const { return Stage; }
	/** 1 on a tree's first day (always 1 with one tree off: a new tree every day). */
	int32 GetDayOnTree() const { return FMath::Max(1, Day - StageStartDay + 1); }
	/** Today's tree is new: the colony moved to it this morning (one tree on, not the first tree). */
	bool HasMovedToday() const { return bMovedToday; }
	/** "The colony moves to a tall spire" (the move card). */
	FString GetMoveCardText() const;
	/** Where today's leaves start (cm): with one tree on, the lowest leaf that could be cut when the tree was grown; else the
	 *  lowest leafy branch. */
	float GetLowestLeafyHeight() const;
	/** The next day starts on a new tree (set at day end, when the second or third milestone was reached). */
	bool IsMoveDue() const;
	/** Debug (Leaf.Move): restart today on the next tree. */
	void DebugMoveNow();
	/** Debug: the next StartDay grows the tree again from the save (the launch path: seed, saved bites, one mesh build). */
	void DebugForceRegrow() { GrownTreeSeed = -1; }
	const FStageTuning& GetStageTuning(int32 InStage) const;

	/** Recruits on: FDayTuning::bRecruits (Leaf.Recruits). */
	bool AreRecruitsOn() const { return Tuning.bRecruits; }
	/** Short routes for today: Tuning.bShortLines as it was when the day started (a change takes effect the next day). */
	bool AreShortLinesOn() const { return bShortLinesToday; }
	void SetRecruitsOn(bool bOn);

	// Harvest: every scout is home or on its way and recruits still have trips; the rest of the day plays fast.
	bool IsHarvest() const { return Phase == EDayPhase::Harvest; }
	bool IsSkippingHarvest() const { return bSkippingHarvest; }
	/** The harvest began with no recruit trips left: only scouts walking home (FDayTuning::bFastForwardHome). */
	bool IsHomeOnlyHarvest() const { return bHarvestHomeOnly; }
	/** Finish the harvest at skip speed (same simulation, more steps per frame). */
	void SkipHarvest();
	/** Harvest camera: 0 = at the nest looking up the trunk, k = the patch end of the k-th live line. Tab steps. */
	void CycleHarvestView();
	int32 GetHarvestView() const { return HarvestView; }
	/** O6 (FDayTuning::bHarvestCycleAnts): what the harvest camera shows, for the HUD's line ("Worker 2 walking home. Move
	 *  to take over", "A recruit on the blue-green trail", "The pink trail"; empty at the nest; OutLineNumber: the line the
	 *  label names, for its swatch, else 0), and whether the cycle key has anything else to show and whether that next view
	 *  is an ant. */
	FString GetHarvestViewLabel(int32* OutLineNumber = nullptr) const;
	bool HasOtherHarvestViews(bool* bOutNextIsAnt = nullptr) const;
	/** O4: the cycle key would switch ants now (CycleWorker would shift to another scout, or to the one a prompt names). */
	bool CanCycleWorker() const;
	/** Debug (Leaf.Harvest): end every shift now and go straight to the harvest. */
	void ForceHarvest();
	/** Debug: the scout under control if it is out, else the next one called out at once (no pause). */
	AAntPawn* DebugTakeNextScout();
	/** The mouse moved onto a nest row (0..upgrade count, the last is "next day"). */
	void SetNestSelection(int32 Index);

	bool IsNearNest(const FVector& P) const;

	EDayPhase GetPhase() const { return Phase; }
	const FDayStats& GetStats() const { return Stats; }
	int32 GetDay() const { return Day; }
	int32 GetSeed() const { return Seed; }
	int32 NumWorkers() const { return Roster.Num(); }
	/** Workers sent out so far today (1 during the first shift). */
	int32 GetShiftsStarted() const { return ShiftsStarted; }
	EWorkerState GetWorkerState(int32 Index) const { return Roster.IsValidIndex(Index) ? Roster[Index].State : EWorkerState::Waiting; }
	/** The scout's ant (null when it has none: waiting, or home and gone). */
	AAntPawn* GetWorkerPawn(int32 Index) const { return Roster.IsValidIndex(Index) ? Roster[Index].Pawn.Get() : nullptr; }
	int32 GetCurrentWorker() const { return Current; }
	int32 NumWaiting() const;
	ATreeActor* GetTree() const { return Tree; }
	ATrailNetwork* GetTrails() const { return Trails; }
	ANestActor* GetNest() const { return Nest; }
	AWindSystem* GetWind() const { return Wind; }
	ALineSystem* GetLineSystem() const { return Lines; }

	static ADayDirector* Get(const UObject* WorldContext);

private:
	/** Tuning.bShortLines latched at StartDay (AreShortLinesOn). */
	bool bShortLinesToday = false;
	struct FWorker
	{
		TWeakObjectPtr<AAntPawn> Pawn;
		EWorkerState State = EWorkerState::Waiting;
		// Blown off and walking home over the ground: where it last made headway, and when (world seconds).
		FVector ProgressPos = FVector::ZeroVector;
		double ProgressTime = -1.0;
		/** Taken over on its way home this trip (bShiftToReturning): Q may send it on without a piece. */
		bool bTakenOver = false;
		/** Sim time it reached the nest (or was counted home), -1 until then. */
		double HomeAtSim = -1.0;
	};
	/** Control worker Index (the cycle key); with bShiftWalksOn off, bShiftToReturning takes a returning one over at once.
	 *  bFromPrompt: the bird's prompt, with a quick camera glide. */
	void ShiftTo(int32 Index, bool bFromPrompt, bool bForFlies = false);
	/** The player acted on a watched scout walking home (UpdateWatchedInput): it is theirs until Q. */
	void TakeOverWatched(int32 Index, const TCHAR* Why);
	/** The watched scout and whether the movement input has been let go since watching began (a fresh press takes over). */
	TWeakObjectPtr<AAntPawn> WatchedAnt;
	bool bWatchMoveIdle = false;
	/** Stop a returning scout's walk home where it stands and make it Out again (bShiftToReturning). */
	void TakeOver(int32 Index);
	/** The worker the shift prompt was last logged for (INDEX_NONE: none showing). */
	int32 BirdPromptLogged = INDEX_NONE;
	/** The worker the flies' shift prompt was last logged for (INDEX_NONE: none showing). */
	int32 FliesPromptLogged = INDEX_NONE;
	/** A blown-off scout that stalls on its walk home (against a root) is counted home, so the day can end. */
	void RescueStalledScouts();

	AAntPawn* SpawnWorker(int32 Index);
	/** Control the next waiting worker, or else follow a returning one. */
	void PossessNext();
	int32 FindWorker(const AAntPawn* Ant) const;
	void CheckAllHome();
	/** Day-end and harvest transitions, evaluated every frame during shifts and the harvest. */
	void UpdateDayFlow();
	/** W1 (FCleanCutTuning::bHandCarry): a prize piece the player carries starts its line once the scout has come
	 *  HandLineStartCm of route toward the nest. */
	void UpdateHandCarryLines(float DeltaTime);
	float HandCarryTimer = 0.f;
	void EnterHarvest();
	void EndDay();
	/** Where the harvest camera should be for the current view. */
	void UpdateHarvestCamera(float Dt);
	void UpdateSun(float Dt, bool bSnap);
public:
	/** N2c: toward the sun at the day's time T (0 morning, 0.5 noon, 1 evening), as UpdateSun sets it. */
	FVector GetSunToward(float T) const;
private:
	/** Seed of a stage's tree (never 0). */
	int32 SeedForStage(int32 InStage) const;

	UPROPERTY(Transient) TObjectPtr<ATreeActor> Tree;
	UPROPERTY(Transient) TObjectPtr<ATrailNetwork> Trails;
	UPROPERTY(Transient) TObjectPtr<ANestActor> Nest;
	UPROPERTY(Transient) TObjectPtr<AWindSystem> Wind;
	UPROPERTY(Transient) TObjectPtr<ALineSystem> Lines;
	TWeakObjectPtr<APlayerController> Player;
	TWeakObjectPtr<ADirectionalLight> Sun;

	TArray<FWorker> Roster;
	int32 Current = INDEX_NONE;
	EDayPhase Phase = EDayPhase::Starting;
	FDayStats Stats;
	int32 Day = 1;
	int32 Seed = 0;
	int32 ShiftsStarted = 0;
	float PhaseTimer = 0.f;
	float SunPitch = -30.f;
	float SunYaw = -40.f;
	float SunTemperatureApplied = 0.f;
	FString TreeName;
	FTreeParams BaseTreeParams;
	bool bHaveBaseTreeParams = false;
	float SpareFloat2 = 6500.f;
	float SpareFloat = 0.f;
	int32 SpareInt = 0;
	float PendingPossess = 0.f;
	TWeakObjectPtr<AAntPawn> PendingFrom;
	int32 NestSelection = 0;
	bool bEndCardPending = false;
	bool bSkippingHarvest = false;
	bool bHarvestHomeOnly = false;
	int32 HarvestView = 0;
	/** O6: the harvest camera on an ant (CycleHarvestView): 0 none (HarvestView decides), 1 a scout walking home (roster
	 *  index; it is possessed, so it can be taken over), 2 a recruit (line index; the camera follows it unpossessed). */
	uint8 HarvestAntKind = 0;
	int32 HarvestAntIndex = INDEX_NONE;
	TWeakObjectPtr<AAntPawn> HarvestRecruit;
	struct FHarvestViewRef
	{
		uint8 Kind = 0;  // 0 the nest, 1 scout (roster index), 2 recruit (line index), 3 trail (k-th live line, 1-based)
		int32 Index = 0;
	};
	/** O6: every harvest view in the cycle's order, and the current one's place in it. */
	void BuildHarvestViews(TArray<FHarvestViewRef>& Out, int32& OutCurrent) const;
	/** O6: leave an ant view; the camera follows the controlled ant again (it is ignored while an overview is up). */
	void ClearHarvestAntView();
	/** O6: a scout taken over from a harvest view: the day goes back to the shift at 1x until it is sent on home. */
	void ResumeShiftFromHarvest(int32 Index);
	int32 Stage = 0;
	int32 StageStartDay = 1;
	bool bMovedToday = false;
	bool bDebugMovePending = false;
	/** Leaf.OneTree waiting for the next dawn: -1 none, else 0 or 1. */
	int32 PendingOneTree = -1;
	double CutZSum = 0.0;
	int32 CutCount = 0;
	float CutZMin = 0.f;
	int32 ScoutCutsForHint = 0;
	/** Seed and stage of the tree currently grown (one tree on); -1 when it must be grown. */
	int32 GrownTreeSeed = -1;
	int32 GrownStage = -1;
	int32 GrownGeneration = -1;
};

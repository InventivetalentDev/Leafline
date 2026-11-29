#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Colony/ColonyTypes.h"
#include "World/RouteRisk.h"
#include "AntPawn.generated.h"

class UAntMovementComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class ATreeActor;
class ATrailNetwork;
class ADayDirector;
class ULeaflineAudioLoop;
class ALineSystem;
class FLeafSet;
class FTreeField;

/** Where a worker's last piece came from: a line is built from here, not from where send-home was pressed. */
struct FAntCutRecord
{
	int32 Leaf = INDEX_NONE;
	/** Branch the ant stood on while cutting. */
	int32 Branch = INDEX_NONE;
	FVector Pos = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	float Size = 0.f;
	float Richness = 1.f;
	/** The walk the cut spot was recorded on, and its point count right after (R1: the walk home starts from the cut spot
	 *  while the walk has not grown since, as the line does). */
	int32 Path = INDEX_NONE;
	int32 WalkPoints = -1;
	bool IsValid() const { return Leaf != INDEX_NONE; }
};

struct FCutVeinWindow
{
	float Center = 0.f;
	float Start = 0.f;
	float End = 0.f;

	bool Contains(float Size) const { return Size >= Start && Size <= End; }
};
using FCutVeinWindows = TArray<FCutVeinWindow, TInlineAllocator<4>>;

struct FCutFlash
{
	int32 Leaf = INDEX_NONE;
	FVector2f Center = FVector2f::ZeroVector;
	float Radius = 0.f;
	double EndsAt = 0.0;
};

/** Colours and surface values of the ant's look in M_Ant2 (parameters of the same names, set on the dynamic instance). */
USTRUCT(BlueprintType)
struct FAntLookTuning
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FLinearColor HeadThoraxColor = FLinearColor(0.55f, 0.20f, 0.07f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FLinearColor GasterColor = FLinearColor(0.30f, 0.085f, 0.045f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FLinearColor LegColor = FLinearColor(0.46f, 0.18f, 0.07f);
	/** Base roughness; the gaster is a little glossier, legs and antennae a little rougher. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float Roughness = 0.38f;
	/** Brightness floor (emissive = colour x Fill) so the ant keeps its colour in deep shade. Keep it under the bloom threshold. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float Fill = 0.05f;
	/** Warm Fresnel rim for video. 0 = off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float RimStrength = 0.f;
};

/**
 * The idle ant (P7, docs/tech.md "Idle"). After StandDelay s standing, the antennae sweep and tap the bark; every
 * EventMinSeconds..EventMaxSeconds it grooms an antenna with a foreleg or turns its head toward the nearest leaf or trail.
 * Purely visual: pose angles go to M_Ant3 (Tools/materials/ant_idle.hlsl) as IdleAntL / IdleAntR / IdleHead / IdleLeg.
 * Without M_Ant3 (or with bIdle off) the ant wears M_Ant2 and SM_Ant2 exactly as before. Leaf.AntIdle, Leaf.Tune idle.
 */
USTRUCT(BlueprintType)
struct FAntIdleTuning
{
	GENERATED_BODY()

	/** The switch. Off: M_Ant2 and SM_Ant2 as before P7. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle") bool bIdle = true;
	/** SM_Ant3 (antennae 1.8 times as long beyond the elbow, so the taps reach the bark) while the idle material is on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle") bool bLongAntennae = true;
	/** Seconds standing before the idle starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle") float StandDelay = 2.f;
	/** Slower than this (cm/s) counts as standing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle") float StandSpeed = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle") float FadeInSeconds = 0.8f;
	/** Back to the walking pose when the ant moves off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle") float FadeOutSeconds = 0.15f;
	/** Head lowered toward the bark while idling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle") float HeadPitchDeg = 8.f;

	// Antennae: a slow sweep with taps on the bark, each antenna on its own clock.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Antennae") float SweepYawDeg = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Antennae") float SweepHz = 0.4f;
	/** Antennae lowered this far at their base while idling (between taps). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Antennae") float AntennaPitchDeg = 13.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Antennae") float TapIntervalMin = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Antennae") float TapIntervalMax = 1.8f;
	/** One tap, down and up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Antennae") float TapSeconds = 0.4f;
	/** Pitch at the bottom of a tap with SM_Ant3: the club comes within 0.1 to 0.4 cm of flat bark (make_ant.py check). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Antennae") float TapPitchDeg = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Antennae") float TapFlexDeg = 0.f;
	/** The same with SM_Ant2, whose short antennae cannot reach the bark: a dip that stops 1.6 to 1.8 cm above it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Antennae") float TapPitchShortDeg = 62.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Antennae") float TapFlexShortDeg = -15.f;

	// Now and then: groom an antenna or turn the head.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float EventMinSeconds = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float EventMaxSeconds = 14.f;
	/** Share of the events that are grooming (the rest turn the head). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float GroomShare = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float GroomSeconds = 3.2f;
	/** Strokes of the foreleg along the antenna per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float StrokeHz = 1.6f;
	/** The groomed antenna, pulled down to the raised foreleg (yaw: + outward). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float GroomAntYawDeg = -9.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float GroomAntPitchDeg = 49.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float GroomAntFlexDeg = 34.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float GroomAntFlexStrokeDeg = 5.f;
	/** The head tips toward the groomed side and down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float GroomHeadYawDeg = 7.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float GroomHeadPitchDeg = 14.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float TurnSeconds = 2.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float TurnMaxYawDeg = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float TurnMaxPitchDeg = 18.f;
	/** The head turns toward the nearest cuttable leaf, else the nearest trail point (not its own), within this (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle|Events") float LookRadius = 200.f;
};

/** What knocked an ant off the bark: the log line and the day's stats tell them apart. */
enum class EBlowOffCause : uint8
{
	Wind,
	Bird, // the bird's wing gust (World/BirdSystem.*)
	Flies // pestered by a swarm (World/FlySystem.*): the piece drops, the ant does not fall and walks on home
};

/** A worker ant. The same class is used for the controlled ant and unattended ones. */
UCLASS()
class ANTTREEGAME_API AAntPawn : public APawn
{
	GENERATED_BODY()

public:
	AAntPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void UnPossessed() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UAntMovementComponent* GetAntMovement() const { return Movement; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ant")
	FLinearColor BodyColor = FLinearColor(0.32f, 0.10f, 0.04f);

	/** Final mesh from the Blender script. While empty, placeholder spheres are shown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ant")
	TObjectPtr<UStaticMesh> AntMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ant")
	TObjectPtr<UMaterialInterface> AntMaterial;

	/** The ant's look: 0 the old M_Ant brown, 1 variant A (clearly darker mahogany gaster), 2 variant B (gaster only slightly
	 *  deeper than the thorax). 1 and 2 need /Game/Leafline/Materials/M_Ant2 (without it the old look is used). Leaf.AntLook
	 *  overrides this for every ant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") int32 DefaultLook = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FAntLookTuning LookA;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FAntLookTuning LookB;

	/** Put the body material for a look on the body (recreates the dynamic instance and re-applies the gait). */
	void ApplyLook(int32 Look);

	/** The idle animation (P7). Leaf.Tune idle edits the controlled ant's and ShareIdleTuning copies it to every ant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle") FAntIdleTuning Idle;
	/** Copies From's Idle to every ant in its world and to ants spawned later this session; re-picks mesh and material. */
	static void ShareIdleTuning(const AAntPawn* From);
	/** Re-picks mesh and material for the current Idle switches (keeps the look). */
	void RefreshIdleAssets();
	/** True while the body shows SM_Ant3 (the longer antennae). */
	bool HasLongAntennaMesh() const;
	/** True while the body wears M_Ant3, so the idle pose is drawn. */
	bool IsIdleDrawn() const { return bIdleMaterial; }
	/** 0 walking .. 1 idling (fades in after StandDelay). */
	float GetIdleBlend() const { return IdleBlend; }

	/** Where the carried fragment attaches, relative to the actor (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ant")
	FVector MandibleOffset = FVector(9.1f, 0.f, 4.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ant")
	FCutTuning Cut;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ant")
	FLinearColor FragmentColor = FLinearColor(0.12f, 0.36f, 0.06f);

	/** Multiplies the cut rate (the Mandibles upgrade). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ant")
	float CutRateMultiplier = 1.f;

	// Worker identity, set by the day director.
	void SetWorker(int32 Index, int32 Path);
	int32 GetWorkerIndex() const { return WorkerIndex; }
	int32 GetPathIndex() const { return PathIndex; }
	/** The trail recording rule (UpdateRecording, Leaf.TestCircle): a new point at P (bark normal N) when it is Spacing from
	 *  the last point, or, with bTurns, when the bark has turned more than TurnDegrees since the last point and P is at
	 *  least 1 cm from it (FDayTuning::bRecordTurns). */
	static bool ShouldRecordPoint(const FVector& P, const FVector& N, const FVector& LastPos, const FVector& LastN, float Spacing,
		bool bTurns, float TurnDegrees);
	/** Recording by turn's step check (UpdateRecording, Leaf.TestCircle): appends the points to record for the step from
	 *  LastPos to P, P last. Where the straight step comes within 0.25 cm of the wood (or enters it), its middle projected
	 *  onto the walking field (Height above the wood) goes in first, and the same for each half, up to 8 pieces: the
	 *  recording samples once a frame, so in a long frame (or a fast ride) an ant circling a thin twig moves round it
	 *  between two samples, and the straight step between them passes through the twig. */
	static void AppendSteppedPoints(const FTreeField& F, const FVector& LastPos, const FTrailPoint& P, double Height, TArray<FTrailPoint>& Out);

	/** Held buttons, fed by the controller every frame while possessed. */
	void SetActionInput(bool bInCutHeld, bool bInFollowHeld, bool bInGripHeld, const TCHAR* CutUpWhy = nullptr);
	/** O7: ends the player's cut now at the size held (focus loss, pause), logging why. */
	void EndCutNow(const TCHAR* Why);
	/** F8: the running cut does not grow in this frame's tick (the OS release guard's first frame with the button up, so a
	 *  hitch frame before the release does not add to the piece). */
	void HoldCutSizeThisFrame() { bCutHoldSizeOnce = true; }

	// Cutting and carrying.
	bool IsCutting() const { return CuttingLeaf != INDEX_NONE; }
	float GetCutSize() const { return CutSize; }
	float GetCutCap() const { return CutCap; }
	int32 GetLeafInReach() const { return LeafInReach; }
	/** O7 follow-up: the nearest leaf nearly in reach (FCleanCutTuning::NearReachFactor) while none is in reach, walking and
	 *  not carrying; INDEX_NONE otherwise. */
	int32 GetLeafNearReach() const { return LeafNearReach; }
	/** O7 follow-up: the leaf whose outline shakes after a refused press, and how far through the shake (0..1; < 0: none). */
	float GetRefusedShake(int32& OutLeaf) const;
	/** The leaf being cut, or INDEX_NONE. */
	int32 GetCuttingLeaf() const { return CuttingLeaf; }
	void GetCutVeinWindows(FCutVeinWindows& Out) const;
	const FCutFlash& GetCutFlash() const { return CutFlash; }
	float GetCutFlashAlpha() const;
	bool IsTrailInReach() const { return bTrailInReach; }
	bool IsCarrying() const { return CarriedSize > 0.f; }
	float GetCarriedSize() const { return CarriedSize; }
	/** Size-based mass: what slows the ant and tires it. */
	float GetCarriedMass() const { return CarriedMass; }
	/** What the colony is credited on delivery: mass times richness, the cut bonus and the prize multiplier (W1). */
	float GetCarriedValue() const { return IsCarrying() ? CarriedMass * GetCarriedValueMultiplier() : 0.f; }
	/** Richness times the clean-cut bonus (the bonus only while clean cuts are on), and times the prize multiplier when
	 *  bWithPrize and the piece is a prize (W1). The HUD shows the multiplier without the prize beside the weight. */
	float GetCarriedValueMultiplier(bool bWithPrize = true) const;
	/** W1 (FCleanCutTuning::bHandCarry): the piece carried was cut over the mark (too big for a gust): a prize. */
	bool IsCarryingPrize() const;
	/** W1: the prize multiplier the carried piece gets at the nest (1 when it is no prize or the switch is off). */
	float GetPrizeMultiplier() const;
	/** O5/W1: the largest size safe in any gust for this ant today (ratio under 1 at today's full gust on exposed bark, with
	 *  the colony's grip): 1 when every size is safe, 0 when none is. The arc's mark sits just above it. */
	float GetSafeMarkSize() const;
	/** W1: whether a piece of Size01 is over the mark (ratio 1 or more): a prize when the switch is on. */
	bool IsOverMark(float Size01) const;
	/** W1: how far (cm of the route home, from the cut) this scout has come toward the nest with its prize piece. */
	float GetHandCarryProgress() const { return HandBest; }
	/** W1: the line of this piece was started on the way (HandLineStartCm from the cut) while the player carried it. */
	bool HasHandLine() const { return bHandLine; }
	void MarkHandLine() { bHandLine = true; }
	/** W1: the route home measured for the prize (Route[0] at the nest; empty: the straight line to the nest). */
	const TArray<FVector>& GetHandRoute() const { return HandRoute; }
	/** W1 tests (Leaf.PrizeTest give): hand the ant a piece as if it had just cut it here: a prize when over the mark. */
	void DebugGivePiece(float Size01);
	/** W1: measure the way come toward the nest since the cut (DayDirector, a few times a second while it matters). */
	void UpdateHandCarryProgress();
	float GetCarriedRichness() const { return CarriedRichness; }
	/** The last piece this ant cut (invalid until it cuts one). */
	const FAntCutRecord& GetLastCut() const { return LastCut; }
	/**
	 * R1 (FCleanCutTuning::bRouteRisk): how the cut arc judges a piece of Size01 from Leaf, cut where this scout stands now:
	 * on the trail home and the walks to the leaves its line would work (World/RouteRisk.h). Works with the switch off too
	 * (AutoPlay's routecut); bQuantised for the arc's colour steps (hundredths, cached a second).
	 */
	RouteRisk::FJudgement JudgeRoute(int32 Leaf, float Size01, bool bQuantised = false, bool bCutLeafBitten = false, double BudgetMs = 0.0) const;
	/** The cut's cache (the leaves' walks the arc judged), for the committed line's judgement. */
	const RouteRisk::FCutCache& GetRouteCache() const { return RouteCache; }
	/** R1 (re-review high 3): the spot of the cut in progress, recorded as it started (false when not cutting). */
	bool GetCutSpot(FVector& OutPos, FVector& OutNormal, int32& OutBranch) const
	{
		if (!bCutSpot) return false;
		OutPos = CutSpotPos;
		OutNormal = CutSpotNormal;
		OutBranch = CutSpotBranch;
		return true;
	}
	/** Drops the arc's cached judgement (Leaf.RouteRiskPartial starts from nothing). */
	void ResetRouteJudgement() { RouteCache.Reset(); }
	/** The arc's judgement at this scout's last cut, made just before the bite: the label the player saw (null if none: the
	 *  switch was off, or a recruit). The line judges its committed route again when it is laid (RouteRisk::JudgeLine). */
	const RouteRisk::FJudgement* GetCutJudgement() const { return CutJudgement.bValid ? &CutJudgement : nullptr; }
	/** True while R1 is on (Leaf.Tune cut bRouteRisk). */
	bool IsRouteRiskOn() const;
	/** R1's monitor (recruits): the highest exposure the cut arc judged for this ant's line (-1: none) and the line's number.
	 *  While laden in a gust, more than that is logged as a Warning (log only). */
	void SetRouteMonitor(float JudgedMax, int32 Line) { RouteJudgedMax = JudgedMax; RouteJudgedLine = Line; bRouteMonitorWarned = false; bCorridorWarned = false; }

	// Recruits: workers the colony sends by itself along a line. Never controlled; the line system steps them.
	void MakeRecruit(ALineSystem* Owner);
	bool IsRecruit() const { return bRecruit; }
	/** Cut this leaf now, the piece growing to Size at the ant's cut rate, then onto the back (recruits). */
	void StartAutoCut(int32 Leaf, float Size, float CleanRoll);
	/** Movement and logic advance only through SimStep (recruits, and returning scouts during the harvest). */
	void SetSimDriven(bool bDriven);
	bool IsSimDriven() const { return bSimDriven; }
	/** One fixed sim step. bVisuals: also update the transform, legs and other looks (the last step of a frame). */
	void SimStep(float Dt, bool bVisuals);
	/** After a frame's sim steps: place the actor and update the legs and sounds once. */
	void PushVisuals();
	float MassForSize(float Size01) const { return FMath::Lerp(Cut.MassMin, Cut.MassMax, FMath::Clamp(Size01, 0.f, 1.f)); }
	float DiameterForSize(float Size01) const { return FMath::Lerp(Cut.DiameterMin, Cut.DiameterMax, FMath::Clamp(Size01, 0.f, 1.f)); }
	void ClearFragment();
	/** Hands the ant a fragment without cutting (debug). */
	void GiveFragment(float Size01) { FragmentLeaf = INDEX_NONE; CarriedCutMultiplier = 1.f; bCarriedPrize = false; SetFragment(Size01); }
	/** Leaf.PieceVeins: rebuild the carried piece's mesh with the same outline after the look switch changed. */
	void RebuildFragmentLook();
	/** Cuts the leaf in reach at once with the given size (debug). Returns false if no leaf is in reach. */
	bool DebugCutNow(float Size01);
	/** Cuts this leaf at once, wherever the ant is (automated tests). */
	bool DebugCutLeaf(int32 Leaf, float Size01);

	/** Replay the recorded path back to the nest, unattended. */
	void StartReturn();

	/** Home: walk into the nest entrance and sink out of sight (the piece, if any, drops in first), then destroy itself. */
	void DepositAndVanish(const FVector& Entrance);
	bool IsVanishing() const { return VanishTime >= 0.f; }

	/** Wind (or the bird's wing gust) knocked the ant off: it drops its fragment, falls and walks home. With the cause
	 *  Flies the ant only lets its piece go and walks on home empty (same callbacks: the roster, the line's counts). */
	void BlowOff(float Force, float Hold, float Exposure, EBlowOffCause Cause = EBlowOffCause::Wind);
	/** O8 (FFliesTuning::bShowPester), visual only: flies are pestering this laden ant, Share of the way to dropping its
	 *  piece (0..1); set every frame by AFlySystem while it is so. The ant shakes its head and the piece wobbles harder as
	 *  Share grows, and the shake as it lets go is longer and larger. Lapses on its own when no longer set. */
	void SetFliesPester(float Share, float Scale = 1.f) { PesterShare = FMath::Clamp(Share, 0.f, 1.f); PesterSetAt = VisTime; PesterScale = FMath::Max(Scale, 0.f); bStrongFliesShake = true; }
	/** Guards (World/FlySystem.*, tier 2): the piece carried now has a tiny guard ant on it and passes a swarm untouched. */
	bool IsPieceGuarded() const { return bPieceGuarded && IsCarrying(); }
	void SetPieceGuarded(bool bGuarded);
	/** Bait (the bird, tier 2): the piece is put down where the ant stands and the ant is as before its cut (no line). */
	void DropCarried();
	bool IsGripping() const;
	/** Shift to any ant (FDayTuning::bShiftWalksOn): a scout walking home that the player watches grips where it stands
	 *  while the grip is held, keeping its route; let go, it walks on home along it. */
	void PauseReturnForGrip();
	/** Debug (AutoPlay holdgrip50): hold or let go of grip now, from a fixed step, instead of on the next player tick. The
	 *  controller's held input takes over on its next tick. Only for the controlled ant. */
	void DebugGripNow(bool bOn);
	bool IsGripPausedReturn() const { return bGripPausedReturn; }
	/** Taken over while so held: the grip is the player's from now on (letting go leaves it standing). */
	void EndReturnPause() { bGripPausedReturn = false; }

protected:
	UPROPERTY(VisibleAnywhere, Category = "Ant")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Ant")
	TObjectPtr<UAntMovementComponent> Movement;

	UPROPERTY(VisibleAnywhere, Category = "Ant")
	TObjectPtr<USceneComponent> VisualRoot;

	UPROPERTY(VisibleAnywhere, Category = "Ant")
	TObjectPtr<UStaticMeshComponent> Head;

	UPROPERTY(VisibleAnywhere, Category = "Ant")
	TObjectPtr<UStaticMeshComponent> Thorax;

	UPROPERTY(VisibleAnywhere, Category = "Ant")
	TObjectPtr<UStaticMeshComponent> Gaster;

	UPROPERTY(VisibleAnywhere, Category = "Ant")
	TObjectPtr<UStaticMeshComponent> Body;

	/** Holds the carried fragment. */
	UPROPERTY(VisibleAnywhere, Category = "Ant")
	TObjectPtr<USceneComponent> CarrySocket;

	UPROPERTY(VisibleAnywhere, Category = "Ant")
	TObjectPtr<UProceduralMeshComponent> FragmentMesh;
	/** Guards (N3 tier 2): the ant mesh at a third size standing on the carried piece (made on first use). */
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> GuardMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FragmentMID;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BasicMaterial;

	/** Body material instance carrying the gait phase for the shader-driven legs. */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BodyMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> AntMaterial2;
	/** M_Ant3 (M_Ant2 plus the idle offset) and SM_Ant3 (long antennae), loaded by path; null when not imported. */
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> AntMaterial3;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> AntMeshLong;

	UPROPERTY(Transient) TObjectPtr<ULeaflineAudioLoop> CutLoop;
	UPROPERTY(Transient) TObjectPtr<ULeaflineAudioLoop> GripLoop;

private:
	void StepLogic(float Dt, bool bVisuals);
	void UpdateCutting(float Dt);
	/** The cut ends: bite the leaf and take the piece if it is big enough, else cancel. */
	void FinishCut();
	bool TakeBite(int32 Leaf, float Size, float Cap, bool bAnimate);
	void BuildCutVeinWindows(const FLeafSet& Leaves, const FCleanCutTuning& Tuning, int32 Leaf, float Cap, FCutVeinWindows& Out) const;
	float MandiblesLevel01() const;
	void UpdateRiding(float Dt);
	void UpdateRecording();
	/** Adds a recorded point at P to this worker's trail; with StepField (recording by turn), the step from the last point
	 *  in pieces that stay off the wood (AppendSteppedPoints). */
	void LayRecorded(ATrailNetwork* Trails, const FVector& P, const FVector& N, const FTreeField* StepField);
	void UpdateGrip();
	void UpdateWind(float Dt);
	/** P3: the wind's drift on the controlled ant while it walks empty (FWindTuning::bEmptyPush), handed to the movement
	 *  component as its separate push term. */
	void UpdateWindPush();
	/** P3: no wind push on this ant any more: the drift stops at once (logged with the reason if it was pushed). */
	void StopWindPushNow(const TCHAR* Why);
	/** In a shelter knot at this moment (FindKnotAt through the movement component's tree; false at once with knots off). */
	bool IsInKnotNow() const;
	float GetGripMultiplier() const;
	void SetFragment(float Size01);
	/** The cut piece tears out of the leaf at WorldCenter (in the leaf's plane) and swings up onto the ant's back. */
	void StartFragmentSwing(const FVector& WorldCenter, const FVector& LeafDir, const FVector& LeafNormal);
	void UpdateCutVisuals(float Dt);
	void UpdateVanish(float Dt);
	/** The dropped piece flutters away downwind, spinning and shrinking, then goes back on the socket hidden. */
	void UpdateFlutter(float Dt);
	void ReattachFragment();
	/** bKeepShape: the same outline and per-piece random as the last build (a look change only). */
	void BuildFragmentMesh(float Diameter, bool bKeepShape = false);
	ATreeActor* GetTree();
	ATrailNetwork* GetTrails();
	ADayDirector* GetDirector();

	TWeakObjectPtr<ATreeActor> TreeRef;
	TWeakObjectPtr<ADayDirector> DirectorRef;

	int32 WorkerIndex = INDEX_NONE;
	int32 PathIndex = INDEX_NONE;
	FVector LastRecordPos = FVector::ZeroVector;
	FVector LastRecordNormal = FVector::UpVector;
	/** Trail points this scout laid during the current ride (-1: not riding) and their length, logged when the ride ends. */
	int32 RideLaid = -1;
	double RideLaidLength = 0.0;
	/** A ramped ride lays its trail along the ridden one: how far along it (index, fraction) the laying has got. */
	int32 RideRecIndex = 0;
	double RideRecFrac = 0.0;
	bool bRideRecOn = false;
	int32 RideRecSerial = -1;
	bool bCutHeld = false;
	bool bCutHoldSizeOnce = false;
	bool bPrevCutHeld = false;
	/** O7: why the cut button went up (from the controller; a static string), when the cut started (real time), and whether
	 *  the press of the current hold was refused (for the "held into reach" log). */
	const TCHAR* CutEndWhy = nullptr;
	double CutStartTime = 0.0;
	bool bCutPressRefused = false;
	/** O7 follow-up: the last cut press (real time), the nearly-in-reach leaf, and the refused press's shake. */
	double CutPressTime = -1.0;
	int32 LeafNearReach = INDEX_NONE;
	int32 RefusedLeaf = INDEX_NONE;
	double RefusedAt = -1.0;
	bool bFollowHeld = false;
	bool bGripHeld = false;
	float WindCheckTimer = 0.f;
	float GustMaxRatio = 0.f;
	float GustMaxExposure = 0.f;
	bool bGustSeen = false;
	bool bGustGripped = false;
	/** This gust's force passed the hold of this ant while it had no piece, and it held on (FWindTuning::bEmptyNeverBlownOff). */
	bool bGustHeldEmpty = false;
	/** Gripping on its way home (PauseReturnForGrip): letting go resumes the walk home. */
	bool bGripPausedReturn = false;
	float StepDistance = 0.f;
	FVector LastStepPos = FVector::ZeroVector;
	bool bWasSprintLocked = false;
	float GaitPhase = 0.f;
	float GaitAmount = 0.f;
	void UpdateSounds();
	int32 CuttingLeaf = INDEX_NONE;
	float CutSize = 0.f;
	float CutCap = 0.f;
	float CarriedSize = 0.f;
	float CarriedMass = 0.f;
	float CarriedRichness = 1.f;
	float CarriedCutMultiplier = 1.f;
	/** W1: the carried piece was cut over the mark; and its line already started on the way home (HandLineStartCm). */
	bool bCarriedPrize = false;
	bool bHandLine = false;
	/** W1: the route home as the arc built it at the cut (Route[0] at the nest) with each point's distance from the nest,
	 *  the cut spot's distance, the nest's straight-line distance at the cut (the fallback with no route) and the best
	 *  progress so far (cm). */
	TArray<FVector> HandRoute;
	TArray<float> HandRouteDist;
	float HandStartDist = 0.f;
	float HandStartNest = -1.f;
	float HandBest = 0.f;
	void StartHandCarry();
	/** W1: the pale rim round a prize piece (a second section of the piece's mesh, drawn with the trail material). */
	void BuildPrizeRim(const TArray<FVector>& Outline);
	FAntCutRecord LastCut;
	/** R1: the judgement at the last cut, the cut's cache (leaf walks, judgements by size) and whether the trail is tinted. */
	RouteRisk::FJudgement CutJudgement;
	mutable RouteRisk::FCutCache RouteCache;
	/** R1 (re-review high 3): the cut's one spot, recorded as the cut starts and made the walk's last point (short routes):
	 *  the arc's preview, the bite's record, the walk home and the line are all built from it. */
	bool bCutSpot = false;
	FVector CutSpotPos = FVector::ZeroVector;
	FVector CutSpotNormal = FVector::UpVector;
	int32 CutSpotBranch = INDEX_NONE;
	void RecordCutSpot(int32 Leaf);
	bool bRouteTinted = false;
	float RouteJudgedMax = -1.f;
	int32 RouteJudgedLine = 0;
	bool bRouteMonitorWarned = false;
	/** R1's strict monitor: the worst facing over the band at this laden recruit's own normal, every step, against its line's
	 *  judged maximum (logged once a trip). */
	bool bCorridorWarned = false;
	void UpdateCorridorMonitor();
	/** R1: while this controlled scout cuts, tint the worst stretch of its trail home when the trail makes the piece too big. */
	void UpdateRouteTint();
	FCutFlash CutFlash;
	bool bRecruit = false;
	/** Guards (tier 2): the carried piece is guarded (cleared with the piece). */
	bool bPieceGuarded = false;
	/** Flies: the ant shakes its head as it lets its piece go (seconds since, < 0 none; visual only). */
	float FliesShakeTime = -1.f;
	/** O8: the pester shown (SetFliesPester), when it was last set (VisTime), and the stronger let-go shake. */
	float PesterShare = 0.f;
	float PesterSetAt = -10.f;
	float PesterShown = 0.f;
	/** O8: FFliesTuning::PesterShake, the size of every pester and let-go movement (1 as tested). */
	float PesterScale = 1.f;
	bool bStrongFliesShake = false;
	/** O8: VisTime when a pestered ant let its piece go (the body's shudder runs 1.3 s from it). */
	float PesterDropAt = -10.f;
	bool bSimDriven = false;
	bool bAutoCut = false;
	float AutoCutCleanRoll = 1.f;
	TWeakObjectPtr<ALineSystem> LineOwner;
	int32 LeafInReach = INDEX_NONE;
	bool bTrailInReach = false;
	float TrailCheckTimer = 0.f;
	float SpareFloat = 0.f;
	int32 SpareInt = 0;
	// Cut sequence: sawing motion while cutting, then the piece's swing from the leaf to the back.
	float SawTime = 0.f;
	float SwingTime = -1.f; // < 0: no swing running
	FRotator FragmentRestRotation = FRotator(12.f, 35.f, 0.f);
	// Where the carried piece came from, for its look (Leaf.PieceVeins): the leaf and the bite centre on it (leaf-local
	// along and across, cm); INDEX_NONE for a piece handed over by Leaf.Carry. Outline phase and per-piece random are
	// kept so a rebuild changes only the look.
	int32 FragmentLeaf = INDEX_NONE;
	FVector2f FragmentBite = FVector2f::ZeroVector;
	float FragmentPhase = 0.f;
	float FragmentRandom = 0.f;
	float VanishTime = -1.f;
	FVector VanishFrom = FVector::ZeroVector;
	FVector VanishTo = FVector::ZeroVector;
	FTransform VanishPieceFrom;
	bool bVanishPiece = false;
	float FlutterTime = -1.f;
	float VisTime = 0.f;
	float FeltTimer = 0.f;
	float FeltExposure = 0.f;
	float WindFeel = 0.f;
	/** Seconds since the grip started (the grip cue's press). */
	float GripVisTime = 0.f;
	/** In a shelter knot (sampled with FeltExposure), and the pressed-flat rest pose's weight (0..1) while laden there. */
	bool bInKnot = false;
	float KnotRest = 0.f;
	/** P3: a gust is pushing this ant (logged once per push) and the strongest drift of that push (cm/s). */
	bool bWindPushed = false;
	float WindPushPeak = 0.f;
	FVector FlutterVelocity = FVector::ZeroVector;
	FVector FlutterSpinAxis = FVector::UpVector;
	FTransform SwingFrom;

	// Idle (P7). Visual only: its own random stream, never the sim's; nothing here feeds back into movement or logic.
	void UpdateIdle(float Dt);
	/** Back to rest at once: no blend, no event, all four parameters zero (pushed if the body wears M_Ant3). */
	void ResetIdle();
	void StartIdleEvent();
	void PushIdle();
	FString IdleWho() const;
	int32 AppliedLook = -1;
	bool bIdleMaterial = false;
	bool bTriedMaterial3 = false;
	bool bIdleZeroPushed = false;
	float IdleStand = 0.f;
	float IdleBlend = 0.f;
	float IdleClock = 0.f;
	float IdleNextEvent = 0.f;
	float IdleEventTime = 0.f;
	/** 0 none, 1 groom left, 2 groom right, 3 head turn. */
	uint8 IdleEvent = 0;
	float IdleTurnYaw = 0.f;
	float IdleTurnPitch = 0.f;
	float IdleTapTime[2] = { -1.f, -1.f };
	float IdleNextTap[2] = { 0.f, 0.f };
	float IdlePhase = 0.f;
	float IdleLogTimer = 0.f;
	FRandomStream IdleRand;
	FVector IdleAntL = FVector::ZeroVector;
	FVector IdleAntR = FVector::ZeroVector;
	FVector IdleHead = FVector::ZeroVector;
	FVector IdleLeg = FVector::ZeroVector;
};

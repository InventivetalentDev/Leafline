#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Colony/ColonyTypes.h"
#include "FlySystem.generated.h"

class ATreeActor;
class AWindSystem;
class ADayDirector;
class ALineSystem;
class AAntPawn;
class UProceduralMeshComponent;
class UMaterialInterface;
class ULeaflineAudioLoop;

/** Flies and guards (docs/briefs/gameoff-new-features.md, N3). Schedule values are sim seconds, distances cm. */
USTRUCT(BlueprintType)
struct FFliesTuning
{
	GENERATED_BODY()

	/** The whole feature (Leaf.Tune flies bFlies). Off: no swarm, no pestering, no HUD row, no hint, no wind-map patch, no
	 *  recap line, no Guards row: the game without flies. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bFlies = true;
	/** Tier 2: the Guards row at the nest and guarded pieces (Leaf.Tune flies bGuards). Needs bFlies. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bGuards = true;

	/** O2 (overseer, 28 Nov): flies from colony day FirstFlyDay on whichever tree, in both tree modes (Leaf.Tune flies
	 *  bFliesFromDay). Off: the old rule, from the first day on tree FirstFlyStage (one tree off: FirstFlyDayNoOneTree). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bFliesFromDay = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") int32 FirstFlyDay = 4;
	/** O2: in a gust the swarm stays in sight, down on the bark of its stretch (harmless, as before), its hum faint and
	 *  lower; the trail row ("down in the gust") and the wind map's patch stay. Off: it sinks out of sight (N3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bClingInGust = true;
	/** O2b (overseer, 28 Nov): a swarm is out from the start of a fly day, on the least exposed stretch of yesterday's
	 *  trails; when a line goes live it flies over to it at once (FlightSeconds); the hint waits until a swarm is on
	 *  screen within HintSeeDistance or within HintNearDistance of the controlled ant. Off: swarms settle only on live
	 *  lines, at a shift start or when a line is laid, and the hint shows as soon as one is out (N3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bEarlySwarm = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float FlightSeconds = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float HintNearDistance = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float HintSeeDistance = 3000.f;
	/** Tests only (Leaf.AutoPlay buy): AutoPlay buys Guards when it is the cheapest row (overseer, 28 Nov: Sunday's run
	 *  reports the economy both ways). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bAutoPlayBuysGuards = true;
	/** One tree per stage: flies from the colony's first day on this tree (0 the first tree; 1 the second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") int32 FirstFlyStage = 1;
	/** One tree off (a new tree every day): flies from this day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") int32 FirstFlyDayNoOneTree = 6;
	/** Swarms a day by tree (index = stage, the last repeats; one tree off uses the entry for FirstFlyStage). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") TArray<int32> SwarmsByStage = { 0, 1, 2 };
	/** Swarms on the first fly day (the day the hint shows). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") int32 FirstDaySwarms = 1;
	/** Length of route a swarm sits over. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float StretchLength = 300.f;
	/** A swarm's stretch lies at least this far along the route from the nest, and from the route's end (the patch).
	 *  15 m from the patch (overseer, 28 Nov): a scout sent home from the patch then gets the shift prompt's full warning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float MinFromNest = 800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float MinFromPatch = 1500.f;
	/** A line with no stretch MinFromPatch from the patch (a short trail) takes the stretch farthest from the patch that is
	 *  at least this far from it (and MinFromNest from the nest); only a line with none gets no swarm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float FallbackMinFromPatch = 800.f;
	/** Exposure is sampled every this far along the route when a stretch is chosen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float SampleSpacing = 50.f;
	/** A stretch qualifies only if all its samples lie below this exposure (World/ExposureBands.h: 0.6 is the start of
	 *  "exposed", the HUD's red): a line wholly on red bark gets no swarm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float MaxExposure = 0.6f;
	/** ... and at least this high above the ground at the trunk's foot (flies hang over bark, not over the forest floor). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float MinHeight = 150.f;
	/** Inside the swarm: within this distance of its stretch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect") float PesterRadius = 100.f;
	/** A laden ant inside the swarm longer than this drops its piece (walking through 3 m takes longer; sprinting or
	 *  riding through does not). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect") float PesterSeconds = 2.f;
	/** The controlled ant this close to the stretch scatters the swarm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect") float ScatterRadius = 100.f;
	/** A scattered swarm re-forms after this long, on the least exposed stretch of the busiest live line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect") float ScatterSeconds = 60.f;
	/** Proposal, off at 0 (the brief's rule): after a swarm makes an ant drop its piece, it is gone this long (it follows
	 *  the piece down), then re-forms as after a scatter. Caps what one swarm can take. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect") float SatedSeconds = 0.f;
	/** From the gust warning to the end of the fall the swarm is gone; it returns this long into the calm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect") float CalmReturnSeconds = 1.5f;
	/** The shift prompt (P1's, bShiftToReturning): shown while a laden scout walking home on its own will reach a swarm
	 *  on its way within this long (its speed along the route it follows); the cycle key shifts to it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effect") float PromptSeconds = 8.f;

	/** Specks per swarm (the visual stream picks a number in this range). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") int32 SpecksMin = 7;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") int32 SpecksMax = 10;
	/** The loose ball the specks circle in: its radius, and how high its centre hovers above the bark. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float BallRadius = 75.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float HoverHeight = 45.f;
	/** Lowest height of a speck above the bark. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float MinSpeckHeight = 25.f;
	/** Body length and width, wing length and width (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float BodyLength = 4.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float BodyWidth = 2.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float WingLength = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float WingWidth = 2.f;
	/** Unlit vertex colours (M_Exposure draws even 0.15 near white in daylight, so keep them low). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FLinearColor BodyColor = FLinearColor(0.004f, 0.004f, 0.004f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FLinearColor WingColor = FLinearColor(0.07f, 0.075f, 0.08f, 0.32f);
	/** A speck's body is never drawn narrower than this many pixels (its length twice that), so a swarm reads from 10 m
	 *  and farther; the wings scale with it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float MinBodyPixels = 6.f;
	/** Wing glint: the wings' alpha flickers up by this at the top of a beat. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float WingGlint = 0.25f;
	/** Circling speed scale (1 = slow, about 40 cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float CircleSpeed = 1.f;
	/** How far the specks drift toward a laden ant inside the swarm (0 none, 1 onto it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ChaseShare = 0.8f;
	/** Fading out as a gust comes (sinking toward the lee), and back in (s, real time). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float FadeOutSeconds = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float FadeInSeconds = 1.6f;
	/** The wind map's hatched patch over a swarm's stretch: stripe width (cm) and its two colours. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float HatchStripe = 18.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FLinearColor HatchDark = FLinearColor(0.f, 0.f, 0.f, 0.7f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FLinearColor HatchLight = FLinearColor(0.11f, 0.11f, 0.12f, 0.55f);

	/** The hum, placed at the swarm: volume, full within HumInner, silent at HumInner + HumFalloff (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float HumVolume = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float HumInner = 250.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float HumFalloff = 1400.f;
	/** bClingInGust: the hum while the swarm clings, as a share of HumVolume, and its pitch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float ClingHumShare = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float ClingHumPitch = 0.75f;
	/** bClingInGust, the look while down: specks crawl over the middle ClingSpread share of the stretch, up to
	 *  ClingWidth either side of the trail, ClingHeight over the bark, wandering ClingWander cm at ClingSpeed cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ClingSpread = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ClingWidth = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ClingHeight = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ClingWander = 7.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ClingSpeed = 1.f;

	/** O2, the wind panel's rows: a swarm within this height of the controlled ant is "at your height" (as the bird's
	 *  HuntBandAround), else above or below you. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float RowHeightAround = 600.f;
	/** O2, the controlled ant is "on this trail" within this of the line's route; 0: the ride prompt's reach
	 *  (FDayTuning::RideReach). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float RowOnTrailReach = 0.f;

	/** O8 (overseer, 28 Nov: flies found in the world, not by a HUD marker). The screen-edge fly pointer with its distance
	 *  (Leaf.Tune flies bFlyPointer). Off by default: the swarm is found by how it looks and sounds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bFlyPointer = false;
	/** O8: a swarm that reads at play distance (Leaf.Tune flies bSwarmReads): more and larger specks in a looser, wider
	 *  ball that circles faster, flies darting out and back, a bright wing glint and a faint shadow of the ball on the
	 *  bark. Off: the O2 look (the values above). Visual only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bSwarmReads = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") int32 ReadSpecksMin = 16;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") int32 ReadSpecksMax = 22;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadBallRadius = 110.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadHoverHeight = 75.f;
	/** Body and wings this many times the O2 size, never thinner than ReadMinBodyPixels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadBodyScale = 1.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadMinBodyPixels = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadCircleSpeed = 1.6f;
	/** Darting: each speck starts a dart about this often (per second), out this far and back over this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadDartRate = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadDartDistance = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadDartSeconds = 0.45f;
	/** The wing glint: alpha up by this at the top of a beat, the colour toward ReadGlintColor (M_Exposure's gain makes
	 *  0.15 near white). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadWingGlint = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FLinearColor ReadGlintColor = FLinearColor(0.11f, 0.11f, 0.105f, 1.f);
	/** The ball's shadow on the bark (M_ContactShadow): its radius, and its alpha at the centre (0 turns it off). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadShadowRadius = 95.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ReadShadowAlpha = 0.65f;
	/** O8: the hum carries (Leaf.Tune flies bHumCarries): its volume follows the listener's distance to the ball as
	 *  HumCarryVolume x min(1, HumCarryRef / d), fading to silence over the last 30% before HumCarryMax, so it is heard
	 *  over the calm wind bed and the music to about 18 m and grows as the ant nears. Off: the O2 hum (HumVolume, linear
	 *  from HumInner to HumInner + HumFalloff). The clinging share and pitch apply both ways.
	 *  F1 (owner, 29 Nov: "flies sound is too loud"): 1.0 / 250 / 2200, was 3.0 / 400 / 4000. At 2 m 12.8 dB under the
	 *  gust loop (two swarms 9.4 dB under), audible in calm air at 10 m, under the calm bed in every band at 20 m. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bHumCarries = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float HumCarryVolume = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float HumCarryRef = 250.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float HumCarryMax = 2200.f;
	/** O8 (overseer, 28 Nov: "what do flies actually do?"), the harm shown (Leaf.Tune flies bShowPester): while a laden ant
	 *  is pestered the flies close in tight round its piece, the ant tosses its head and the piece wobbles harder toward
	 *  the drop, and the shake as it lets go is longer and larger. Visual only (the ant keeps walking: stopping it would
	 *  be a sim change). Off: the O2 look (the ball drifts toward the ant, a short shake at the drop). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bShowPester = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float PesterBallShare = 0.28f;
	/** O8: the size of the pestered ant's head toss, body shudder and piece wobble, and of its shake as it lets go (1 as
	 *  tested; 0.5 half as big). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float PesterShake = 1.f;
	/** O8, the harm said once (Leaf.Tune flies bHarmHints): the first-fly hint says what flies do and the answer; the gust
	 *  line is its own later hint, the first time a swarm is down in a gust within sight. Off: the O2 hint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bHarmHints = true;
	/** O8 (Leaf.Tune flies bGuardsNote): on the nest screen after the first fly day, "Pieces lost to flies: N" stands
	 *  above the Guards row, so the purchase explains itself. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bGuardsNote = true;
	/** O8b (overseer, 29 Nov), only where the swarm waits (Leaf.Tune flies bWaitOnShared): the day-start swarm sits on the
	 *  stretch of trunk that yesterday's trails share, below where they part (at least MinFromNest of route from the
	 *  nest), so every scout going up passes it; with no old trail (a new tree's first day), or old trails that part too
	 *  soon, low on the trunk on the nest's side. A second swarm waits a few metres from the first. When a trail goes
	 *  live it moves to that trail's own stretch as before (TryMoveOld), so no laden ant meets it where it waits. Off: the
	 *  least exposed stretch of yesterday's trails, none on a new tree (O2b). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bWaitOnShared = true;
	/** O8b: two old trails share a point when they pass within this of each other. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float SharedRadius = 80.f;
	/** O8b: the nest-side route climbs the trunk to this height above its foot (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float NestSideClimb = 1500.f;

	/** Guards (tier 2): the small ant on a guarded piece, as a share of the ant's size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guards") float GuardScale = 0.33f;
};

/** O2: one wind-panel row about a swarm, from where it is against the controlled ant (AFlySystem::GetRows). */
struct FFlyRow
{
	int32 Line = INDEX_NONE;   // index into ALineSystem::GetLines
	int32 Number = 0;          // the line's number (its colour)
	bool bOnTrail = false;     // the controlled ant is on this swarm's trail
	int32 Dir = 0;             // on the trail: 1 ahead (the way the ant last moved along it), -1 behind, 0 right here
	float Metres = 0.f;        // on the trail, ahead: along the trail to the swarm's near end
	int32 Height = 0;          // off the trail: 1 above, 0 at your height, -1 below
	bool bDown = false;        // clinging in a gust (bClingInGust)
	bool bOld = false;         // on one of yesterday's trails (O2b; Number 0)
	double Dist = 0.0;         // straight-line distance from the ant (rows nearest first)
	FVector Pos = FVector::ZeroVector; // the swarm's middle, hovering
};

/**
 * Flies (N3). The schedule, where swarms sit, the pestering and the scattering are decided in ALineSystem's fixed steps
 * (Advance), from the line routes and the wind's exposure, with no draws from the wind's or the bird's random streams,
 * so a day's gusts and swoops come out the same with flies on and off. The visible specks, the hum and the wind map's
 * hatched patch follow that state in Tick. A dropped piece goes through AAntPawn::BlowOff with the cause Flies.
 */
UCLASS()
class ANTTREEGAME_API AFlySystem : public AActor
{
	GENERATED_BODY()

public:
	AFlySystem();

	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flies")
	FFliesTuning Tuning;

	void Init(ATreeActor* InTree, AWindSystem* InWind, ADayDirector* InDirector, ALineSystem* InLines);

	/** New day (ALineSystem::StartDay). Reads the day, stage and tree mode from the director. */
	void StartDay();
	/** One fixed sim step (ALineSystem::StepAnts), after the ants and the bird. Acts in the Shift and the Harvest. */
	void Advance(float Dt);

	/** Leaf.FliesNow: at the next fixed step, put a swarm on line LineNumber (1-based; 0: the line passing nearest the
	 *  controlled ant), on its least exposed stretch, or with bHere on the stretch nearest the controlled ant's spot
	 *  (ignoring exposure; tests). Uses swarm slot 0 and ignores the day's schedule. */
	void RequestSwarmNow(int32 LineNumber, bool bHere);
	/** Leaf.FliesNow ant [up]: a swarm (slot 0, on no trail) over the bark at the controlled ant, centred UpCm up the bark
	 *  from it; it stays until scattered or the day ends (look tests and screenshots). */
	void RequestSwarmAtAnt(float UpCm);
	/** Leaf.FliesGoto: put the controlled ant on swarm Slot's trail, Metres along the route on the nest side of its stretch,
	 *  facing up the trail (scatter tests: then ride or walk on). With bAim the camera looks at the swarm. */
	void DebugGoto(int32 Slot, float Metres, bool bAim);
	/** Log a trail's exposure along its route (min, max, share in each band; Leaf.FliesInfo trail). */
	void LogTrailExposure(int32 LineNumber) const;
	/** Leaf.FliesRedTest: the stretch rule on a straight climb up the trunk Deg round from its windward side (0 windward,
	 *  the red face; 180 the lee), from 2 m to 32 m: logs the exposure profile and whether a swarm would settle. */
	void DebugRouteTest(float Deg) const;
	/** Leaf.FliesInfo. */
	void LogInfo() const;
	/** Game Off N2, a puffball burst: every swarm present whose stretch lies within Radius (cm) of P scatters for
	 *  ScatterSeconds, as if walked into (called from the bird's fixed step, before this system's own). */
	void ScatterNear(const FVector& P, float Radius, const TCHAR* Why);

	/** Flies are on (bFlies) and today is a fly day. */
	bool IsActiveToday() const { return Tuning.bFlies && bFlyDay; }
	/** The first fly day (the day the hint shows): the colony's first day on tree FirstFlyStage, or FirstFlyDayNoOneTree. */
	bool IsFirstFlyDay() const { return IsActiveToday() && bFirstFlyDay; }
	/** The hint: on the first fly day, and on the first fly day of this game session (display only), while a swarm is on
	 *  a trail. */
	bool ShouldShowHint() const;
	/** Line indices (into ALineSystem::GetLines) that have a swarm on them now (placed; also while a gust hides it). */
	void GetSwarmLines(TArray<int32>& Out) const;
	/** The colony has met the flies: from day FirstFlyDay (bFliesFromDay); old rule: one tree from stage FirstFlyStage,
	 *  else from day FirstFlyDayNoOneTree. */
	bool HasColonyMetFlies() const;
	/** O8 (bHarmHints): the gust hint is due: the swarms are down in this gust and one has been in sight (on screen within
	 *  HintSeeDistance of the camera, or within HintNearDistance of the controlled ant). The HUD shows it once a session. */
	bool ShouldShowGustHint() const { return Tuning.bFlies && Tuning.bHarmHints && AreSwarmsDown() && bGustSeen; }
	/** bClingInGust: the swarms are down on the bark in a gust (seen, harmless). */
	bool AreSwarmsDown() const { return Tuning.bFlies && Tuning.bClingInGust && IsHiddenByWind(); }
	/** O2: the rows for the wind panel, nearest swarm first, at most two: swarms present on a trail (also while they
	 *  cling), none while a gust hides them (bClingInGust off). From the controlled ant (display; Tick keeps the way it
	 *  last moved along each trail). */
	void GetRows(const AAntPawn* Ant, TArray<FFlyRow>& Out) const;
	/** O2: a row's words: "Flies ahead on this trail, 12 m", "Flies behind you on this trail", "Flies on the pink trail,
	 *  above you", each ending ", down in the gust" while they cling. No trail numbers. */
	static FString GetRowText(const FFlyRow& Row);
	/** O2: the plain name of line Number's colour (FLineTuning::LineColors order): blue-green, pink, violet, blue, white. */
	static const TCHAR* GetTrailColourName(int32 Number);
	/** O2, the edge pointer: the nearest swarm present on a live line (or a test swarm), hovering; false if none. */
	bool GetPointerTarget(const AAntPawn* Ant, FVector& OutPos, float& OutMetres) const;
	/** O2: the player's own laden ant in a shift has a swarm ahead on the trail it walks home on (on that line's route,
	 *  between it and the nest; or on the route it follows), within PromptSeconds: the seconds, else < 0. Its own ant
	 *  scatters the swarm (or passes it while it clings), so this is a heads-up ("Flies ahead on this trail"). */
	float GetOwnAntSecondsToSwarm(const AAntPawn* Ant) const;
	/** Guards on (bFlies and bGuards). */
	bool AreGuardsOn() const { return Tuning.bFlies && Tuning.bGuards; }
	/** Guards: is this recruit trip guarded (0-based count of recruit departures today), at the colony's Guards level. */
	bool IsRecruitTripGuarded(int32 TripCount) const;
	/** The shift prompt: the laden scout walking home on its own (not controlled, not guarded) that reaches a present,
	 *  visible swarm on its route soonest, within PromptSeconds; INDEX_NONE if none. Read-only (HUD, cycle key, log).
	 *  OutSeconds: the estimated time until it is inside. ADayDirector::GetFliesPromptWorker lets the bird's prompt win. */
	int32 GetPromptWorker(float* OutSeconds = nullptr) const;
	/** Distance from P to the nearest swarm's stretch, present or scattered (tests); a large number with none. */
	double DistToNearestStretch(const FVector& P) const;
	/** Guards: scouts' pieces are guarded from level 1. */
	bool AreScoutPiecesGuarded() const;

	/** Pieces the flies made ants drop today (all ants), and how many were recruits' (those also count as recruit losses). */
	int32 GetPiecesDropped() const { return PiecesDropped; }
	int32 GetRecruitPiecesDropped() const { return RecruitPiecesDropped; }

	static AFlySystem* Get(const UObject* WorldContext);

private:
	enum class ESwarmState : uint8 { Waiting, Present, Scattered };
	struct FSwarm
	{
		ESwarmState State = ESwarmState::Waiting;
		int32 Line = INDEX_NONE;       // index into ALineSystem::GetLines
		int32 From = 0, To = 0;        // route indices of the stretch
		TArray<FVector> Pts;           // the stretch, about every 20 cm (sim)
		TArray<FVector> Normals;
		FVector Center = FVector::ZeroVector;
		FVector CenterN = FVector::UpVector;
		FVector BoundsCenter = FVector::ZeroVector;
		double BoundsRadius = 0.0;
		float Exposure = 0.f;
		double Until = 0.0;            // scattered: sim time it re-forms
		int32 Serial = 0;              // bumped on every placement (the look starts afresh)
		int32 ScatterSerial = 0;
		bool bFixed = false;           // placed by Leaf.FliesNow ant: on no trail, never moves with one
		bool bScatterLatched = false;  // the player's ant came within ScatterRadius on a frame (Tick); scattered at the next step
		TWeakObjectPtr<const AAntPawn> ScatterBy;
		// Visible (real time).
		float VisAlpha = 0.f;
		float VisScatter = -1.f;       // >= 0: seconds since the visible scatter began
		FVector VisCenter = FVector::ZeroVector;
		FVector VisN = FVector::UpVector;
		FVector VisChase = FVector::ZeroVector;
		float VisChaseW = 0.f;
		int32 VisSerial = -1;
		int32 VisScatterSerial = 0;
		struct FSpeck { FVector Pos = FVector::ZeroVector; FVector Vel = FVector::ZeroVector; FVector Phase = FVector::ZeroVector; FVector Freq = FVector::OneVector; float Wing = 0.f; float WingHz = 0.f; FVector Out = FVector::ZeroVector;
			FVector Spot = FVector::ZeroVector; FVector SpotN = FVector::UpVector; float Along = 0.5f; float Across = 0.f; int32 SpotSerial = -1;
			float DartT = 0.f; FVector DartDir = FVector::ZeroVector; };
		// O8 (bHumCarries): the hum was started flat (its volume set from the distance here), and the last values (FliesInfo).
		bool bHumCarry = false;
		float HumDist = 0.f, HumVol = 0.f;
		// O8 (bSwarmReads): the shadow disc, projected onto the bark round ShadowAt.
		FVector ShadowAt = FVector(1e9);
		TArray<FVector> ShadowPts;
		float VisDown = 0.f;           // bClingInGust: 0 flying, 1 down on the bark (eased)
		// O2b: on one of yesterday's trails (no line; OldRoute is that trail's points, nest first).
		bool bOld = false;
		TArray<FTrailPoint> OldRoute;
		// O2b: moved from a present place (sim, Place): the look flies over from MoveFrom instead of starting afresh.
		bool bMoved = false;
		FVector MoveFrom = FVector::ZeroVector;
		float VisFlightT = 1.f;        // 0..1 along the flight (visible)
		FVector VisFlightFrom = FVector::ZeroVector;
		TArray<FVector> VisPath;       // the flight, checked clear of the wood (UpdateVisual)
		TArray<FVector> VisPathN;
		bool bVisFadeMove = false;     // no clear flight: fading out where it was, then in on the new stretch
		float VisFlightLog = 0.f;
		// Sim: in flight (or fading over) until this clock time; it pesters nobody and is not scattered meanwhile.
		double ArriveAt = 0.0;
		TArray<FSpeck> Specks;
		TWeakObjectPtr<ULeaflineAudioLoop> Hum;
	};
	struct FStretchPick
	{
		int32 Line = INDEX_NONE;
		int32 From = 0, To = 0;
		float Exposure = 1.f;
		bool bFallback = false; // no stretch MinFromPatch from the patch: the one farthest from it (FallbackMinFromPatch)
	};

	bool InSimPhase() const;
	bool IsHiddenByWind() const;
	/** Best stretch on one line (or every live line when Line is INDEX_NONE); skips stretches near other swarms. */
	bool FindStretch(int32 Line, int32 SkipSlot, bool bPreferFreeLines, FStretchPick& Out) const;
	bool FindStretchOnLine(int32 Line, int32 SkipSlot, FStretchPick& Out) const;
	/** The stretch rule on any route (nest first): the lowest mean exposure window under MaxExposure, MinFromNest and
	 *  MinPatch (default MinFromPatch) from its ends, above MinHeight, away from other swarms and out of a walking scout's
	 *  warning horizon. bFarthestFromPatch: the qualifying window farthest from the patch instead of the least exposed.
	 *  bRulesOnly: ignore other swarms and scouts (the line check). Out.Line is left as it is. */
	bool FindStretchOnRoute(const TArray<FTrailPoint>& Route, int32 SkipSlot, FStretchPick& Out, float MinPatch = -1.f,
		bool bFarthestFromPatch = false, bool bRulesOnly = false) const;
	/** FindStretchOnRoute, and with no stretch MinFromPatch from the patch the fallback (FallbackMinFromPatch, farthest
	 *  from the patch; Out.bFallback). */
	bool FindStretchWithFallback(const TArray<FTrailPoint>& Route, int32 SkipSlot, FStretchPick& Out) const;
	/** Logs, for a line laid on a fly day, whether its route has a stretch 15 m (MinFromPatch) and 12 m from the patch,
	 *  needs the fallback, or has none (Tools/n3_line_check.py counts them). */
	void LogLineCheck(int32 LineIdx) const;
	/** O8, log only: does the scout's way up this line (its route, nest first) pass within sight of a present swarm
	 *  (within 12 m, with a clear line from above the trail to the ball)? Logs the nearest approach either way. */
	void LogSeenCheck(int32 LineIdx) const;
	/** A line still in use: pieces left, a recruit out on it (walking out, cutting or coming home), or the scout's piece
	 *  on its way home. A swarm leaves a line only when this ends ("its trail ran dry"). */
	bool IsLineBusy(int32 Line) const;
	/** The live line with the most recruits on it (more pieces left, then the lower number, on ties). */
	int32 BusiestLiveLine(int32 SkipSlot) const;
	void Place(int32 Slot, const FStretchPick& Pick, const TCHAR* Why);
	/** O2b: the stretch on a route (a line's, or one of yesterday's trails with OldPath >= 0). */
	void PlaceOnRoute(int32 Slot, const TArray<FTrailPoint>& Route, const FStretchPick& Pick, int32 OldPath, const TCHAR* Why);
	/** O2b: waiting slots take the least exposed stretch of yesterday's trails (none on a new tree). */
	void PlaceWaitingOnOld(const TCHAR* Why);
	/** O8b (bWaitOnShared): the day-start swarms on the shared stretch of yesterday's trails, or the nest-side route. */
	void PlaceWaitingOnShared(const TCHAR* Why);
	/** O8b: yesterday's trail Path's points from the nest as far as every other yesterday's trail stays within
	 *  SharedRadius of it (the shared stretch); its length in cm. */
	double SharedPrefix(int32 Path, const TArray<int32>& Others, TArray<FTrailPoint>& Out) const;
	/** O8b: from the nest over the ground to the trunk's foot on the nest's side and straight up that side NestSideClimb. */
	bool BuildNestSideRoute(TArray<FTrailPoint>& Out) const;
	/** O8b: the waiting stretch on a route: the first window from the nest that the stretch rule allows (no distance
	 *  from the route's end), else (red bark) the
	 *  first window MinFromNest along and MinHeight up, apart from other swarms (nobody laden walks past a waiting swarm). */
	bool PickWaitWindow(const TArray<FTrailPoint>& Route, int32 Slot, FStretchPick& Out) const;
	/** O2b: swarms on yesterday's trails move to a live line's stretch when one qualifies. */
	void TryMoveOld(const TCHAR* Why);
	/** The route a swarm sits on (its line's or its old trail's); null for a test swarm. */
	const TArray<FTrailPoint>* SwarmRoute(const FSwarm& S) const;
	/** O2b: display; the hint waits until a swarm has been seen (UpdateHintSeen). */
	void UpdateHintSeen();
	bool bHintSeen = false;
	/** O8: a swarm down in the current gust has been in sight (reset when the gust is over). */
	bool bGustSeen = false;
	/** O8, the seen check: where each swarm hovered when the day started (on yesterday's trails), so the day's first line
	 *  is judged against where the swarm was while its scout walked up, not where it flew once the line was laid. */
	TArray<FVector> DayStartBall;
	bool bEarlyDone = false;
	/** Waiting slots try to find a stretch (start of a shift, or a re-form). */
	void TryPlaceWaiting(const TCHAR* Why, bool bQuiet = false);
	void ReForm(int32 Slot, const TCHAR* Why);
	void Scatter(int32 Slot, const AAntPawn* By);
	void Clear(int32 Slot);
	void ClearAll();
	/** Laden ants that walk home on a route: recruits walking back laden, and scouts walking home on their own. */
	void GatherLaden(TArray<AAntPawn*>& Out) const;
	bool IsGuarded(const AAntPawn* Ant) const;
	double DistToStretch(const FSwarm& S, const FVector& P) const;
	/** DistToStretch over the parts of the stretch whose bark faces the way N does (within 90 degrees): an ant on the other
	 *  face of a thin limb is not inside a swarm on this face. */
	double DistToStretchFacing(const FSwarm& S, const FVector& P, const FVector& N) const;
	/** The player's own ant: the one the player holds during a shift (also while it walks on by itself after a shift,
	 *  P1's watched ant). In the harvest no ant is the player's. */
	bool IsPlayersAnt(const AAntPawn* Ant) const;
	/** Frame side of the scatter (Tick): the path the player's ant moved since the last frame is tested against each
	 *  present swarm, and a touch is latched for the next fixed step, so the outcome does not depend on the frame rate. */
	void LatchScatter();
	/** The route ahead of each laden, unguarded scout walking home on its own, as far as it gets in PromptSeconds: a swarm
	 *  does not settle there, so the shift prompt always gets its full warning (empty without bShiftToReturning). */
	void GatherPromptHorizons(TArray<FTrailPoint>& Out) const;
	/** Seconds until this ant, following its route, is inside a present swarm (0 if it is), or < 0 if not within Horizon. */
	float SecondsToSwarm(const AAntPawn* Ant, float Horizon) const;
	FString Describe(const AAntPawn* Ant) const;
	void DoRequest();
	void LogDaySummary();

	// Visible.
	void UpdateVisual(float Dt);
	/** O2: the way the controlled ant last moved along each swarm's trail (+1 toward the patch, -1 toward the nest). */
	void UpdateRowTracking();
	int32 NearestRoutePoint(const TArray<FTrailPoint>& R, const FVector& P, double& OutDist) const;
	struct FRowTrack { int32 LastIdx = INDEX_NONE; int32 Sign = 0; };
	TMap<int32, FRowTrack> RowTrack;
	TWeakObjectPtr<const AAntPawn> RowAnt;
	void UpdateHum(FSwarm& S, bool bShown);
	void BuildHatch(bool bShown);

	UPROPERTY(VisibleAnywhere, Category = "Flies") TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY() TObjectPtr<UMaterialInterface> SoftMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> ShadowMaterial;
	int32 BuiltShadowVerts = 0;
	bool bShadowParked = true;
	int32 LastShadows = 0;
	UPROPERTY(Transient) TObjectPtr<ATreeActor> Tree;
	UPROPERTY(Transient) TObjectPtr<AWindSystem> Wind;
	UPROPERTY(Transient) TObjectPtr<ADayDirector> Director;
	UPROPERTY(Transient) TObjectPtr<ALineSystem> Lines;
	UPROPERTY(Transient) TArray<TObjectPtr<ULeaflineAudioLoop>> HumRefs;

	// Sim.
	FRandomStream Rand;
	TArray<FSwarm> Swarms;
	/** Time inside each swarm (ant, swarm slot): every swarm keeps its own timer. */
	TMap<TPair<TWeakObjectPtr<AAntPawn>, int32>, float> Dwell;
	/** Laden ants already logged passing a swarm the current gust hides. */
	TSet<TWeakObjectPtr<AAntPawn>> HiddenSeen;
	double Clock = 0.0;
	int32 Day = 1;
	int32 Seed = 0;
	bool bFlyDay = false;
	bool bFirstFlyDay = false;
	bool bHintDay = false;
	int32 SwarmsToday = 0;
	int32 LastShifts = 0;
	/** Lines laid today when the schedule last looked (a new line is a chance to settle, besides a shift start). */
	int32 LastLineCount = 0;
	/** A stretch was passed over because a laden scout walking home would reach it within PromptSeconds: look again soon. */
	mutable bool bPromptBlocked = false;
	/** Leaf.FliesNow: a test placement ignores the prompt horizon (GatherPromptHorizons). */
	bool bIgnorePromptHorizon = false;
	double NextBlockedRetry = 0.0;
	/** LatchScatter: the player's ant and where it was on the last frame. */
	TWeakObjectPtr<const AAntPawn> LastMine;
	FVector LastMinePos = FVector::ZeroVector;
	bool bWasHidden = false;
	int32 Placements = 0;
	int32 Scatters = 0;
	int32 PiecesDropped = 0;
	int32 RecruitPiecesDropped = 0;
	int32 GuardedPasses = 0;
	int32 HiddenPasses = 0;
	int32 QuickPasses = 0;
	bool bSummaryLogged = false;
	bool bRequest = false;
	int32 RequestLine = 0;
	bool bRequestHere = false;
	bool bRequestAtAnt = false;
	float RequestUp = 0.f;

	// Visible.
	FRandomStream VisRand;
	bool bHatchShown = false;
	uint32 HatchKey = 0;
	int32 BuiltQuads = 0;
	int32 LastUsedQuads = 0;
	FVector LastCamPos = FVector::ZeroVector;
	float HatchFade = 0.f;
};

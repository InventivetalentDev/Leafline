#pragma once

#include "CoreMinimal.h"
#include "ColonyTypes.generated.h"

UENUM(BlueprintType)
enum class EWorkerState : uint8
{
	Waiting,   // in the nest, not yet out today
	Out,       // being controlled (or walked off by the player)
	Returning, // replaying its path home, unattended
	Home,      // back in the nest
	BlownOff   // fell; walking home empty-handed
};

UENUM(BlueprintType)
enum class EDayPhase : uint8
{
	Starting,
	Title,   // title screen over the first worker at the nest
	Shift,
	Harvest, // every scout is home or on its way; recruits finish their trips at a faster sim speed (skippable)
	AllHome,
	Recap,
	EndCard, // shown once, after the day the colony reaches its third milestone
	Nest,    // upgrade screen between days
	Move     // card at the start of a day on a new tree (one tree per stage): "The colony moves to a tall spire"
};

/** One recorded point of a worker's path. */
struct FTrailPoint
{
	FVector Pos = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
};

/** A recorded route, for the colony save (yesterday's trails). */
USTRUCT()
struct FSavedTrail
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) TArray<FVector> Points;
	UPROPERTY(SaveGame) TArray<FVector> Normals;
	/** A line's short-route trail (ATrailNetwork::AddRoutePath), not a walk: left out the next day when short routes are off. */
	UPROPERTY(SaveGame) bool bRoute = false;
};

/** One colony stage's tree (one tree per stage). Index 0 is the first tree. */
USTRUCT(BlueprintType)
struct FStageTuning
{
	GENERATED_BODY()

	/** Multiplier on the shape's trunk height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage") float TreeHeightMul = 1.f;
	/** Lowest leafy branch (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage") float LowestLeafyHeight = 2000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage") float RichnessMul = 1.f;
	/** Multiplier on the wind's peak force. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage") float GustMul = 1.f;
	/** Leaf spacing multiplier at the lowest leafy branch, easing to 1 over SparseBlendHeight (FTreeParams). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage") float SparseSpacingMul = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage") float SparseBlendHeight = 5500.f;
	/** Share of the spacing thinning also applied as whole low twigs dropped (FTreeParams::SparseTwigDrop). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stage") float SparseTwigDrop = 1.f;

	FStageTuning() = default;
	FStageTuning(float InHeightMul, float InLeafy, float InRichness, float InGust, float InSparse, float InBlend)
		: TreeHeightMul(InHeightMul), LowestLeafyHeight(InLeafy), RichnessMul(InRichness), GustMul(InGust),
		  SparseSpacingMul(InSparse), SparseBlendHeight(InBlend) {}
};

/** Today's numbers, shown on the recap screen. */
USTRUCT(BlueprintType)
struct FDayStats
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") int32 Day = 1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") float MassHauled = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") int32 Fragments = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") int32 CleanCuts = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") int32 BlownOff = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") float TrailLaid = 0.f; // cm
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") float LargestFragment = 0.f;
	/** Pieces recruits brought home, and lost to the wind. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") int32 RecruitPieces = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") int32 RecruitLost = 0;
	/** Mass hauled by scouts themselves (the rest came from recruits). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") float ScoutMass = 0.f;
	/** W1: prize pieces (over the mark) the scouts cut today, and how many of them reached the nest. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") int32 PrizeCut = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") int32 PrizeHome = 0;
	/** Set at day end: the best day before this one, and whether this day beat it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") float PreviousBest = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Day") bool bNewBest = false;
};

/** Cutting and carrying numbers. Fragment size s is 0..1. */
USTRUCT(BlueprintType)
struct FCutTuning
{
	GENERATED_BODY()

	/** How close the ant's mouth must be to a leaf (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") float Reach = 80.f;
	/** Fragment size grown per second of holding (before upgrades). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") float CutRate = 0.28f;
	/** Releasing below this size cancels the cut. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") float MinSize = 0.08f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") float MassMin = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") float MassMax = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") float DiameterMin = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") float DiameterMax = 100.f;
	/** Share of a leaf one full-size cut removes; leaves run out after about three cuts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") float LeafUsePerCut = 0.38f;
	/** Sending home only works with a fragment, so a trip is never wasted by accident. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bSendHomeNeedsFragment = true;
};

/** Clean cut timing and recruit odds, shared across workers and days. */
USTRUCT(BlueprintType)
struct FCleanCutTuning
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bCleanCut = true;
	/** Timing window half-widths in fragment size, at Mandibles levels 0 and 6. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut", meta = (ClampMin = "0", ClampMax = "1"))
	float BaseHalfWidth = 0.018f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut", meta = (ClampMin = "0", ClampMax = "1"))
	float MaxHalfWidth = 0.07f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut", meta = (ClampMin = "0", ClampMax = "1"))
	float BaseRecruitChance = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut", meta = (ClampMin = "0", ClampMax = "1"))
	float MaxRecruitChance = 0.75f;
	/** R1, the cut arc judges the trail (World/RouteRisk.h): the label weighs the piece against the highest exposure on the
	 *  scout's trail home and the walks to its line's leaves: "safe in any gust" (green), "safe on this trail" (amber),
	 *  "too big for this trail" (red, naming where; the worst stretch of the trail is tinted). Off: the arc and its text are
	 *  as before (safe / risky / too big at a full gust on exposed bark). Leaf.Tune cut bRouteRisk 0|1. On by default since its tests passed (27 Nov: six seeds, no line labelled 1 or 2 lost a
	 *  piece to the wind, no line's route met more exposure than its cut judged); the owner approved the labels as starting wording. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bRouteRisk = true;
	/** R1: the colour of the trail's worst stretch while the arc is up (the wind map's exposed hue at full strength; the
	 *  trail materials show vertex RGB x 1.1 as emissive). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") FLinearColor RouteTintColor = FLinearColor(1.f, 0.143f, 0.071f);
	/** R1: amber, parked until after the jam (overseer, 28 Nov: fallback (a), off by default). Off: the label is the strict
	 *  rule alone, green ("Safe in any gust") only when R < 1, red ("Too big for a gust", no place) otherwise; the tint
	 *  comes from the estimate (the band and the corridor, the junction rule off): the stretches at or over the limit on
	 *  the scout's own trail; the estimate's place is only logged. On: the three
	 *  labels judged by the bound (with the junction rule). Leaf.Tune cut bRouteRiskAmber 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bRouteRiskAmber = false;
	/** R1 (re-review high 2): inside a junction zone a route point counts as fully exposed unless the wind band cannot reach
	 *  any surface blended there (RouteRisk::JunctionAt). Off: the corridor's samples judge junctions as before.
	 *  Leaf.Tune cut bRouteRiskJunctions 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bRouteRiskJunctions = true;
	/** R1: the first time a cut reads amber, once per save, a hint says why ("Your trail keeps out of the wind, so this bigger
	 *  piece gets home."). A proposal the owner judges (docs/ui-text.md). Leaf.Tune cut bRouteAmberHint 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bRouteAmberHint = false;
	/** R1 (fallback (a)): the first two times a red cut shows a tint (counted per save), a hint says what the red stretches
	 *  are ("The red stretches of your trail are where you'll need to grip."). A proposal the owner judges
	 *  (docs/ui-text.md). Leaf.Tune cut bRouteTintHint 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bRouteTintHint = true;
	/** R1: how far a following ant can be from its route's line (cm). The label judges every route point where a follower
	 *  stands and the bark's normals this far round it (RouteRisk's CorridorFacing). 3: at 1 the strict corridor monitor
	 *  caught recruits meeting more than their line's judgement on seed 1112; at 3 it stays silent (docs/tech.md). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") float RouteCorridor = 3.f;
	/** P2/R1 (Game Off, O7): the cut arc's short-route search runs a few ms a frame (within R1's 4 ms budget) instead of up
	 *  to 60 ms in the cut's first frame; it runs to the end over frames, and a route cut short by P2's 60 ms limit is not
	 *  reused by it. Until it is done the trail is not tinted, and with amber on the label reads "...". Off: the whole search in
	 *  the first frame, as before. Leaf.Tune cut bRouteSearchSliced 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bRouteSearchSliced = true;
	/** O7 (Game Off): the cut button is read from the device every frame (Windows: the mouse button's and E's physical state;
	 *  the pad from its polled state), so a release the engine missed still ends the cut, at the size held, and the stuck key
	 *  is released. Off: the engine's key state alone, as before. Leaf.Tune cut bCutPollButtons 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bCutPollButtons = true;
	/** O7: losing the window's focus (alt-tab) or pausing ends a cut at the size held, and the button counts again only once
	 *  let go. Off: as before. Leaf.Tune cut bCutEndOnFocusLoss 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bCutEndOnFocusLoss = true;
	/** F8 (Game Off, 29 Nov; the owner's stuck cut after O7, most likely a mouse tool on their PC): three safety nets for
	 *  a running cut. (1) Each frame the OS is asked whether the physical button is down (Windows: GetAsyncKeyState for the
	 *  mouse button and E; the pad's X from XInput, or the engine's pad state when no XInput pad is connected); up for two
	 *  frames running ends the cut as a normal release ("Cut ended by the OS release guard"). (2) A fresh press of the cut
	 *  button while a cut still runs ends it at the size it has, and starts no second cut until the button is let go.
	 *  (3) In a window (not exclusive fullscreen) the cursor is captured by the game window and clipped to its client area
	 *  while the cut button is held; the clip before is put back after. Off: as before. Leaf.Tune cut bCutOsRelease 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bCutOsRelease = true;
	/** O5 (Game Off): the cut arc shows the limit before the player reaches it: a mark at the size where the piece stops
	 *  being safe in any gust (ratio 1 at today's full gust on exposed bark, with this ant's grip), the track before it in
	 *  green and beyond it in red from the cut's first frame, and the label under the limit reads "Safe in any gust up to
	 *  the mark". A clean-cut vein tick on the mark gives way to it (the mark then is a longer bar). No sim change.
	 *  Leaf.Tune cut bCutSafeMark 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bCutSafeMark = true;
	/** O7 follow-up (overseer, 28 Nov): a cut button pressed while the leaf was not yet in reach, and held, starts the cut
	 *  when a leaf comes into reach, if the press was at most HeldIntoReachSeconds ago and the ant is walking (not riding a
	 *  trail). Off: a cut starts only on a press in reach, as before. Leaf.Tune cut bCutHeldIntoReach 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bCutHeldIntoReach = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut", meta = (ClampMin = "0")) float HeldIntoReachSeconds = 1.f;
	/** O7 follow-up: a refused cut press while a leaf is the target (in reach, or nearly: within NearReachFactor x the reach)
	 *  shakes that leaf's outline and plays a soft tick (cut_refused); nothing when no leaf is near. Leaf.Tune cut
	 *  bCutRefusedFeedback 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bCutRefusedFeedback = true;
	/** O7 follow-up: the target outline tells in reach from not yet: pulsing only when a press would start a cut, a steady
	 *  faint outline on the nearest leaf within NearReachFactor x the reach. Off: the pulsing outline in reach only, as
	 *  before. Leaf.Tune cut bCutTargetOutline 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bCutTargetOutline = true;
	/** "Nearly in reach": a leaf within this many times the cut reach (FCutTuning::Reach) of the mouth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut", meta = (ClampMin = "1")) float NearReachFactor = 2.f;
	/** W1 (Game Off, "the big one is yours to carry"): the red part of the cut arc is a choice, not a mistake. A line's piece
	 *  size is the scout's or the mark's (the largest size safe in any gust), whichever is smaller, so recruits never copy a
	 *  too-big piece; a scout's piece over the mark is a prize, worth PrizeMultiplier times its value at the nest however it
	 *  gets there (a pale rim on the piece, "x2" on the carry read-out); a prize the player carries starts its line once the
	 *  scout has come HandLineStartCm of route toward the nest; a laden player's ride (hold F) goes toward the nest. Off: all
	 *  as before. Leaf.Tune cut bHandCarry 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bHandCarry = true;
	/** W1: a prize piece's value at the nest, times its normal value. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut", meta = (ClampMin = "1")) float PrizeMultiplier = 2.f;
	/** W1: how far (cm of the route home) the player's laden scout comes toward the nest from the cut before its prize
	 *  piece's line starts (the recruits do not wait for the whole descent). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut", meta = (ClampMin = "0")) float HandLineStartCm = 500.f;
	/** W1 follow-up (overseer, 29 Nov; HUD only): carrying a prize, the prompt line names the ride home beside sending it
	 *  ("{Send}: send home (a gust may take it)   Hold {Follow}: ride the trail yourself", the ride part while a trail toward
	 *  the nest is in reach), and in every gust warning or gust a prize carrier walking or riding on red bark (exposure at or
	 *  over the HUD's exposed band) gets "Grip! {Grip}" as the hint queue's first danger line. Off: the HUD as before.
	 *  Leaf.Tune cut bPrizeCarryPrompts 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cut") bool bPrizeCarryPrompts = true;
};

/** Day structure numbers. */
USTRUCT(BlueprintType)
struct FDayTuning
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") int32 WorkersPerDay = 3;
	/** Path sample spacing (cm): half an ant length. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float PathSpacing = 10.f;
	/** Recording by turn (Game Off, the third Codex re-review of P2): a worker's trail also gets a point wherever the bark
	 *  under it has turned more than RecordTurnDegrees since the last point (at least 1 cm on), not only every PathSpacing,
	 *  so no recorded step spans a thin twig. (Circling a 4 cm twig, points 10 cm apart can lie on opposite sides of it, and
	 *  a recruit following that step can be put through it.) And a recorded step that would come within 0.25 cm of the wood
	 *  is laid in pieces with their middles projected onto the bark (AAntPawn::AppendSteppedPoints): the recording samples
	 *  once a frame, so a long frame, or a fast ride, can carry the ant round a thin twig between two samples. Off: a
	 *  point every PathSpacing only, as before. Not part of short routes: every trail is recorded this way.
	 *  Leaf.Tune day bRecordTurns 0|1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bRecordTurns = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float RecordTurnDegrees = 30.f;
	/** How close the ant must be to a trail to ride it (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float RideReach = 60.f;
	/** Short routes (P2, Game Off): a new line's route and a scout's walk home leave out the loops and dead-end side trips
	 *  of the scout's walk (ATrailNetwork::BuildShortRoute), keeping the side of the trunk or bough it took; the line's
	 *  trail shows the short route and the wandering stays faint. Off: only loops closer than 35 cm are skipped, as before.
	 *  Leaf.Tune day bShortLines 0|1: read when a day starts (ADayDirector::AreShortLinesOn), so a change takes effect the
	 *  next day; a day never mixes the two. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bShortLines = true;
	/** Short routes: the longest straight step over bark the scout did not walk (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float ShortcutReach = 150.f;
	/** Short routes: a straight step is only taken where the walk between its two ends is at least this many times longer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float ShortcutDetour = 2.f;
	/** The first time a later scout (not the day's first) stands at the nest with a trail in reach, the ride prompt
	 *  shows large, once per save (P6, 28 Nov). False: the ride prompt always shows at its usual size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bBigRidePrompt = true;
	/** O4 (owner's playtest, 28 Nov): the Tab / LB icon and "shift" beside the worker pips whenever the cycle key would
	 *  switch ants (ADayDirector::CanCycleWorker), and once per save, the first time it does away from the nest, the large
	 *  prompt "{Cycle}: shift to another ant". False: neither. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bShiftHints = true;
	/** U1 (owner, 28 Nov: "nobody's gonna read that"): the wind panel, top right, is icons and at most one short line:
	 *  the gauge and its arrow, an icon row (exposure, the bird with where it watches, a fly icon per swarm with its
	 *  trail's swatch) and "Bird diving!" or "Flies ahead" only while urgent. The text HUD (Leaf.HudIcons 0) keeps short
	 *  words, one per row. False: the panel as before (sentences per row). Display only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bLeanWindPanel = true;
	/** U1 round 2 (overseer, 28 Nov): nothing said twice on screen. The wind panel's urgent line only while the prompt line
	 *  shows something else; no knot hint while the ant is inside the knot; trail rows as swatch, bar and Home/Lost; no
	 *  "next milestone at N" under the colony bar; the worker row as number and icon (icon HUD); no "empty" beside the
	 *  carry read-out's faint leaf (icon HUD); panel icons at least 24 screen px. False: all as before. Display only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bLeanPanels = true;
	/** F4 (owner's playtest, 29 Nov: "the short text we had before was fine ... we just can't put paragraphs of text in
	 *  there"): with bLeanWindPanel on, the wind panel is one short state line per topic beside the lean panel's icons:
	 *  "Wind: calm" over the gauge; "Sheltered" / "Partly exposed" / "Exposed" / "In a knot, safe"; on bird days
	 *  "Bird: circling" / "Bird: diving!" / "Bird: away"; the flies' line (bPanelFlyLine). No urgent line; the wind map's
	 *  reminder only with bPanelMapHint. Both HUDs (Leaf.HudIcons). False: the lean panel (icons and the urgent line).
	 *  Display only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bPanelShortLines = true;
	/** F4: with bPanelShortLines, one line while a swarm is out, naming its trail by colour: "Flies: pink trail" (two
	 *  swarms: "Flies: pink, violet trails"), with the clinging icon and dimmed while a gust holds them down. False: no
	 *  flies line in the panel. Display only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bPanelFlyLine = true;
	/** Owner, 30 Nov ("put the hold tab back"; the F4 cut removed it by mistake): with bPanelShortLines, a quiet last line
	 *  "Hold {Cycle}: wind map" (the Tab / LB prompt icon, muted, the short lines' text size), as the panel before U1 had
	 *  it: in play only, while the wind map is not held; the map's legend takes its place while it is. Below the wind,
	 *  spot, bird and flies lines, which keep their places. False: no reminder line. Display only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bPanelMapHint = true;
	/** U1 (owner, 28 Nov: the nest is "kinda hard to find sometimes" on the way down): a nest icon at the screen edge
	 *  toward the entrance, no distance, while the controlled ant carries a leaf piece or walks home after a fall, and is
	 *  within NestPointerRange of the nest (straight line) or on the ground or a root. With the nest on screen the icon
	 *  sits over the entrance for NestPointerOnScreenSeconds, then fades out over NestPointerFadeSeconds. Display only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bNestPointer = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float NestPointerRange = 4000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float NestPointerOnScreenSeconds = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float NestPointerFadeSeconds = 0.6f;
	/** U1, the nest found in the world (docs/briefs/u1-nest-findability.md): every trail keeps full strength within
	 *  NestTrailKeep (cm) of the nest whatever the distance fade from the ant says, so the trails visibly converge on the
	 *  entrance, and the entrance's dark opening and the rim's pale dug soil get more contrast against the clearing.
	 *  Published to MPC_View (NestPos, NestTrailKeep, NestContrast) by AAntCamera::PublishView; M_Trail, M_TrailSmoke and
	 *  M_NestSoil read them (main builds those from the brief). False: both as before. Display only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bNestFindable = true;
	/** U1 round 2: a thin file of three ants walking between the mound and the trunk's foot all day, on the worn path when
	 *  it is on (Colony/NestFile.cpp). Display only: no collision, nothing in the walking field or the colony. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bNestFile = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float NestTrailKeep = 1000.f;
	/** D (voters' first five minutes, 28 Nov): one large prompt at a time. The top-centre hints (goals, bird, flies,
	 *  puffballs, knot, route amber and tint) and the large ride and shift prompts go through a queue in the HUD: danger
	 *  first (the bird's dive, a gust with a knot near), then warnings (the bird is out, flies), then the action in reach
	 *  (large ride, large shift), then the day's goals, then tips. Danger and warnings interrupt lower kinds; nothing starts while a worker's banner shows; each kind waits its gap after the last large
	 *  prompt ended. A one-time hint is marked seen when it is shown, not when it was due. False: each hint draws on its
	 *  own as before (several can stack). Leaf.Tune day bHintQueue 0|1 takes effect at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bHintQueue = true;
	/** F6 (owner's playtest, 29 Nov: "none of these words are intuitive to me to where I know what to do with it until i
	 *  actually encounter one in the world"): the first time a shelter knot is clearly on screen in calm weather (within
	 *  KnotSightRange of the controlled ant, inside the view, its hollow facing the camera at least KnotSightFacing, no wood
	 *  between the camera and the hollow, for KnotSightHold seconds), the hint "A knot in the bark. An ant inside is safe
	 *  from wind and the bird." (hint queue, in reach, 9 s), once per save (ULeaflineSaveGame::bKnotSightSeen); never in a
	 *  gust warning, a gust or a bird dive, and not started while the ant stands in a knot. The gust knot hints show only
	 *  while a knot is on screen by the same test (no hold), not merely within 8 m, and count as the first sight. False: no
	 *  first-sight hint, and the gust knot hint as before (due as a warning starts with a knot within 8 m). Display only.
	 *  Leaf.Tune day bKnotFirstSight False. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bKnotFirstSight = true;
	/** F7 (owner's playtest 29 Nov: "the tab hint is way oversized"): every bottom-centre prompt (the usual prompt line, the
	 *  large ride and shift prompts, the harvest's help line) is drawn at one size, PromptHeight design px (1080p, scaled
	 *  by window height like the panels); the large prompts keep the accent colour and take the usual line's place.
	 *  Urgent prompts ("Grip!") are UrgentPromptScale times that. False: the large prompts at the hero size (40), the
	 *  rest at the panel line size (20), as before. Display only; Leaf.Tune day bPromptSizeMatch False, at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bPromptSizeMatch = true;
	/** F7: the bottom prompts' text height (1080p design px): the panel lines are 20, the day title 30. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float PromptHeight = 24.f;
	/** F7: urgent prompts ("Grip!") at this many times PromptHeight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float UrgentPromptScale = 1.3f;
	/** F6: how near the controlled ant a knot must be (cm) to count as on screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float KnotSightRange = 600.f;
	/** F6: how long (s) a knot must stay on screen before the first-sight hint is due. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float KnotSightHold = 1.f;
	/** F6: the least cosine between the knot's normal and the line to the camera (0.15: about 9 degrees off the bark; edge-on
	 *  the hollow is a thin slit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float KnotSightFacing = 0.15f;
	/** The queue's gaps (s) after the last large prompt ended: tips (amber, tint, puffballs, the bird's "where it watches"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float HintGapTip = 8.f;
	/** The day's goals (climb, ride). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float HintGapGoal = 5.f;
	/** The action in reach (the large ride and shift prompts). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float HintGapReach = 3.f;
	/** With the queue, the flies' hint shows this long (s) instead of all the time a swarm is out on a hint day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float FliesHintSeconds = 10.f;
	/** O6 (owner's playtest, 28 Nov): in the harvest and the walk-home fast-forward the cycle key steps through the ants
	 *  still out (scouts walking home, then one recruit per live line) before the trail views; a scout reached this way
	 *  can be taken over (bShiftToReturning). False: the old cycle (the nest and the trails only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bHarvestCycleAnts = true;
	/** Ground distance from the nest that counts as home (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float NestRadius = 220.f;
	/** Sun pitch (degrees below horizon) for the first and last shift of a day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float SunPitchMorning = -22.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float SunPitchNoon = -58.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float SunPitchEvening = -14.f;
	/** Tree shape for the day: -1 by day (day 1 classic, then spreading, spire, leaning in turn), 0..3 to force one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") int32 TreeShapeOverride = -1;
	/** Lowest leafy branch on day 1 and its rise per day (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float LeafyHeightDay1 = 2000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float LeafyHeightPerDay = 700.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") int32 BaseSeed = 1112;
	/** The line: recruits follow scouts' lines and strip their patches. Off: no recruits, no harvest, no Brood row, and
	 *  the smaller "by hand" milestones. Leaf.Recruits 0|1 toggles it while playing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bRecruits = true;
	/** One tree per colony stage (docs/briefs/one-tree.md): the tree and its bites are kept from day to day and the colony
	 *  moves at the second and third milestones. Off: a new tree every day with the rising leafy height, as before.
	 *  Leaf.OneTree 0|1 toggles it (from the next day). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bOneTree = true;
	/** When the last scout heads home and no recruits have trips, its walk home plays at the harvest's speed and can be
	 *  skipped (playtest: "fast-forward for 'worker x heads home'"). Off: it walks home at normal speed, as before. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bFastForwardHome = true;
	/** Shift to any scout that is out (Game Off P1): a scout walking home on its own can be taken over (see bShiftWalksOn
	 *  for when), and Q sends it on from where it stands (also without a piece, as it was already on its way home). When the
	 *  bird dives at a scout nobody controls, a prompt offers the shift and the cycle key goes straight to that scout, with
	 *  a quick camera glide. Recruits are never controlled. An ant left behind stands still, as before. Off: the cycle key
	 *  only follows a returning scout with the camera while it walks on, as before. On since its acceptance test passed
	 *  (Leaf.ShiftTest, 27 Nov; auto20 unchanged). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bShiftToReturning = true;
	/** With bShiftToReturning: shifting to a scout walking home only looks at it, and it walks on by itself (the cycle key
	 *  is also used just to look). The first movement input, a drop or a cut (an empty ant) makes it the player's until Q;
	 *  a grip holds it where it stands while held and, if it was never moved, it walks on when let go. While it walks by
	 *  itself the prompt reads "Worker N is walking home. Move to take over." Off: the shift takes it over at once, as in the
	 *  first version (27 Nov). Overseer's change to the brief, 27 Nov. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") bool bShiftWalksOn = true;
	/** Leaf richness against height (FTreeParams::RichnessHeightScale, from the next tree growth; Leaf.Tune day
	 *  RichnessHeightScale): 0 the linear curve over the crown, as before 15 Nov. 40 (m), the default since the owner's
	 *  decision of 15 Nov: the lowest leaves
	 *  stay about as they are (x1.0-1.2 on tree 1), a layer or two up is worth about 1.5x (45 m) and 1.8x (65 m), high
	 *  leaves 2-2.5x, so a line laid higher pays (playtest, 14 Nov). With recruits from day 1 it goes with the one-tree
	 *  milestones 20 / 190 / 335 (Game/Upgrades.cpp; docs/economy.md, variant B). Leaf.ReloadColony regrows the saved tree
	 *  with a new value. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float RichnessHeightScale = 40.f;
	/** One tree on: fractional rise of the wind's peak force per day on the same tree. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") float GustPerDayOnTree = 0.06f;
	/** One tree on: the trees in order; the last repeats. Shapes go old giant, spreading giant, tall spire, leaning elder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day") TArray<FStageTuning> Stages = {
		FStageTuning(1.0f, 2000.f, 1.0f, 1.0f, 12.f, 5500.f),
		FStageTuning(1.4f, 2600.f, 1.3f, 1.2f, 8.f, 4500.f),
		FStageTuning(1.15f, 3200.f, 1.6f, 1.4f, 8.f, 4500.f),
	};
};

/**
 * The colony grows (Game Off L6): the nest shows the colony's progress. Visual only: nothing here has collision or
 * changes the walking field, the mound mesh or the day flow. The mound itself is never scaled (SM_Nest matches the
 * walking field only at its authored size); growth is what is added on and around it: dug-soil pellets and spoil heaps
 * round the far rim, a second and third small spoil mound beside it at milestones 1 and 2, leaf scraps at the entrance,
 * and ants idling at the entrance (one plus one per Brood level). Anything taller than about a centimetre stays out of
 * the clearing ants cross between the nest and the trunk (the arc within ClearAngle of the trunk direction). The nest
 * screen draws a fungus garden chamber behind the upgrade list that fills as the haul rises toward the next milestone.
 * Leaf.Tune nest bGrow 0|1 or Leaf.NestGrowth 0|1. Off by default until the owner has seen the shots.
 */
USTRUCT(BlueprintType)
struct FNestGrowthTuning
{
	GENERATED_BODY()

	/** The switch for both the mound's growth and the nest screen's fungus chamber. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") bool bGrow = true;
	/** The fungus chamber on the nest screen (with bGrow). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") bool bFungusChamber = true;
	/** F5, the nest screen art "Chamber walls" (Codex, UI/NestArt.cpp, with bGrow): the soil backdrop, the card's soil-edge
	 *  frame, the garden filling in the right wall and a chamber per milestone reached, instead of the drawn chamber above
	 *  and the card's skin panel. Leaf.Tune nest bNestScreenArt2 False shows today's screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") bool bNestScreenArt2 = true;
	/** On the nest screen: each milestone already reached shows as a small full chamber beside the main one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") bool bReachedChambers = true;
	/** Half-angle (degrees) of the clearing on the trunk side of the nest: nothing taller than TallHeight is put inside it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") float ClearAngle = 100.f;
	/** Flat things (pellets, scraps) keep out of a narrower lane straight toward the trunk (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") float FlatClearAngle = 40.f;
	/** What counts as tall (cm): heaps, the extra mounds and the idle ants. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") float TallHeight = 1.f;
	/** Pellets, spoil heaps and leaf scraps at milestones 0, 1, 2 and 3 (the first N of one fixed scatter, so each
	 *  stage keeps the last one's and adds to it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") TArray<int32> Pellets = { 0, 90, 180, 300 };
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") TArray<int32> Heaps = { 0, 6, 12, 20 };
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") TArray<int32> Scraps = { 0, 8, 16, 28 };
	/** The second and third spoil mounds (reach and height, cm), from milestone 1 and 2; both 1.25 times at milestone 3.
	 *  Each is five to seven overlapping low domes under dug pellets, the middle one half the reach across. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") FVector2D SecondMound = FVector2D(46.f, 6.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") FVector2D ThirdMound = FVector2D(40.f, 5.f);
	/** Idle ants at the entrance: IdleAntsBase plus one per Brood level, at most IdleAntsMax. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") int32 IdleAntsBase = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") int32 IdleAntsMax = 9;
	/** Shots only: -1 the colony's Brood level; 0..6 shows the idle ants for that level instead (Leaf.Buy works only
	 *  between days). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest") int32 BroodOverride = -1;
};

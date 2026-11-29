#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BirdSystem.generated.h"

class ATreeActor;
class AWindSystem;
class ADayDirector;
class ALineSystem;
class AAntPawn;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class ABirdSystem;
struct FColonyLine;

/** The bird has picked its target and starts its dive, or turns to a dropped piece mid-dive (Ant null for a piece).
 *  Broadcast from the fixed sim step (ABirdSystem::Advance): a handler may read anything but must change nothing in the
 *  sim directly (requests such as ABirdSystem::DropPiece are fine; they are taken at the next step). SecondsToPass is sim
 *  time to the pass. For P1's "the bird is after Worker 2" prompt and P3's vignette. */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnBirdTargetPicked, ABirdSystem* /*Bird*/, AAntPawn* /*Ant*/, float /*SecondsToPass*/);

UENUM()
enum class EBirdState : uint8
{
	Off,      // not today, the shift is over, or the switch is off
	Circling, // gliding on the upwind side, looking for a target
	Diving,   // called; comes in from upwind at its target (WarnSeconds)
	Away      // out of sight after a pass (or gone for the day when its swoops are used up)
};

/** The bird's numbers (docs/briefs/bird.md). Schedule values are sim seconds. Look values move the visible bird, and the
 *  size and clearances (BirdScale, PassHeight, PieceClearance, ApproachDistance) also set the way-in check, so changing
 *  them changes how often a dive breaks off. */
USTRUCT(BlueprintType)
struct FBirdTuning
{
	GENERATED_BODY()

	/** The whole feature (Leaf.Bird). Off: no bird, no schedule, no HUD line, no hint, no drop action. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bBird = true;
	/** Tier 2, dropped pieces as bait (Leaf.Bait). First to cut. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Switch") bool bBait = true;

	/** With recruits off the bird first comes on this day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") int32 FirstBirdDay = 3;
	/** With recruits on (a new colony has two from day 1): the first day the bird can come, if the pool is above zero.
	 *  Day 1 stays calm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") int32 FirstBirdDayRecruits = 2;
	/** 2, not the brief's starting 3: with 3 the end card came a day later in twenty AutoPlay days (hold240 holdgrip, 14 Nov). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") int32 MaxSwoopsPerDay = 2;
	/** Swoops on the first bird day (of the session; nothing is saved). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") int32 FirstDaySwoops = 1;
	/** Circling time before it looks for a target, and the seeded jitter on it (fraction, +-). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float SwoopInterval = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float SwoopJitter = 0.3f;
	/** No target: it looks again after this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float LookAgain = 4.f;
	/** From the call to the pass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float WarnSeconds = 2.5f;
	/** From the call to the pass when the target is an unattended scout (not a recruit, not the ant the player controls),
	 *  so a player who shifts to it (P1) has time to drop the piece or reach cover. Fixed at the dive's start; the commit
	 *  window (CommitSeconds before the pass) is the same. The overseer sets it (27 Nov: 4.0; WarnSeconds gives the old
	 *  timing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float WarnSecondsUnattended = 4.0f;
	/** In the last this many seconds before the pass the bird is committed: a piece dropped then does not turn it (the
	 *  piece stays on the bark as bait for its next look). Earlier drops turn it toward the piece. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float CommitSeconds = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float AwaySeconds = 30.f;
	/** Away after taking a dropped piece. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float BaitAwaySeconds = 45.f;
	/** Other laden ants this close to the target (cm) face the same test at the pass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float HitRadius = 120.f;
	/** 0..1: how much the bird prefers the player's own laden ant (if it is on exposed bark with a clear way in). It ranks by
	 *  exposure plus this, so 1 = always the player when eligible, 0 = the most exposed ant whoever it is. Dropped pieces
	 *  still come first. A scout the player only watches on its way home is not the player's own (IsPlayersOwn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") float PlayerPreference = 1.f;
	/** Most ants knocked off in one pass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Schedule") int32 MaxHitsPerSwoop = 2;

	/** P4, the bird hunts where the colony worked (Leaf.Tune bird bHuntOldLines): it watches the boughs of yesterday's lines
	 *  (saved at day end) and of today's once they are laid, one group of them per swoop, and circles beside that group.
	 *  Its target is a laden ant in that area; ants elsewhere are picked only while no laden ant is in the area at all.
	 *  With no lines to watch (a new tree, a day after no lines) it hunts the whole crown, as with the switch off. On since
	 *  27 Nov (auto20hold: haul +0.3 %, 12 pieces knocked off as with it off, every day ended, no rescue). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt") bool bHuntOldLines = true;
	/** P4b (28 Nov, Leaf.Tune bird bHuntFollowsLaden): with bHuntOldLines, the bird picks its group of watched boughs where
	 *  the laden ants are: at the circle's start and again at every look, each watched bough is weighted by the laden ants
	 *  on it (its bark and twigs, or the stretch of its limb between the trunk and the bough, which its ants walk home
	 *  along), and only groups holding a laden ant the bird can reach (exposed, a clear way in) are chosen. When no group
	 *  holds one, that look hunts the whole crown at once instead of waiting LookAgain over empty boughs. Cover, the dive,
	 *  the swoop limit and the timings are unchanged. Off: one group per swoop, weighted by lines (before 28 Nov). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt") bool bHuntFollowsLaden = true;
	/** An ant this close (cm) to the bark of a watched bough or one of its twigs is in the bird's area. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt") float HuntAreaMargin = 500.f;
	/** Watched boughs whose middles lie within this distance (cm) of the swoop's focus bough form one area. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt") float HuntGroupRadius = 2000.f;
	/** The circle stands out from the trunk beyond the area, leaning this much toward upwind (0 straight out; the dive
	 *  still comes in along its own clear corridor). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt") float HuntCircleUpwind = 0.35f;
	/** The HUD's bird line: the watched boughs count as around the controlled ant within this height (cm), else below or
	 *  above it; "this bough" when the ant is in the watched area (HuntAreaMargin of their bark). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt") float HuntBandAround = 600.f;
	/** P4, cover (Leaf.Tune bird bDiveFromAbove): the bird comes down to its pass, never up from below. Ways in less than
	 *  MinDiveAngle degrees above the horizon are raised to it (same compass direction) before the wood check, so bark that
	 *  faces down more than about 81 - MinDiveAngle degrees (a way in must leave the bark at 81 degrees or less) is covered
	 *  by its own branch, as is any ant whose raised way in runs into wood. Off: any way in that leaves the bark, also from
	 *  below, as before 27 Nov. On since 27 Nov with the rest of P4 (the overseer); 40 is the smallest angle in the
	 *  Leaf.BirdCover sweep with no bark facing down reachable. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt") bool bDiveFromAbove = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt") float MinDiveAngle = 40.f;
	/** Review fix (28 Nov, Leaf.Tune bird bCoverAtPass): one cover rule wherever the bird decides. An ant or a dropped piece
	 *  can be hit only if the bird's way in reaches the bark where it is now, by the test that picks targets
	 *  (IsWayInClear): at the pick, at every re-check during the dive, at the pass for the target and for each neighbour
	 *  within HitRadius, and before the bird turns to a piece dropped mid-dive. Off: the re-check tests only the old
	 *  corridor, the pass only exposure and grip, and a dropped piece turns the bird however it lies (before 28 Nov). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt") bool bCoverAtPass = true;
	/** Review fix (28 Nov, Leaf.Tune bird bWideApproach): when none of the usual ways in is clear, try a few more headings
	 *  inside the allowed cone (30 and 60 degrees either side, three elevations), so a limb overhead that blocks the one
	 *  heading left on bark facing straight upwind does not hide an ant all shift. Off: the usual six only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hunt") bool bWideApproach = true;

	/** Game Off N2, the puffball (Leaf.Tune bird bPuffball): the Puffballs row at the nest (one level) and, once bought,
	 *  PuffballsMin..PuffballsMax puffballs each bird day on the upper side of boughs the colony has not cut on, from the
	 *  tree seed and the day (their own stream). The controlled ant bursts one by walking into it or with the cut button
	 *  beside it: the bird breaks off whatever it is doing and leaves for the rest of the day; with flies on, swarms within
	 *  PuffballFlyRadius scatter. Recruits and returning scouts walk round them and never burst them. Off: the row is
	 *  hidden and nothing grows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") bool bPuffball = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") int32 PuffballsMin = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") int32 PuffballsMax = 3;
	/** Diameter (cm), drawn per puffball between these (overseer, 28 Nov: about 24; the brief's 10 to 15 was too small to
	 *  find). The owner's to tune. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballDiameterMin = 24.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballDiameterMax = 32.f;
	/** The body's height over its diameter (a slightly squashed sphere), and the short foot under it over the diameter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballSquash = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballFoot = 0.18f;
	/** The burst prompt and the cut button reach this far (cm, from the ant to the puffball's foot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballReach = 70.f;
	/** Walking into one: the ant comes within its radius plus this (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballContact = 8.f;
	/** The upper side of a bough: the bark's normal points at least this far up (z of the unit normal). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballMinUp = 0.6f;
	/** Only where the bough is at least this thick (radius, cm), and this far (cm) plus the puffball's diameter from leaf
	 *  stalks and other branches (20: at 40 a puffball over 30 cm found no spot in the band). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballMinBoughRadius = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballClear = 20.f;
	/** Only on boughs whose middle lies from 5 m under the lowest leaf the colony can still cut to this far (cm) above it,
	 *  where its scouts go (the crown reaches a few hundred metres up). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballBandHeight = 3000.f;
	/** Recruits and returning scouts walk round one (display only), passing this far (cm) beyond its radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballWalkRound = 9.f;
	/** With flies on (N3): swarms within this distance (cm) of a burst scatter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballFlyRadius = 600.f;
	/** The spore cloud: how long it lasts (s), and how fast it drifts downwind (cm/s in still air, plus per unit of wind). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float SporeSeconds = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float SporeDrift = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float SporeDriftWind = 160.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") int32 SporePuffs = 36;
	/** Colours (linear vertex colour). The puffball is lit: about half a pale real albedo, since in sun with the scene's
	 *  exposure 0.66 drew pure white. The spores are unlit like the wind cues, so they stay low. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") FLinearColor PuffballColor = FLinearColor(0.33f, 0.30f, 0.23f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") FLinearColor PuffballTopColor = FLinearColor(0.27f, 0.23f, 0.16f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") FLinearColor PuffballPoreColor = FLinearColor(0.03f, 0.022f, 0.014f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") FLinearColor PuffballSpentColor = FLinearColor(0.13f, 0.105f, 0.07f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") FLinearColor SporeColor = FLinearColor(0.05f, 0.042f, 0.026f, 0.7f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PopVolume = 0.9f;
	/** The wind map (hold Tab): a ring round each whole puffball within its reach, like the knots' ring, in this cream
	 *  (vertex colour on the map's unlit material, so low values), from PuffballMapRingInner to Outer times the diameter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") FLinearColor PuffballMapColor = FLinearColor(0.62f, 0.55f, 0.38f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballMapRingInner = 0.62f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballMapRingOuter = 0.9f;
	/** O3 (owner, 28 Nov: "no idea where puffballs are"), Leaf.Tune bird bPuffballNearWork: puffballs grow where players
	 *  go. On the upper side of limbs and branches within PuffballBaseReach of where the branch leaves the trunk or its
	 *  parent, in the height band the colony works (from yesterday's trails' far ends, else the colony's cuts on this tree,
	 *  else the old band; PuffballWorkBelow under to PuffballWorkAbove over it), and one within PuffballNearTrail of
	 *  yesterday's trail bark (never closer than PuffballTrailMin). No trail at dawn: one fewer grows then, and one more
	 *  near today's first line once it is laid. Off: the old rule (uncut boughs, 20 to 75 % along them). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") bool bPuffballNearWork = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballBaseReach = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballWorkBelow = 500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballWorkAbove = 1500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballNearTrail = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballTrailMin = 100.f;
	/** Puffballs of one day at least this far (cm) apart. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float PuffballSpacing = 800.f;
	/** O3, Leaf.Tune bird bPuffballMotes: a thin column of pale spore motes drifting up and downwind from each whole
	 *  puffball (camera-facing quads like the wind specks): MoteCount per puffball, each rising MoteRise (cm) and drifting
	 *  MoteDrift plus MoteDriftWind times the wind's strength downwind over MoteSeconds; never under MotePixels on screen;
	 *  full out to MoteFull, gone at MoteFar (cm from the camera). Unlit (M_Exposure), so the colour stays low. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") bool bPuffballMotes = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") int32 MoteCount = 30;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float MoteSeconds = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float MoteRise = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float MoteDrift = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float MoteDriftWind = 140.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float MoteSize = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float MotePixels = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float MoteFull = 3000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") float MoteFar = 4500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") FLinearColor MoteColor = FLinearColor(0.15f, 0.14f, 0.105f, 0.9f);
	/** O3, Leaf.Tune bird bPuffballPointer: while the bird is out, a cream puffball icon at the screen edge pointing to the
	 *  nearest whole puffball with its distance (on the puffball itself when it is on screen), and "Puffball 14 m" in the
	 *  bird's row of the wind panel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Puffball") bool bPuffballPointer = true;
	/** N2c, puffballs you can see (the overseer, 29 Nov). Leaf.Tune bird bPuffballInSight: a spot counts by the metres of
	 *  yesterday's or today's trail within PuffSightRange that see it in a straight line (from PuffSightEye over the trail
	 *  bark; wood thinner than PuffSightTwig in radius does not hide it); the near-work rules stay, the best seen first. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") bool bPuffballInSight = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float PuffSightRange = 2500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float PuffSightTwig = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float PuffSightEye = 100.f;
	/** Trail points for the sight test, this far apart (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float PuffSightStep = 150.f;
	/** The choice weighs each metre of trail that sees a spot by its distance: full from PuffSightFar, a quarter close by
	 *  (so one that reads from along the trail beats one seen only from beside it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float PuffSightFar = 1200.f;
	/** The requirement (overseer, 29 Nov): a trail point within this (cm) sees the spot. The sunward tilt is tried first;
	 *  if no trail point within it sees the spot, the top is turned toward the trail stretch instead, and only then is the
	 *  leaf clearance halved (bPuffballInSight). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float PuffSightClose = 1500.f;
	/** N2c second pass (the overseer, 29 Nov: tucked into the crotch where the branch leaves the trunk, wood surrounds
	 *  them). Leaf.Tune bird bPuffballOutOnBranch: the spot lies on the branch top from PuffballOutBeyondSkirt past the end
	 *  of the junction's skirt (the fillet zone, FilletOuter round FilletCenter; where there is none, past the parent's
	 *  wood) to PuffballOutReach out along the branch, in place of PuffballBaseReach from the base. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") bool bPuffballOutOnBranch = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float PuffballOutBeyondSkirt = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float PuffballOutReach = 800.f;
	/** Leaf.Tune bird bPuffballSunSide: on the sunward flank of the branch top (tilted PuffSunTilt degrees toward the noon
	 *  sun), and among equally seen spots one with a clear line to the sun first (a shaded one counts PuffShadeWeight). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") bool bPuffballSunSide = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float PuffSunTilt = 35.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float PuffShadeWeight = 0.6f;
	/** Leaf.Tune bird bPuffballBreath: every BreathPeriodMin..Max s a whole puffball lets out a few large soft pale puffs
	 *  from its pore (BreathPuffs), rising BreathRise and drifting downwind over BreathSeconds. Display only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") bool bPuffballBreath = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathPeriodMin = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathPeriodMax = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathSeconds = 3.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") int32 BreathPuffs = 5;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathRise = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathDrift = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathDriftWind = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathSize0 = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathSize1 = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") FLinearColor BreathColor = FLinearColor(0.42f, 0.39f, 0.31f, 0.85f);
	/** Leaf.Tune bird bPuffballBreathSound: a very soft "pff" (puffball_breath) at the puffball with each breath, full within
	 *  BreathHearInner and gone by BreathHearRange (under the wind). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") bool bPuffballBreathSound = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathVolume = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathHearInner = 200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffSeen") float BreathHearRange = 1200.f;
	/** Game Off N2b, the puff shot (Leaf.Tune bird bPuffShot): a puffball is ammunition. The controlled ant with no piece
	 *  picks one up with the cut button and carries it overhead (weightless); holding the cut button aims (a dotted arc
	 *  and a landing ring, time slowed to PuffAimSlowdown), letting go fires it on a ballistic arc (PuffLaunchSpeed,
	 *  PuffGravity, PuffAimLift above the camera's forward). It bursts at the bird's body (within PuffHitRadius), on
	 *  wood, the ground or its range end (PuffRange, PuffMaxSeconds). A hit startles the bird: a dive ends, it stays away
	 *  PuffAwaySeconds (twice that in the dive's last CommitSeconds), no swoop used. Swarms within PuffFlyRadius scatter.
	 *  Replaces the walk-in burst and "gone for the day"; off: the old N2 rule. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") bool bPuffShot = true;
	/** F2 (owner, 29 Nov: "whatever happened to the slowmo idea"): aiming slows the world to PuffAimSlowTime, eased in
	 *  and out over PuffAimEaseSeconds of real time, with the sound pitched to PuffAimPitch and the view narrowed by
	 *  PuffAimFovPull; the look stays at full speed. The slow time lasts at most PuffAimSlowMaxSeconds of real time per
	 *  aim, then eases back while the aim goes on. Off: N2b's instant PuffAimSlowdown, nothing else. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") bool bPuffAimSlow = true;
	/** F2: while aiming, {Cancel} (right mouse, the pad's B) puts the puffball back in the carry without firing; the pad's
	 *  B drops nothing then. Off: N2b (B drops the pod while aiming). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") bool bPuffAimCancel = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffAimSlowTime = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffAimEaseSeconds = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffAimSlowMaxSeconds = 4.f;
	/** The sound's pitch at the full slow (1: none), and how many degrees the view narrows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffAimPitch = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffAimFovPull = 6.f;
	/** cm/s; with PuffGravity a 45 degree shot from flat lands 35 m out, about 31 m at the circling bird's height (4 m up): the circle sits 21 to 44 m from the ant (pushed out from the crown), so only its near pass is in reach. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffLaunchSpeed = 1850.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffGravity = 980.f;
	/** Degrees the launch tilts up from the camera's forward (the follow camera looks down at the ant). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffAimLift = 12.f;
	/** The range end: horizontal cm from the launch, or flight seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffRange = 4000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffMaxSeconds = 4.f;
	/** The burst reaches the bird's body within this (cm; the bird is drawn 4 m wide). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffHitRadius = 300.f;
	/** Sim seconds the startled bird stays away (twice in the dive's last CommitSeconds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffAwaySeconds = 90.f;
	/** Time dilation while aiming (1: none). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffAimSlowdown = 0.6f;
	/** The landing ring snaps onto the bird when the arc passes within this (display only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffSnapRadius = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffFlyRadius = 400.f;
	/** The proximity pointer shows only within this of the controlled ant (and while the bird circles or dives). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffPointerRange = 3000.f;
	/** The follow camera's boom while aiming (1: no pull-out). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PuffAimBoomScale = 1.35f;
	/** The carried pod: its foot this far over the ant's back (cm), drawn at PodScale of the puffball it was. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PodCarryHeight = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float PodScale = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float LaunchVolume = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") float AlarmVolume = 0.95f;
	/** Tests only (the last-second shot): a dive never breaks off on its re-check of the way in, so it always reaches its
	 *  pass. Off in play. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PuffShot") bool bTestNoBreakOff = false;

	/** Size of the visible bird: SM_Bird as imported (real size, 1 m wingspan, 62 cm long) times this; the placeholder is
	 *  sized like it. 5: a 5 m wingspan, about 25 times life size like the ants. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float BirdScale = 4.f;
	/** Gap between the bark and the bird's underside at the pass (cm); it also stays PieceClearance above the carried piece. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float PassHeight = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float PieceClearance = 30.f;
	/** Circle: radius, how far upwind of the followed ant its centre starts (pushed out until clear of wood), how far above
	 *  the ant it flies, lowest height (cm). 2500 / 800 keep it about 17 to 33 m from the player: 80 to 150 px wide at 1280. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float CircleRadius = 800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float CircleDistance = 2500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float CircleAbove = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float MinCircleHeight = 1500.f;
	/** Air kept between the circling bird and any branch (cm; leaves stick out about 200 cm from their twigs). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ClearMargin = 450.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float GlideSpeed = 900.f;
	/** Straight run in toward the target's bark, and the climb away after the pass (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ApproachDistance = 1800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ExitDistance = 2400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ExitSeconds = 1.6f;
	/** After the exit it flies off and is hidden after this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float LeaveSeconds = 4.f;
	/** Wing beats per second while flapping (FlapPhase on M_Bird). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float FlapHz = 3.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") FLinearColor PlaceholderColor = FLinearColor(0.05f, 0.045f, 0.04f);

	/** No part of the visible bird comes nearer the camera than this (cm): it is pushed off the bark, or sideways. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float CameraClearance = 100.f;
	/** While a dive targets the player's ant, the follow camera turns toward a point this far from the ant to the bird
	 *  (0 the ant, 1 the bird), eased in over NudgeIn seconds from the call and out over NudgeOut after the pass. The
	 *  player's own look input fades it out for that dive. NudgeMax 0 turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float NudgeBlend = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float NudgeMax = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float NudgeIn = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float NudgeOut = 1.f;
	/** The nudged view keeps the ant within this fraction of half the vertical field of view (2 or more: no limit; then
	 *  the bird comes into frame mid-dive but the ant can leave it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float NudgeKeepAnt = 1.1f;
	/** The follow camera's boom eases out to this multiple during the nudge (its wood handling may still shorten it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float NudgeBoomScale = 1.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float CallVolume = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") float PassVolume = 0.8f;
};

/** What a pass did to one ant. Covered: the bird's way in does not reach its bark (bCoverAtPass). */
enum class EBirdOutcome : uint8 { Knocked, Held, Missed, Gone, Covered };

/** A piece dropped on the bark (tier 2). */
struct FBirdBait
{
	FVector Pos = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	float Diameter = 50.f;
	float Exposure = 0.f;
	TWeakObjectPtr<UStaticMeshComponent> Mesh;
};

/**
 * The bird (docs/briefs/bird.md). Its schedule, choice of target and the hit run in ALineSystem's fixed sim steps
 * (Advance), seeded from the tree seed and the day, on its own random stream; only during the Shift. The visible bird in
 * Tick only follows that schedule. A hit goes through AAntPawn::BlowOff with the bird as the cause.
 */
UCLASS()
class ANTTREEGAME_API ABirdSystem : public AActor
{
	GENERATED_BODY()

public:
	ABirdSystem();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bird")
	FBirdTuning Tuning;

	void Init(ATreeActor* InTree, AWindSystem* InWind, ADayDirector* InDirector, ALineSystem* InLines);

	/** New day (ALineSystem::StartDay): today's plan from the day, the tree seed, the recruit switch and the pool. */
	void StartDay(int32 InDay, int32 InSeed, bool bInRecruitsOn, int32 InPool);
	/** One fixed sim step (ALineSystem::StepAnts). Runs only while the director is in the Shift. */
	void Advance(float Dt);

	/** Leaf.Bird / Leaf.Bait. Turning the bird on mid-day starts today's schedule from now. */
	void SetBirdOn(bool bOn);
	void SetBaitOn(bool bOn);
	bool IsBirdOn() const { return Tuning.bBird; }
	bool IsBaitOn() const { return Tuning.bBird && Tuning.bBait; }
	/** Leaf.BirdNow: at the next fixed step, look for a target and dive (ignores the schedule; counts as one of the day's
	 *  swoops, but also works when they are used up). */
	void DiveNow();
	/** Leaf.BirdInfo. */
	void LogInfo() const;

	/** Tier 2: the drop action. The piece is put down at the next fixed step (if still allowed then). False if not allowed now. */
	bool DropPiece(AAntPawn* Ant);
	/** The drop prompt and action: bait on, the bird circling or diving, the ant carrying and in a state that can drop. */
	bool CanDrop(const AAntPawn* Ant) const;

	EBirdState GetState() const { return State; }
	/** Circling or diving today (what the HUD line shows). */
	bool IsPresent() const { return bActiveToday && (State == EBirdState::Circling || State == EBirdState::Diving); }
	bool IsDiving() const { return bActiveToday && State == EBirdState::Diving; }
	bool IsDivingAt(const AAntPawn* Ant) const;
	/** The ant the current dive is at (null when not diving, or diving at a dropped piece). Read-only; the shift prompt. */
	const AAntPawn* GetDiveTarget() const { return IsDiving() && TargetBait == INDEX_NONE ? Target.Get() : nullptr; }
	bool IsActiveToday() const { return bActiveToday; }
	/** The first bird day (from the day and the pool: FirstBirdDay with recruits off; with recruits on, day
	 *  FirstBirdDayRecruits, and any later day the pool is still the smallest on the Brood ladder): FirstDaySwoops, and the
	 *  hint. */
	bool IsFirstBirdDay() const { return bActiveToday && bFirstBirdDay; }
	/** Today can have the bird at all: recruits on, the pool above zero and FirstBirdDayRecruits reached; recruits off,
	 *  FirstBirdDay reached. */
	bool IsEligibleDay() const;
	/** The hint: on the first bird day, and also on the first bird day of this game session (display only: a save that is
	 *  past its first bird day still sees the hint once; the swoop budget does not change). */
	bool ShouldShowHint() const { return IsPresent() && (bFirstBirdDay || bHintDay); }
	/** Today is the first bird day, or the first bird day of this game session (the hints' day; display only). */
	bool IsHintDay() const { return bActiveToday && (bFirstBirdDay || bHintDay); }
	/** Where the watched group is for an ant at AntPos (the HUD's bird line while it circles, for the controlled ant):
	 *  0 this bough (the ant is in the watched area), 1 below it, 2 around it (within HuntBandAround in height), 3 above
	 *  it; -1 without an area. */
	int32 GetHuntBandFor(const FVector& AntPos) const;
	/** Leaf.BirdArea goto: a spot on the focus bough's bark (its middle sample, on top) and the bough's direction. */
	bool GetFocusBoughSpot(FVector& OutPos, FVector& OutAlong) const;
	/** Pieces the bird knocked off today (all ants), and how many of those were recruits' (they also count as recruit losses). */
	int32 GetPiecesTaken() const { return PiecesTaken; }
	int32 GetRecruitPiecesTaken() const { return RecruitPiecesTaken; }
	int32 GetSwoops() const { return Swoops; }
	/** The follow camera's nudge (AAntCamera): call once a frame for the controlled ant. Returns the blend weight (0 none)
	 *  and the point to turn toward. bPlayerLook: the player moved the camera this frame (the nudge then fades out). */
	float GetCameraNudge(const AAntPawn* Ant, float Dt, bool bPlayerLook, FVector& OutLookAt);
	/** Where the visible bird is drawn (debug: Leaf.BirdInfo aim). */
	FVector GetVisiblePosition() const { return VisPos; }

	/** See FOnBirdTargetPicked. GetDiveTarget (above) reads the same target. */
	FOnBirdTargetPicked OnTargetPicked;
	/** Sim seconds from the call to the pass of the current dive (WarnSeconds, or WarnSecondsUnattended at an unattended
	 *  scout), fixed at the dive's start. */
	float GetDiveWarn() const { return DiveWarn; }

	/** bHuntOldLines: the bird watches an area today (switch on and some line's bough to watch). */
	bool HasHuntArea() const { return Tuning.bHuntOldLines && AreaBranches.Num() > 0 && !bWholeCrownLook; }
	/** The middle of the watched area (valid with HasHuntArea). */
	FVector GetHuntAreaMid() const { return AreaMid; }
	/** P lies in the watched area (within HuntAreaMargin of a watched bough or its twigs). False without an area. */
	bool IsInHuntArea(const FVector& P) const;
	/** The first-bird-day hint may say "It watches where the colony cut yesterday": the switch is on and yesterday's lines
	 *  left boughs to watch. */
	bool WatchesYesterday() const { return Tuning.bHuntOldLines && NumYesterdayBoughs > 0; }
	/** The bough (level 2 branch) a branch belongs to: itself for a bough, the parent for a twig; INDEX_NONE otherwise. */
	static int32 BoughOf(const ATreeActor* Tree, int32 Branch);
	/** Each line's bough (the bough of the leaf its scout cut, which its patch shares), one entry per line; lines with no
	 *  bough are left out. Saved at day end for the next day's bird. */
	static void LineBoughs(const ATreeActor* Tree, const TArray<FColonyLine>& InLines, TArray<int32>& Out);
	/** Leaf.BirdArea: the watched boughs, the focus group, and every laden ant in or out of the area. */
	void LogHunt() const;
	/** Leaf.BirdPick: every laden ant the bird could pick now (exposure, the player's own or not, rank, way in) and the
	 *  target it would choose (ChooseTarget, no dive). */
	void LogTargetChoice() const;
	/** Leaf.BirdCover survey: sample bark points on the trunk, limbs and boughs and log, by which way the bark faces, how
	 *  many the bird could pick (exposed, with a clear way in) and from which side it would come. Same checks as the
	 *  schedule (GetExposure, FindApproach); changes nothing. */
	void LogCoverSurvey(int32 Samples, int32 InSeed) const;
	/** Leaf.BirdCover try: the Index-th sampled bark point of a kind ("under", "flank", "lee", "windward", "top") on a
	 *  bough or twig ("lee" and "windward": the trunk), with its normal and the branch direction. False if none was found. */
	bool FindCoverSpot(const FString& Kind, int32 Index, int32 InSeed, FVector& OutPos, FVector& OutNormal, FVector& OutAlong) const;
	/** The cover rule's tests (Leaf.BirdCover round|neighbour|baitunder): the Index-th bough or twig spot where the windward
	 *  side (exposed, with a way in) and the windward underside 100 cm or less away (exposed, so exposure alone would let
	 *  the bird hit it) differ: the side's way in still has a clear corridor from the underside's pass point (the old
	 *  re-check passes) but does not reach the underside's bark (the cover rule fails). Logs both. */
	bool FindRoundSpots(int32 Index, int32 InSeed, FVector& OutSide, FVector& OutSideN, FVector& OutUnder, FVector& OutUnderN, FVector& OutAlong) const;

	// Puffballs (Game Off N2; World/BirdPuffballs.cpp).
	/** The Puffballs row shows and puffballs can grow: the bird and Leaf.Tune bird bPuffball are on. */
	bool ArePuffballsOn() const { return Tuning.bBird && Tuning.bPuffball; }
	/** The puffball the cut button would burst for this ant now; INDEX_NONE if none is in reach or the ant cannot burst
	 *  one (only the controlled ant, walking, riding or gripping; never a recruit or a scout walking home). */
	int32 GetPuffballInReach(const AAntPawn* Ant) const;
	/** The cut button beside a puffball: the burst is taken at the next fixed step. False if none is in reach. */
	bool RequestBurst(AAntPawn* Ant);
	/** The bird left for the rest of today after a puffball burst (the HUD's "gone for the day"). */
	bool IsGoneForDay() const { return bActiveToday && bGoneForDay; }
	/** Today a puffball sent the bird away (the recap's line; until the next day starts). */
	bool LeftAfterPuffball() const { return bGoneForDay; }
	int32 NumPuffballs() const { return Puffballs.Num(); }
	/** Changes whenever today's puffballs change (grown, cleared, one burst): the wind map rebuilds its rings. */
	int32 GetPuffballVersion() const { return (PuffSetSerial * 64 + (PodSerial & 63)) * 4096 + PuffBurstSerial; }
	/** The wind map's ring round puffball Index (inner and outer edge, laid on the bark when it grew); false for a burst one
	 *  or an invalid index. */
	bool GetPuffballRing(int32 Index, const TArray<FVector>*& OutInner, const TArray<FVector>*& OutOuter, FVector& OutNormal) const;
	/** The day-start hint ("Puffballs are out on the uncut boughs..."): whole puffballs today and the bird not gone yet. */
	bool ShouldShowPuffballHint() const { return ArePuffballsOn() && NumWhole() > 0 && !bGoneForDay; }
	/** Leaf.Puffballs grow: grow today's puffballs again by the day's rule (bForce: also without the level or a bird day). */
	void DebugGrowPuffballs(bool bForce);
	/** Leaf.PuffballBurst: burst puffball Index at the next fixed step, as if the controlled ant had (state tests). */
	void DebugBurst(int32 Index);
	/** Leaf.PuffballOnLine: one more puffball (tests) right on line LineNumber's route, Metres from the nest along it, so
	 *  its recruits and returning scout pass it (they walk round it and never burst it). */
	void DebugPlaceOnLine(int32 LineNumber, float Metres);
	/** A puffball's foot, bark normal, the bough's direction there, diameter and whether it has burst. False if none. */
	bool GetPuffball(int32 Index, FVector& OutPos, FVector& OutNormal, FVector& OutAlong, float& OutDiameter, bool& bOutBurst) const;
	/** N2c, Leaf.PuffBreath: puffball Index breathes now (display). */
	void DebugBreathNow(int32 Index);
	/** N2c: the metres of the given trail points (within PuffSightRange, PuffSightStep apart) that see point P. */
	float SeenFrom(const TArray<FVector>& Eyes, const FVector& P, float* OutNearest = nullptr, float* OutWeighted = nullptr, const TArray<int32>* NearLeaves = nullptr) const;
	/** N2c: the straight line from Eye sees P (wood thinner than PuffSightTwig does not hide it, the last 1.5 m any wood
	 *  does, and none of NearLeaves' blades crosses it). */
	bool LineSees(const FVector& Eye, const FVector& P, const TArray<int32>* NearLeaves) const;
	/** N2c: the leaves on Branch and its twigs within 4 m of Q (the ones that can hide a puffball on it). */
	void LeavesNear(int32 Branch, const FVector& Q, TArray<int32>& Out) const;
	int32 GetPuffballBough(int32 Index) const { return Puffballs.IsValidIndex(Index) ? Puffballs[Index].Bough : INDEX_NONE; }
	/** Leaf.Puffballs: today's puffballs, where, and how far from the controlled ant. */
	void LogPuffballs() const;
	/** O3: the pointer and the wind panel's "Puffball 14 m" show: the switch, the bird out today (not gone, swoops left)
	 *  and a whole puffball. */
	bool ShouldPointToPuffball() const;
	/** O3: the nearest whole puffball to From (its top, where the motes leave); false if none. */
	bool GetNearestWholePuffball(const FVector& From, FVector& OutTop, float& OutDistance) const;
	bool ArePuffballsNearWork() const { return Tuning.bPuffballNearWork; }

	// The puff shot (Game Off N2b; World/BirdPuffShot.cpp).
	bool IsPuffShotOn() const { return ArePuffballsOn() && Tuning.bPuffShot; }
	/** The ant holding today's pod (any ant: the player may shift away and back), or null. */
	AAntPawn* GetPodCarrier() const { return PodIndex != INDEX_NONE ? PodCarrier.Get() : nullptr; }
	bool HasPod(const AAntPawn* Ant) const { return Ant && PodCarrier.Get() == Ant && PodIndex != INDEX_NONE; }
	/** The puffball the cut button would pick up for this ant now (no piece, not cutting, nobody holding a pod), or
	 *  INDEX_NONE. */
	int32 GetPickInReach(const AAntPawn* Ant) const;
	/** The cut button beside a whole puffball with no piece: picked up at the next fixed step. */
	bool RequestPick(AAntPawn* Ant);
	/** G with a pod: put down where the ant stands (next fixed step). */
	bool RequestDropPod(AAntPawn* Ant);
	/** Releasing the aim: the pod leaves along Dir (a unit vector) at the next fixed step. */
	bool RequestFire(AAntPawn* Ant, const FVector& Dir);
	/** The launch direction for a camera forward (tilted up by PuffAimLift); DebugAimDir instead while it is set. */
	FVector AimDirFor(const FVector& CameraForward) const;
	/** Tests (Leaf.PodAim bird): the aim a tracking player would hold, set every frame of the hold; the HUD's arc and the
	 *  release read it in place of the camera (the follow camera does not hold a set direction). Cleared by the shot. */
	FVector DebugAimDir = FVector::ZeroVector;
	/** Where the pod leaves the ant (over its back). */
	FVector PodLaunchPos(const AAntPawn* Ant) const;
	/** How a shot ends. */
	enum class EPodEnd : uint8 { Bird, Wood, Ground, Range };
	/** The flight the sim would fly from Start with velocity Vel, in its fixed steps, against the bird where it is drawn
	 *  now (it does not lead the bird): points along it, the end, the bark normal there and why. bOutSnap: the arc
	 *  passes within PuffSnapRadius of the bird (the ring snaps onto it). */
	EPodEnd PredictShot(const FVector& Start, const FVector& Vel, TArray<FVector>* OutPoints, FVector& OutEnd, FVector& OutNormal, bool& bOutSnap) const;
	/** A launch direction from Ant that reaches the bird (bLead: where it will be when the pod gets there; else where it
	 *  is drawn now), on the low arc; false if out of reach. */
	bool SolveShotAtBird(const AAntPawn* Ant, bool bLead, FVector& OutDir, float* OutTime = nullptr) const;
	/** During a dive: sim seconds since the call and the dive's length (tests time the last-second shot). */
	bool GetDiveClock(float& OutElapsed, float& OutWarn) const
	{
		if (!IsDiving()) return false;
		OutElapsed = (float)StateTime;
		OutWarn = DiveWarn;
		return true;
	}
	/** The low-arc launch direction from From to Target; false if out of reach. */
	bool SolveShotAt(const FVector& From, const FVector& To, FVector& OutDir, float* OutTime = nullptr) const;
	/** The ant holds a pod and an arc from it reaches the bird now without wood in the way (the prompt's "Fire at it"). */
	bool HasClearShot(const AAntPawn* Ant) const;
	/** Display: the controller aims (time slowed, camera eased out, arc drawn). */
	void SetAiming(AAntPawn* Ant, bool bAim, const TCHAR* Why = nullptr);
	/** F2: the slow time is on or easing (bPuffAimSlow); 0..1 how far in (smoothed). */
	bool IsAimSlowActive() const { return bAimSlowActive; }
	float GetAimSlowAmount() const;
	/** F2: the sound's global pitch the slow time last set (1 when not slowed). */
	float GetAimPitch() const { return AimPitchSet; }
	/** F2: degrees the follow camera's view narrows now (0 when not slowed). */
	float GetAimFovPull() const { return bAimSlowActive ? FMath::Max(Tuning.PuffAimFovPull, 0.f) * GetAimSlowAmount() : 0.f; }
	/** F2: puts the aimed pod back in the carry (no shot); logs the pod and the bird. */
	void CancelAim(AAntPawn* Ant, const TCHAR* How);
	/** F2: back to full speed at once (a menu or pause, the world ending). */
	void EndAimSlowNow(const TCHAR* Why);
	bool IsAiming(const AAntPawn* Ant) const { return bAimingNow && Ant && AimAnt.Get() == Ant; }
	/** The follow camera's boom multiplier for this ant (eased; 1 when not aiming). */
	float GetAimBoomScale(const AAntPawn* Ant, float Dt);
	/** Times the bird was scared off today, a counter that bumps at each scare (the HUD's message), and whether the last
	 *  one came in a dive's last CommitSeconds. */
	int32 GetScaredCount() const { return ScaredCount; }
	int32 GetScareSerial() const { return ScareSerial; }
	bool WasLastScareLate() const { return bLastScareLate; }
	/** The bird is away after a puff shot (until it circles again). */
	bool IsScaredAway() const { return bActiveToday && bScaredAway; }
	/** The bird's drawn body while it is out (circling or diving, drawn). */
	bool GetBirdBody(FVector& OutPos) const;
	bool IsPodFlying() const { return bPodFlying; }
	/** Leaf.PodInfo. */
	void LogPod() const;

	static ABirdSystem* Get(const UObject* WorldContext);

private:
	void EnterCircling(bool bFromAway);
	void StartDive(AAntPawn* Ant, int32 BaitIndex);
	void Pass();
	/** The way in to the pass is blocked by wood (the target moved round a branch): the bird breaks off, a miss. */
	void BreakOff();
	/** Requests from the console and the drop button, taken at the start of a fixed step. */
	void ConsumeRequests(bool bShift);
	void DoDiveNow();
	void DoDrop(AAntPawn* Ant);
	/** The pass point and the approach corridor toward it (sim): chosen at the dive's start, checked as the target moves. */
	void ChooseApproach();
	bool IsCorridorClear(const FVector& PassPoint, const FVector& Dir) const;
	/** The cover rule's one test for a way in Dir to bark at T (normal N), pulling up Gap out: the bark faces it (it leaves
	 *  the bark at 81 degrees or less from the normal), it comes from at least MinDiveAngle above the horizon with
	 *  bDiveFromAbove, and its corridor from the pass point is clear of wood. */
	bool IsWayInClear(const FVector& T, const FVector& N, float Gap, const FVector& Dir) const;
	/** sin(MinDiveAngle). */
	float MinDiveZ() const;
	FVector PassPoint() const;
	EBirdOutcome TestAnt(AAntPawn* Ant, float& OutExposure);
	/** Laden ants a gust could blow off, scouts by roster index then recruits by pool index (a fixed order). */
	void GatherLaden(TArray<AAntPawn*>& Out) const;
	/** Best target now: exposed bait first (tier 2), else the most exposed laden ant (bHuntOldLines: of those in the watched
	 *  area while any laden ant is in it). False if none. OutInArea: laden ants in the area (0 without one). */
	bool ChooseTarget(AAntPawn*& OutAnt, int32& OutBait, float& OutExposure, int32& OutLaden, int32& OutInArea) const;
	void GoOff(const TCHAR* Why);
	void ClearBaits();
	/** bHuntOldLines: bring the watched boughs up to date with today's lines (cheap when nothing changed). */
	void RefreshHunt();
	/** Pick the group of watched boughs the bird circles beside (seeded, weighted by lines), and build its area. */
	void ChooseHuntFocus(const TCHAR* Why);
	/** bHuntFollowsLaden: choose the focus by the laden ants on the watched boughs (see the switch). bAtLook: a look for a
	 *  target, where no reachable laden ant in any group means the whole crown for this look; otherwise (the circle's
	 *  start) no laden ant in any group falls back to ChooseHuntFocus by lines. Draws from Rand only when it picks. */
	void ChooseFocusByLaden(bool bAtLook, const TCHAR* Why);
	/** P is on watched bough HuntBoughs[HuntIndex]: within HuntAreaMargin of its bark or its twigs, or (bRoute) of its limb between the trunk
	 *  and the bough. */
	bool IsOnHuntBough(int32 HuntIndex, const FVector& P, bool bRoute) const;
	void BuildHuntArea();
	/** One watched bough's entry (adds it, or counts one more line on it). */
	void AddHuntBough(int32 Bough, bool bToday);
	bool InShift() const;
	/** The ant is the player's own for the bird: controlled, and not a scout the player only watches on its way home
	 *  (ADayDirector::IsWatchingReturning). PlayerPreference and the unattended scout's warning read this. */
	bool IsPlayersOwn(const AAntPawn* A) const;
	/** "worker 1 (yours)", "worker 2 (watched on its way home)", "recruit 4". */
	FString Describe(const AAntPawn* Ant) const;
	void PlaySound(const TCHAR* Name, const TCHAR* Fallback, float Volume, const FVector& At) const;

	// Visible bird.
	void UpdateVisual(float Dt);
	/** The circle round a point out from Anchor along Dir (upwind of the followed ant, or out beyond the watched area),
	 *  clear of wood. */
	void ComputeCircle(const FVector& Anchor, const FVector& Dir);
	/** What the circle is centred on now: the watched area (bHuntOldLines), else the followed ant on the upwind side. False
	 *  (OutAnchor untouched) with neither. */
	bool CircleAnchorNow(FVector& OutAnchor, FVector& OutDir) const;
	void BeginVisualDive();
	/** The visible dive's curve at time T of the dive (its state time): position, and velocity (cm/s) and progress 0..1 if
	 *  asked. For the current target and approach; display only. */
	FVector DiveCurveAt(double T, FVector* OutVel = nullptr, float* OutS = nullptr) const;
	void BeginVisualExit();
	void UpdateExitTangent(const FVector& Normal);
	FVector TargetSurfacePos(FVector* OutNormal = nullptr) const;
	float BirdHalfSpan() const;
	/** From the bird's origin (the shoulder line) down to its belly, at the current scale. */
	float BirdBelow() const;
	/** How far a wing tip falls below the shoulder line at full flap (cm, at the current scale). */
	float BirdTipFall() const;
	/** Pull-up distance from the bark at a target: PassHeight, and clear of the tallest piece carried nearby. */
	float PassGapAt(const FVector& At, bool bBait) const;
	/** The first clear way in to a pass over T (normal N); false if there is none. */
	bool FindApproach(const FVector& T, const FVector& N, float Gap, FVector& OutDir) const;
	void SetVisible(bool bVisible);

	// Puffballs (sim; World/BirdPuffballs.cpp).
	struct FPuffball
	{
		FVector Pos = FVector::ZeroVector;      // its foot on the bark
		FVector Normal = FVector::UpVector;     // the bark's normal there
		FVector Along = FVector::ForwardVector; // the bough's direction there (look)
		float Diameter = 12.f;
		int32 Bough = INDEX_NONE;
		float Look = 0.f;                       // 0..1, per puffball (shape and colour wobble)
		TArray<FVector> RingIn, RingOut;        // the wind map's ring, on the bark (GrowPuffballs)
		bool bBurst = false;
		float VisBurst = -1.f;                  // visible: seconds since its burst was shown; < 0 whole
		float BaseDist = -1.f;                  // O3: cm along the branch from where it leaves its parent (< 0 unknown)
		float TrailDist = -1.f;                 // O3: cm to the nearest trail bark when it grew (< 0 no trail)
		float Seen = -1.f;                      // N2c: metres of trail that see it when it grew (< 0 not tested)
		bool bLit = true;                       // N2c: a clear line to the noon sun when it grew
		float BreathShift = 0.f;                // N2c (display): seconds added to its breath clock (Leaf.PuffBreath)
		bool bCarried = false;                  // N2b: an ant holds it (not drawn on the bark)
		bool bFired = false;                    // N2b: fired and spent (nothing left on the bark)
	};
	struct FSpore
	{
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;
		float Age = 0.f, Life = 3.f, Size0 = 3.f, Size1 = 30.f, Shade = 1.f, Alpha = 1.f;
	};
	/** Today's puffballs (StartDay): none without the level, the switch, or a bird day (bForce: regardless). */
	void GrowPuffballs(bool bForce);
	/** One fixed step: the cut button's request and the controlled ant walking into one (Shift only). */
	void AdvancePuffballs();
	void BurstPuffball(int32 Index, const AAntPawn* By, const TCHAR* How);
	/** The burst sends the bird away for the day, whatever its state. */
	void LeaveForDay(int32 Puffball);
	bool CanBurst(const AAntPawn* Ant) const;
	/** The ant is on the puffball's side of the wood (bark facing the same way, within 100 degrees); with bCheckWood also
	 *  no wood on the straight line between them (the cut button's 70 cm reach). */
	bool IsSameSide(const FVector& AntPos, const FVector& AntN, int32 Index, bool bCheckWood) const;
	int32 PuffballLevel() const;
	/** Hands the whole puffballs to the walk-round (World/PuffballAvoid.h). */
	void PublishPuffballs() const;
	void UpdatePuffballVisual(float Dt);
	void BuildPuffballMesh();
	void UpdateSpores(float Dt);
	/** O3: the placement near the colony's work (bPuffballNearWork). Grows up to Count from Trail (points on trail bark)
	 *  in the band the work heights give; bLate: today's first line, every one must be near Trail. */
	void GrowNearWork(int32 Count, const TArray<FVector>& Trail, const TArray<double>& WorkZ, FRandomStream& R, bool bLate);
	/** O3: the spore motes over the whole puffballs (SporeMesh section 1). */
	void UpdateMotes();
	/** N2c: the breath of the whole puffballs (SporeMesh section 2) and its sound. */
	void UpdateBreaths();
	/** O3 (test log, day end): along today's line routes, how often the nearest whole puffball lies behind wood (the trunk or a branch). */
	void LogPuffballSides() const;
	/** The top of puffball P (its pore). */
	FVector PuffTop(const FPuffball& P) const;
	/** Whole on the bark: not burst, carried or fired. */
	static bool IsWhole(const FPuffball& P) { return !P.bBurst && !P.bCarried && !P.bFired; }
	int32 NumWhole() const;
	/** The puffball's mesh (foot at P.Pos, along its axis) appended to the arrays (BuildPuffballMesh and the pod). */
	void AppendPuffballShape(const FPuffball& P, float Collapse, TArray<FVector>& V, TArray<int32>& Tri, TArray<FVector>& Nrm, TArray<FLinearColor>& Col) const;
	/** A cloud of spores out of Pore along Ax (the visible burst; SporeRand seeded with StreamSeed). */
	void SpawnSporeCloud(const FVector& Pore, const FVector& Ax, float Scale, int32 StreamSeed);
	// N2b (World/BirdPuffShot.cpp).
	void AdvancePuffShot(float Dt);
	void PutPodDown(const FVector& Pos, const FVector& Normal, const FVector& Along, const TCHAR* Why);
	void BurstPod(const FVector& At, EPodEnd Why);
	void ScareBird();
	void ResetPuffShot();
	void UpdatePodVisual(float Dt);
	FVector PredictBirdPos(float Ahead) const;
	/** One fixed step of a pod's flight from P0 to P1 (T s in, launched at Start): does it end, how, where, the bark's
	 *  normal there. Shared by the flight and the aim's preview so both end alike. */
	bool PodStepEnds(const FVector& P0, const FVector& P1, float T, const FVector& Start, bool bHaveBird, const FVector& BirdAt,
		EPodEnd& OutWhy, FVector& OutAt, FVector& OutNormal) const;

	UPROPERTY(VisibleAnywhere, Category = "Bird") TObjectPtr<UStaticMeshComponent> BirdMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BirdMID;
	UPROPERTY() TObjectPtr<UMaterialInterface> BasicMaterial;
	UPROPERTY() TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> CylinderMesh;
	/** Puffballs: every puffball in one section (one draw call), and the spore cloud's soft quads. */
	UPROPERTY(VisibleAnywhere, Category = "Bird") TObjectPtr<UProceduralMeshComponent> PuffballMesh;
	UPROPERTY(VisibleAnywhere, Category = "Bird") TObjectPtr<UProceduralMeshComponent> SporeMesh;
	/** N2b: the carried or flying pod (one puffball shape in local space, moved each frame). */
	UPROPERTY(VisibleAnywhere, Category = "Bird") TObjectPtr<UProceduralMeshComponent> PodMesh;
	UPROPERTY() TObjectPtr<UMaterialInterface> PuffballMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> SporeMaterial;
	UPROPERTY(Transient) TObjectPtr<ATreeActor> Tree;
	UPROPERTY(Transient) TObjectPtr<AWindSystem> Wind;
	UPROPERTY(Transient) TObjectPtr<ADayDirector> Director;
	UPROPERTY(Transient) TObjectPtr<ALineSystem> Lines;

	// Schedule (sim).
	FRandomStream Rand;
	EBirdState State = EBirdState::Off;
	double StateTime = 0.0;
	double NextLook = 0.0;
	double AwayFor = 0.0;
	double Clock = 0.0;
	int32 Day = 1;
	int32 Seed = 0;
	bool bRecruitsOn = true;
	int32 Pool = 0;
	bool bActiveToday = false;
	bool bFirstBirdDay = false;
	/** Display only (ShouldShowHint): today is the first day this game session that the bird hunts. */
	bool bHintDay = false;
	bool bLoggedNoTarget = false;
	int32 SwoopsLeft = 0;
	int32 Swoops = 0;
	int32 PiecesTaken = 0;
	int32 RecruitPiecesTaken = 0;
	int32 Held = 0;
	int32 Missed = 0;
	int32 BaitsTaken = 0;
	bool bDaySummaryLogged = false;
	TWeakObjectPtr<AAntPawn> Target;
	int32 TargetBait = INDEX_NONE;
	FVector TargetLastPos = FVector::ZeroVector;
	FVector TargetLastNormal = FVector::UpVector;
	/** N2b (aim help for the test shots): the dive target's velocity over the last fixed steps (cm/s, eased). */
	FVector TargetVel = FVector::ZeroVector;
	TArray<FBirdBait> Baits;
	bool bHasCallSound = false;
	bool bHasPassSound = false;
	/** Count dives, passes and break-offs, so the visible bird reacts to each once even if several steps run in a frame. */
	int32 DiveSerial = 0;
	int32 PassSerial = 0;
	int32 BreakSerial = 0;
	int32 DiveSteps = 0;
	bool bDiveRequested = false;
	TWeakObjectPtr<AAntPawn> DropRequest;
	/** Sim: how the bird comes in to its pass (from the target's bark out along this), and how far out it pulls up. */
	FVector ApproachDir = FVector::ForwardVector;
	float DiveGap = 80.f;
	/** The current dive's time from the call to the pass (WarnSeconds or WarnSecondsUnattended), set at its start. */
	float DiveWarn = 2.5f;

	// Where it hunts (bHuntOldLines; sim).
	struct FHuntBough
	{
		int32 Bough = INDEX_NONE;
		/** The bough and its twigs. */
		TArray<int32> Branches;
		/** Mean of their centreline samples. */
		FVector Mid = FVector::ZeroVector;
		int32 YesterdayLines = 0;
		int32 TodayLines = 0;
		/** The limb the bough grows from and the last limb sample before the bough (the route stretch from the trunk). */
		int32 Limb = INDEX_NONE;
		int32 LimbEnd = 0;
	};
	TArray<FHuntBough> HuntBoughs;
	/** Yesterday's lines that left a bough to watch (from the save). */
	int32 NumYesterdayBoughs = 0;
	/** Today's lines already counted into HuntBoughs. */
	int32 HuntLinesSeen = 0;
	/** HuntBoughs index of the swoop's focus; INDEX_NONE before one is chosen. */
	int32 HuntFocus = INDEX_NONE;
	/** Branches of the focus group (its boughs and their twigs), their bounds grown by HuntAreaMargin, and its middle. */
	TArray<int32> AreaBranches;
	/** HuntBoughs indices of the focus group (bHuntFollowsLaden: the area includes their route stretches). */
	TArray<int32> AreaBoughs;
	/** bHuntFollowsLaden: the last look found no group with a laden ant it could reach; it hunts the whole crown until the
	 *  next choice. */
	bool bWholeCrownLook = false;
	FBox AreaBox = FBox(ForceInit);
	FVector AreaMid = FVector::ZeroVector;
	/** Today's dives at ants inside the watched area and elsewhere (the day summary). */
	int32 DivesInArea = 0;
	int32 DivesOutside = 0;

	// Puffballs (sim).
	TArray<FPuffball> Puffballs;
	int32 PuffballsBurst = 0;
	/** A puffball burst today sent the bird away; the state it was in then. */
	bool bGoneForDay = false;
	EBirdState GoneFrom = EBirdState::Off;
	int32 BurstRequest = INDEX_NONE;
	bool bBurstByCommand = false;
	TWeakObjectPtr<AAntPawn> BurstRequestBy;
	/** Walking into one: the controlled ant's position at the last check (the path since then is tested). */
	TWeakObjectPtr<const AAntPawn> LastContactAnt;
	FVector LastContactPos = FVector::ZeroVector;
	/** Bumped when today's set changes (grown, cleared) and at each burst, so the visible part follows once. */
	int32 PuffSetSerial = 0;
	int32 PuffBurstSerial = 0;
	// Puffballs (visible).
	int32 VisPuffSetSerial = -1;
	int32 VisPuffBurstSerial = 0;
	TArray<FSpore> Spores;
	FRandomStream SporeRand;
	/** Quads in the spore section as made (it is updated in place while the count stays). */
	int32 SporeQuadCap = 0;
	/** O3: no trail at dawn, so one more puffball grows near today's first line once it is laid. */
	bool bLatePuffballDue = false;
	int32 MoteQuadCap = 0;
	int32 BreathQuadCap = 0;
	/** N2c (display): each puffball's last breath played (its sound once per breath). */
	TArray<int32> BreathSeen;

	// Puff shot (sim).
	TWeakObjectPtr<AAntPawn> PodCarrier;
	int32 PodIndex = INDEX_NONE;
	FVector PodCarrierPos = FVector::ZeroVector;     // its last bark position while not falling (where a lost pod is left)
	FVector PodCarrierNormal = FVector::UpVector;
	FVector PodCarrierAlong = FVector::ForwardVector;
	TWeakObjectPtr<AAntPawn> PickRequestBy;
	int32 PickRequest = INDEX_NONE;
	TWeakObjectPtr<AAntPawn> DropPodRequestBy;
	TWeakObjectPtr<AAntPawn> FireRequestBy;
	FVector FireRequestDir = FVector::ZeroVector;
	bool bPodFlying = false;
	FVector PodPos = FVector::ZeroVector, PodVel = FVector::ZeroVector, PodStart = FVector::ZeroVector;
	float PodTime = 0.f;
	float PodClosest = -1.f;                         // the flight's nearest approach to the bird (log)
	int32 ShotsFired = 0;
	int32 ScaredCount = 0;
	int32 ScareSerial = 0;
	bool bLastScareLate = false;
	bool bScaredAway = false;
	float SimStepDt = 1.f / 120.f;
	/** Bumped when the pod is picked, put down or fired (the bark mesh and the pod's mesh follow), and at each pod burst. */
	int32 PodSerial = 0;
	int32 PodBurstSerial = 0;
	FVector PodBurstPos = FVector::ZeroVector;
	// Puff shot (visible).
	int32 VisPodSerial = 0;
	int32 VisPodMeshSerial = -1;
	bool bVisPodWasFlying = false;
	int32 VisPodBurstSerial = 0;
	int32 VisScareSerial = 0;
	float VisShake = -1.f;
	bool bAimingNow = false;
	TWeakObjectPtr<AAntPawn> AimAnt;
	float AimBoomEase = 0.f;
	float SavedDilation = 1.f;
	// F2: the eased slow time (real seconds).
	void UpdateAimSlow();
	bool bAimSlowActive = false;
	bool bAimSlowCapped = false;
	bool bAimSlowFullLogged = false;
	float AimSlowEase = 0.f;
	float AimPitchSet = 1.f;
	float AimSlowReal = 0.f;
	double AimSlowEaseFrom = 0.0;
	const TCHAR* AimEndWhy = nullptr;

	// Visible bird (real time).
	bool bVisShown = false;
	uint8 VisMode = 0;
	float VisModeTime = 0.f;
	int32 VisDiveSerial = 0;
	int32 VisPassSerial = 0;
	int32 VisBreakSerial = 0;
	float NudgeWeight = 0.f;
	bool bNudgeCancelled = false;
	int32 NudgeDiveSerial = 0;
	TWeakObjectPtr<const AAntPawn> NudgeAnt;
	FVector VisPos = FVector::ZeroVector;
	FVector VisVel = FVector::ZeroVector;
	FQuat VisRot = FQuat::Identity;
	FVector CircleCenter = FVector::ZeroVector;
	float CircleR = 2000.f;
	float CircleHeight = -1.f;
	FVector CircleAnchor = FVector::ZeroVector;
	float CircleAngle = 0.f;
	float CircleCheckTimer = 0.f;
	float CircleSign = 1.f;
	FVector DiveFrom = FVector::ZeroVector;
	FVector DiveFromVel = FVector::ZeroVector;
	FVector DiveCtrl = FVector::ZeroVector;
	double DiveRetargetTime = -1.0; // sim time when the remaining visual curve was rebuilt; -1 for the original dive
	FVector ExitFrom = FVector::ZeroVector;
	FVector ExitDir = FVector::UpVector;
	FVector ExitNormal = FVector::UpVector;
	FVector ExitTangent = FVector::UpVector;
	FVector LeaveDir = FVector::UpVector;
	/** SM_Bird's own box (cm, as imported, without the bounds extension the flap needs); the placeholder's stand-in. */
	FBox ModelBox = FBox(FVector(-36.4f, -49.9f, -9.f), FVector(25.8f, 49.9f, 5.2f));
	float FlapPhase = 0.f;
	float FlapAmount = 0.f;
	bool bPlaceholder = true;
};

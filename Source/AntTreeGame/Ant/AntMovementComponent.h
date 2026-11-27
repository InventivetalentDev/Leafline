#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Colony/ColonyTypes.h"
#include "AntMovementComponent.generated.h"

class ATreeActor;
class FTreeField;

UENUM(BlueprintType)
enum class EAntState : uint8
{
	Walking,
	Cutting,
	Gripping,
	Riding,
	Returning,
	Falling,
	WalkingHome
};

USTRUCT(BlueprintType)
struct FAntMoveTuning
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed") float WalkSpeed = 200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed") float SprintMultiplier = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed") float RideSpeed = 600.f;
	/** Riding speeds up the longer F is held (P6, 28 Nov): from RideSpeed to RideTopSpeed in RideRampSeconds, easing back
	 *  to RideSpeed before a junction (the trail passing from one branch, or the ground, onto another), a bend sharper
	 *  than RideBendDeg and the trail's end. The player's rides only; recruits keep their speed. The camera pulls back
	 *  a little at speed (FAntCameraTuning::RideBoomScale). False: the constant RideSpeed of before (Leaf.RideRamp 0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride") bool bRideRamp = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride") float RideTopSpeed = 1100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride") float RideRampSeconds = 3.f;
	/** Easing back (cm/s^2): from 1100 to 600 takes about 6 m. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride") float RideBrake = 700.f;
	/** Back at RideSpeed this far (cm) before a junction, a sharp bend or the end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride") float RideSlowLead = 100.f;
	/** The speed a ride eases back to before a junction, a fork or a bend (cm/s); 0 or anything under RideSpeed: RideSpeed.
	 *  The trail's end always eases to RideSpeed. 800 since 28 Nov (overseer, after rides on all three stage trees, laden
	 *  and empty, with no snap, projection failure or fall): to a 45 m patch -32% against 600's -18%. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride") float RideJunctionSpeed = 800.f;
	/** A ride also eases before a fork in the scent trails (another trail leaving or joining the one ridden, found from
	 *  the trail network when the ride starts), like a junction. False: branch junctions, bends and the end only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride") bool bRideEaseForks = true;
	/** The trail turning more than this (deg, between the 30 cm before and after a point) eases the ride like a junction; 180: never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ride") float RideBendDeg = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed") float Acceleration = 1200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed") float Deceleration = 1600.f;
	/** Exponential rate at which the body turns to face its velocity (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orientation") float TurnRate = 10.f;
	/** Exponential rate at which the body's up follows the surface normal (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orientation") float UpRate = 14.f;
	/** Height of the ant's origin above the field surface (cm); the mesh's feet are drawn MeshSinkCm below it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float RideHeight = 1.5f;
	/** The ant mesh and the carried piece are drawn this far below the origin (cm), so the feet touch the bark instead of
	 *  hovering RideHeight above it (playtest, 13 Nov). Visual only: RideHeight, the routes and the trail keep theirs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float MeshSinkCm = 1.2f;
	/** Longest move per substep (cm), so thin twigs are never stepped over. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface") float MaxSubstep = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stamina") float StaminaDrain = 0.17f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stamina") float StaminaDrainPerMass = 0.04f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stamina") float StaminaRegen = 0.22f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stamina") float StaminaResumeThreshold = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carry") float SpeedLossPerMass = 0.08f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Carry") float MinCarrySpeedFactor = 0.45f;
	/** Walking on another worker's scent trail is this much faster (riding with F stays faster still). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed") float TrailSpeedMultiplier = 1.7f;
	/** Ground distance from the trunk axis at which the ant is turned back (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bounds") float BoundaryRadius = 7000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bounds") float BoundaryWidth = 800.f;
	/**
	 * Thin branches as a steering wheel: W/S along the branch (away from / toward the camera), A/D round it (clockwise /
	 * anticlockwise as seen from the camera). Which end W heads for is fixed when the stick is first held and kept until
	 * it is let go, so the camera's slow roll cannot change it mid-move. Off: camera-relative with the sideways snap.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Thin branches") bool bSteeringWheel = true;
	/**
	 * 0: screen direction everywhere (owner's choice, 13 Nov). The stick is a direction on screen, read from the camera
	 * when you start pushing and kept (carried along the bark) while you hold it, so the camera is free meanwhile. On
	 * branches it snaps to along or around, whichever is closer. 1: the older steering wheel on branches under
	 * WheelFadeRadius, camera-relative elsewhere.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") int32 ControlStyle = 0;
	/** Screen direction: on thin twigs a diagonal snaps to along or around (no fast corkscrews). False: diagonals go diagonally. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") bool bSnapOnBranches = false;
	/** Screen direction on a branch: how the branch lies on screen is its perspective projection at the ant; this much of
	 *  "away from the camera" is added as up, so a branch pointing straight at the camera still reads as running up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float AxisDepthWeight = 0.25f;
	/** Going round a branch at most this many laps a second (walking along it is not limited); thin twigs only, since
	 *  from about 30 cm radius full speed is under a lap a second anyway. 0: no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float MaxLapsPerSecond = 1.f;
	/** Screen direction: the snap applies fully on wood up to this radius and fades out by SnapFadeRadius (cm). Thicker wood
	 *  keeps the held direction free, so you can steer onto a twig (a snap on limbs turned the ant round curving boughs). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float SnapFullRadius = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float SnapFadeRadius = 60.f;
	/** Screen direction: the stick centred this long (s) counts as a pause, and the next push reads the camera again.
	 *  0.05 since 14 Nov (owner: 0.15 felt like waiting before the controls followed the camera). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float PauseSeconds = 0.05f;
	/** Screen direction: while you hold a direction and turn the camera yourself (mouse or right stick), the held
	 *  direction is read from the camera again every frame, so W follows your look at once; the camera's own roll and
	 *  follow still cannot change it. Off by default (owner's trial, 14 Nov): Leaf.Tune move bHeldFollowsLook True. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") bool bHeldFollowsLook = false;
	/** Screen direction: a jump of the stick direction larger than this (deg, frame to frame) is a new input: the camera is read again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float NewInputAngleDeg = 40.f;
	/** Screen direction: how much "away from the camera" counts as up on screen, besides screen-up itself. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float ScreenDepthWeight = 0.35f;
	/** Screen direction, exact (on by default since 15 Nov): W/A/S/D are the bark directions whose image on
	 *  screen at the ant points exactly up/left/down/right (the perspective projection of the bark's tangent plane,
	 *  inverted), instead of the branch-on-screen rule and the "away counts as up" weights. Where the bark is seen nearly
	 *  edge-on the inverse is unstable, so it blends back to the old rule (see ExactMinFit). On by default since the owner tried it
	 *  (15 Nov); Leaf.Tune move bExactScreenDir False gives the old branch-on-screen rule. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") bool bExactScreenDir = true;
	/** Exact screen direction: the sine of the angle between the exact W and D on the bark (1 = square; a rolled,
	 *  grazing view folds D toward W): the old rule under ExactMinFit, the exact mapping over ExactFullFit, blended. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float ExactMinFit = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float ExactFullFit = 0.8f;
	/** Exact screen direction on bark seen through the wood too (P8, off: the owner decides). Off, that bark keeps the old
	 *  rule, which turns the same way round a branch on both sides, so seen through the wood sideways input (and, from
	 *  below the bark, W/S too) runs the other way on screen; on, the stick goes the way it points on screen there as
	 *  well, but a fresh press behind a twig reverses an orbit. Leaf.Tune move bExactBehind True. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") bool bExactBehind = false;
	/** Low camera (P8 trial, off until the owner says): with the camera nearly in the bark's plane behind the ant, the
	 *  exact mapping gives up (a rolled, grazing view) and its fallback, the old branch-on-screen rule, can send the ant
	 *  the other way from the first frame. With this on, the reading there is the camera's forward and right projected
	 *  onto the bark (W away from the camera along the surface): fully at LowCamFullDeg or less above the bark (and seen
	 *  through the wood), easing back to the usual reading by LowCamEndDeg. Read at the press and held, as everywhere.
	 *  Leaf.Tune move bLowCamProject True. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") bool bLowCamProject = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float LowCamFullDeg = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float LowCamEndDeg = 15.f;
	/** Low camera, seen through the wood (the camera below the bark's plane): there "away along the surface" shows as
	 *  DOWN on screen. Off: the projection anyway (W walks away, the third-person habit). On: the exact reading, also on
	 *  bark facing away (W goes up on screen), where it is well conditioned (fit over LowCamBehindMinFit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") bool bLowCamBehindExact = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float LowCamBehindMinFit = 0.3f;
	/** Junctions (P8, off until the owner has played it): the held stick direction is carried over the bark, and through
	 *  the sharp curve where a branch leaves its parent it comes out turned (back up a limb, up the trunk instead of down,
	 *  round the limb) while the stick still points elsewhere on screen. With this on, when the ant crosses from a branch
	 *  to its parent or a child (junctions of branches from JunctionMinRadius), the held direction turns toward what the
	 *  stick means on screen now (the live camera's exact reading, weighted by how well the bark is seen) for
	 *  JunctionAfterSeconds. Once per junction: it re-arms only away from every junction zone. Open bark is unchanged.
	 *  Leaf.Tune move bJunctionSteer True. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") bool bJunctionSteer = false;
	/** Junction steer: how fast the held direction turns toward the screen reading (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float JunctionFollowRate = 10.f;
	/** Junction steer: how long after the crossing it follows the screen reading (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float JunctionAfterSeconds = 1.f;
	/** Junction steer: it re-arms for the same junction once the ant is this far beyond the junction's zone (the fillet
	 *  zone to FilletOuter, at least 3 base radii and 150 cm) from where it fired (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float JunctionRearmCm = 50.f;
	/** Junction steer: follow only as far as the carried direction disagrees with the reading: not at all within
	 *  JunctionGateFromDeg of it, fully from JunctionGateFullDeg (a carried direction that is already right stays as it is).
	 *  Off by default: measured (P8), it spared 2 of 9 walks the steer made worse but cut its gain from 38 % to 30 %. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") bool bJunctionGate = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float JunctionGateFromDeg = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float JunctionGateFullDeg = 50.f;
	/** Junction steer: the reading after a crossing is exact also on bark seen through the wood (there is no orbit to keep). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") bool bJunctionExactBehind = true;
	/** Junction steer: only junctions of branches at least this thick at the base (cm); twigs leaving boughs are left out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float JunctionMinRadius = 20.f;
	/** Screen direction: another of along / around must fit the held direction this much better (dot) before the snap changes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Controls") float SnapStickiness = 0.15f;
	/** The wheel applies fully on branches up to this radius and fades out by WheelFadeRadius (cm); thicker wood
	 *  (the trunk, over 5 m radius where play happens) stays camera-relative. Was 90 / 200: on limbs of 140 to 220 cm
	 *  the half-faded wheel let camera-relative "right" point into the wood at the far side, and the ant turned back
	 *  along the limb (Leaf.Orbit 12 150). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Thin branches") float WheelFullRadius = 200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Thin branches") float WheelFadeRadius = 320.f;
	/**
	 * Walking seen from behind (playtest: the legs barely read from there). The body sways with the stride: it wags
	 * (yaw) and rocks (roll) once per stride as the two tripods alternate, and bobs twice. Scaled by walking speed;
	 * all zero gives the old rigid body.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait look") float GaitWagDeg = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait look") float GaitRollDeg = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait look") float GaitBobCm = 0.45f;
	/** Distance walked per leg cycle (cm) and the fastest cycle (Hz). Was 14 cm and no cap: 14 cycles a second at a walk
	 *  and 28 sprinting, 2 to 4 frames per cycle at 60 fps, so the legs aliased and looked still. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait look") float GaitStrideCm = 36.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait look") float GaitMaxHz = 7.f;
};

/**
 * Surface walker on the tree's distance field. No physics, no capsule: move tangentially, project back onto the field.
 * Drives both the player's ant and unattended ants; only the source of the wish direction differs.
 */
UCLASS(ClassGroup = (Leafline), meta = (BlueprintSpawnableComponent))
class ANTTREEGAME_API UAntMovementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAntMovementComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	FAntMoveTuning Tuning;

	/** Mass of the carried fragment (0 when empty). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Movement")
	float CarriedMass = 0.f;

	/** Camera-relative move input: X right, Y forward. */
	/** The player turned the camera this frame (mouse or right stick); read by bHeldFollowsLook. */
	void SetPlayerLooking(bool bLooking) { bPlayerLooking = bLooking; }
	void SetMoveInput(const FVector2D& Input, const FVector& CamForward, const FVector& CamUp, const FVector& CamLocation = FVector::ZeroVector);
	void SetSprintInput(bool bSprint) { bSprintInput = bSprint; }
	/** The pawn says whether the ant is on another worker's trail (checked a few times a second). */
	void SetOnTrail(bool bOn) { bOnTrail = bOn; }
	bool IsOnTrail() const { return bOnTrail; }
	bool HasMoveInput() const { return MoveInput.SizeSquared() > 0.04; }

	void TeleportTo(const FVector& Location, const FVector& Facing);
	bool PlaceOnBranch(int32 Branch, float T);

	/**
	 * Follow a recorded path: Riding goes outward (Direction +1) at RideSpeed and ends on any movement input;
	 * Returning replays it backwards (Direction -1) at the laden walking speed. The points are copied. bPlayerRide: the
	 * player holding F (the ride speeds up with bRideRamp, and each ride logs a summary when it ends).
	 */
	void StartFollow(const TArray<FTrailPoint>& Points, int32 StartIndex, int32 Direction, EAntState FollowState, bool bPlayerRide = false);
	/** The ride's speed-up so far: 0 at RideSpeed, 1 at RideTopSpeed; 0 unless riding with the ramp on. */
	float GetRideBoost() const;
	/** The ride's speed now (cm/s; RideSpeed without the ramp). */
	float GetRideSpeedNow() const { return RideSpeedNow; }
	/** Riding with the speed-up (the player's ride with bRideRamp on), at any speed. */
	bool IsRampedRide() const { return State == EAntState::Riding && bRideRampActive; }
	/** The ride's forks: 1 at each followed point where another trail leaves or joins (ATrailNetwork::FindForks). */
	void SetFollowForks(TArray<uint8>&& Forks) { FollowForks = MoveTemp(Forks); }
	/** Where on the followed path (GetFollowPoints) the point followed is: the fraction toward the next point, and the way along it. */
	double GetFollowFrac() const { return FollowFrac; }
	/** Changes with every StartFollow (back-to-back rides within one frame have different serials). */
	int32 GetFollowSerial() const { return FollowSerial; }
	int32 GetFollowDir() const { return FollowDir; }
	/** bRideRamp, unless Leaf.RideRamp overrides it for every ant (-1: no override). */
	bool IsRideRampOn() const;
	static void SetRideRampOverride(int32 Value);
	static int32 GetRideRampOverride();
	/** Leaf.RideLog: the player's rides log speed and look-ahead every 0.25 s (the camera logs its boom and framing). */
	static bool IsRideLogOn();
	/** Test hook (Leaf.TrailRun): walk toward this world direction instead of the stick (zero: off), sprinting if asked. */
	void SetDebugSteer(const FVector& WorldDir, bool bSprint) { DebugSteer = WorldDir; bDebugSprint = bSprint && !WorldDir.IsNearlyZero(); }
	void StopFollow();
	/** Recruits: Riding at this speed instead of RideSpeed (0 = RideSpeed), and Returning at the laden walking speed
	 *  times ReturnScale. */
	void SetFollowSpeed(float RideOverride, float ReturnScale) { FollowRideOverride = RideOverride; FollowReturnScale = ReturnScale; }
	int32 GetFollowIndex() const { return FollowIndex; }
	/** The route being followed (empty when not following). */
	const TArray<FTrailPoint>& GetFollowPoints() const { return FollowPoints; }
	int32 GetFollowCount() const { return FollowPoints.Num(); }
	bool IsFollowFinished() const { return bFollowFinished; }
	/** Times a follower was pinned and stepped onto its route point (diagnostics). */
	int32 GetFollowSnaps() const { return FollowSnaps; }

	/** One movement step of Dt seconds. Ticking calls it with the frame time unless the owner steps it itself. */
	void Step(float Dt, bool bApplyTransform = true);
	/** The owner calls Step (fixed sim steps) instead of the component ticking. */
	void SetExternalStep(bool bExternal) { bExternalStep = bExternal; }
	void ApplyTransformNow() { ApplyTransform(); }
	/** Blown off: a ballistic drop to the ground, then WalkingHome. */
	void StartFall(const FVector& WindDirection);
	/** Where WalkingHome heads, and the trunk to walk around on the way. */
	void SetHomeTarget(const FVector& Nest, const FVector& TrunkBase, float TrunkRadius)
	{
		HomeTarget = Nest;
		HomeTrunkBase = TrunkBase;
		HomeTrunkRadius = TrunkRadius;
	}

	/** True once after a follow reached the end of its path. */
	bool ConsumeFollowFinished()
	{
		const bool bFinished = bFollowFinished;
		bFollowFinished = false;
		return bFinished;
	}

	// ---- Wind push (P3, FWindTuning::bEmptyPush): a separate force term. The walk (Velocity, the wish, the controls) is
	// untouched; while Walking the ant is also carried along the bark by GetWindPush(), which eases toward the target at
	// Rate (1/s). Any other state drops it at once (gripping stops the push), and so does StopWindPush. The pawn sets it
	// every frame. On a branch the drift is held to CounterShare of what full input moves the ant in each direction (along
	// it: the walk; round it: the lap limit, MaxLapsPerSecond), so full input always makes headway; and a frame is cut into
	// enough substeps that the drift never moves the ant more than StepRadius of the branch radius in one. ----
	/** Target drift (cm/s, along the bark; zero for none), and for the input view: exposure, force over hold, wind direction. */
	void SetWindPush(const FVector& Target, float Rate, float Exposure, float ForceRatio, const FVector& WindDirection,
		float CounterShare = 0.f, float StepRadius = 0.f)
	{
		WindPushTarget = Target;
		WindPushRate = Rate;
		WindPushExposure = Exposure;
		WindPushRatio = ForceRatio;
		WindPushDir = WindDirection;
		WindPushCounterShare = CounterShare;
		WindPushStepRadius = StepRadius;
	}
	/** No push on this ant any more (switched away, the switch off, a piece, off the tree): the drift stops at once. */
	void StopWindPush()
	{
		WindPush = FVector::ZeroVector;
		WindPushTarget = FVector::ZeroVector;
		WindPushRatio = 0.f;
	}
	/** The drift added to the walk now (cm/s). */
	const FVector& GetWindPush() const { return WindPush; }

	EAntState GetState() const { return State; }
	void SetState(EAntState NewState);

	const FVector& GetSurfacePosition() const { return Pos; }
	/** The tree this ant walks on (cached; null before the first placement). */
	const ATreeActor* GetTree() const { return Tree.Get(); }
	const FVector& GetSurfaceNormal() const { return SurfaceNormal; }
	const FVector& GetBodyUp() const { return Up; }
	/** Where the ant is drawn: its position and up lifted onto a junction's skirt when one covers it (fillets are looks
	 *  only, the sim walks on the field without them), else the surface position and body up. Set by ApplyTransform. */
	const FVector& GetShownPosition() const { return bShownLifted ? ShownPos : Pos; }
	const FVector& GetShownUp() const { return bShownLifted ? ShownUp : Up; }
	/** The component holding the ant's visuals (meshes and the carried piece): ApplyTransform moves it onto the skirt. */
	void SetShownComponent(USceneComponent* C) { ShownComponent = C; }
	const FVector& GetBodyForward() const { return Forward; }
	const FVector& GetVelocity() const { return Velocity; }
	float GetStamina() const { return Stamina; }
	bool IsSprinting() const { return bSprinting; }
	bool IsSprintLocked() const { return bSprintLocked; }
	int32 GetCurrentBranch() const { return CurrentBranch; }
	double GetLastProjectionError() const { return LastProjError; }
	/** Debug (Leaf.JunctionTest): the held stick direction on the bark now (zero without a snapshot) and the direction a
	 *  fresh press of the same stick would give now from the live camera; unit vectors, or zero without stick input. */
	void GetWishDebug(FVector& OutHeld, FVector& OutFresh) const;
	/** Debug: the junction zone weight the junction steer used this frame (0 outside every zone, or with the switch off). */
	float GetJunctionWeightDebug() const { return JunctionWeightUsed; }

private:
	const FTreeField* GetField();
	void TickWalking(float Dt);
	void TickRooted(float Dt);
	void TickFollow(float Dt);
	/** One step of following the path at Speed (TickFollow substeps fast rides). MaxMove >= 0 (ramped rides): the longest
	 *  move this step, and a failed projection never leaves the ant off the bark; < 0: as before the ramp. */
	void TickFollowStep(float Dt, float Speed, double MaxMove = -1.0);
	/** A ramped ride's longest step (cm): half the branch radius at the ant or a little ahead on the trail, 2 to MaxSubstep. */
	double RideStepLimit() const;
	/** The ride's speed this frame: the ramp toward RideTopSpeed, capped by the braking curve to the next slow point. */
	float UpdateRideRamp(float Dt);
	/** Distance along the followed path (cm) from the ant to the first slow point within Window cm: a junction (the
	 *  nearest branch changes), a bend sharper than RideBendDeg, a fork in the trails (bRideEaseForks) or the end. Window
	 *  when none. OutKind 0 none, 1 junction, 2 bend, 3 end, 4 fork; OutIndex the point. */
	double RideDistToSlow(double Window, int32& OutKind, int32& OutIndex);
	/** The player's ride ends (state leaves Riding): log its summary. */
	void LogRideEnd(EAntState NewState);
	void TickFalling(float Dt);
	FVector HomeWish(const FVector& N) const;
	FVector ComputeWish(const FVector& N) const;
	/** Screen-direction controls: take or keep the snapshot of the camera (the held basis) for this frame. */
	void UpdateHeldInput(float Dt, const FVector& N, const FVector& Axis);
	/** The surface directions that "up" and "right" on screen mean at a point with normal N, from the live camera.
	 *  Mode -1 follows bExactScreenDir; 0 forces the branch-on-screen rule, 1 the exact mapping (the log compares them),
	 *  2 the exact mapping also on bark facing away from the camera (the junction steer's reading). */
	void MakeScreenBasis(const FVector& N, const FVector& Axis, FVector& OutFwd, FVector& OutRight, int32 Mode = -1) const;
	/** Exact screen direction: fills the tangent directions whose screen image points up and right; returns the fit
	 *  (see ExactMinFit), 0 when the bark is seen edge-on or there is no camera. */
	float MakeExactScreenBasis(const FVector& N, const FVector& Axis, FVector& OutFwd, FVector& OutRight, bool bAllowBehind = false) const;
	/** Low camera trial: turn the reading toward the camera's forward and right projected onto the bark, by the low-camera
	 *  weight (see bLowCamProject). */
	void ApplyLowCamProjection(const FVector& N, const FVector& Axis, FVector& InOutFwd, FVector& InOutRight) const;
	/** The input view: what the live reading is made of (exact, the old rule, the low-camera projection) in words. */
	FString DescribeReading() const;
	/** The input view's label tag for the live reading: empty for the exact mapping, else what is in charge. */
	FString ReadingTag() const;
	/** Junction steer: A and B are a branch and its parent, the child at least JunctionMinRadius at its base and neither a
	 *  root; returns the child (INDEX_NONE when not such a junction). */
	int32 SteerJunctionChild(int32 A, int32 B) const;
	/** Junction steer: forget the junction bookkeeping (any state change, a teleport, a fresh reading). */
	void ResetJunctionSteer();
	/** Junction steer: after a crossing, turn the held directions toward the screen reading (called from UpdateHeldInput). */
	void SteerHeldAtJunction(float Dt, const FVector& N, const FVector& Axis);
	/** Along / around candidates on a branch for a direction, with the current snap kept unless another fits clearly better. */
	int32 ChooseSnap(const FVector& Dir, const FVector& A, const FVector& Around, int32 Current) const;
	/** What a pretend stick input would do here, without changing any state (the input view). */
	FVector PreviewWish(const FVector2D& Input, const FVector& N, const FVector& Axis, float BranchBlend, float RadiusHere, float DistToEnd) const;
	/** Input view drawing and the control trace in the log (player's ant only). */
	void UpdateInputViz(float Dt, const FVector& Axis, float RadiusHere, float ThinBlend, float BranchBlend, bool bWheel, bool bWantsMove,
		const FVector& LastWish, const FVector& LastIntent, float DistToEnd);
	/** P3, the input view: walk, wind push and net speed against the wind along the bark, and its log line every 0.5 s. */
	FString MakeWindSpeedLine() const;
	void LogWindSpeed(const FString& SpeedLine, int32 Level, float RadiusHere, const FVector& Axis);
	/** The wind push held to what full input can counter here (see SetWindPush). */
	FVector CapWindPush(const FVector& Drift, const FVector& N, const FVector& Axis, float RadiusHere, float CarryFactor) const;
	void UpdateOrientation(float Dt);
	void UpdateStamina(float Dt, bool bWantsMove);
	void UpdateTelemetry(float Dt, double Moved, bool bHadInput);
	void ApplyTransform();
	void SnapToSurface();

	TWeakObjectPtr<ATreeActor> Tree;

	FVector Pos = FVector::ZeroVector;
	FVector Up = FVector::UpVector;
	FVector ShownPos = FVector::ZeroVector;
	FVector ShownUp = FVector::UpVector;
	bool bShownLifted = false;
	TWeakObjectPtr<USceneComponent> ShownComponent;
	FVector Forward = FVector::ForwardVector;
	FVector Velocity = FVector::ZeroVector;
	FVector SurfaceNormal = FVector::UpVector;

	FVector2D MoveInput = FVector2D::ZeroVector;
	FVector CamForward = FVector::ForwardVector;
	FVector CamUp = FVector::UpVector;
	FVector CamPos = FVector::ZeroVector;
	bool bHasCamPos = false;
	bool bSprintInput = false;
	bool bSprinting = false;
	bool bSprintLocked = false;
	bool bSprintReleasedSinceLock = false; // after running dry, sprint resumes only on a fresh press
	bool bOnTrail = false;
	float TrailBoost = 1.f; // eased toward TrailSpeedMultiplier while on a trail
	float Stamina = 1.f;
	EAntState State = EAntState::Walking;
	bool bPlaced = false;
	int32 CurrentBranch = INDEX_NONE;

	// Telemetry for unattended tests (Leaf.AutoMove).
	double LastProjError = 0.0;
	double MaxProjErrWindow = 0.0;
	double MovedWindow = 0.0;
	double StallMoved = 0.0;
	float StallTimer = 0.f;
	float StallInputTime = 0.f;
	float LogTimer = 0.f;
	int32 StallCount = 0;
	int32 ProjFailCount = 0;
	TSet<int32> VisitedLevels;
	int32 SpareInt = 0;
	float SpareFloat = 0.f;

	// Path following (Riding, Returning).
	TArray<FTrailPoint> FollowPoints;
	int32 FollowIndex = 0;
	double FollowFrac = 0.0;
	int32 FollowDir = 1;
	bool bFollowFinished = false;

	// Falling and walking home.
	FVector FallVelocity = FVector::ZeroVector;
	FVector FallSpinAxis = FVector::RightVector;
	FVector HomeTarget = FVector::ZeroVector;
	FVector HomeTrunkBase = FVector::ZeroVector;
	float HomeTrunkRadius = 1500.f;
	int32 SpareInt2 = 0;
	FVector SpareVector = FVector::ZeroVector;

	// Circling a thin branch: the sense of rotation is locked while the stick holds its direction, so the ant keeps going
	// round past the silhouette and behind the branch (where "screen right" would otherwise fade out and then reverse).
	FVector2D AroundStick = FVector2D::ZeroVector;
	int32 AroundSign = 0;
	float AroundKeep = 0.f;

	// Steering wheel: the world direction along the branch that W means while the stick is held; zero when released.
	FVector WheelAway = FVector::ZeroVector;

	// Screen-direction controls: the surface directions that screen-up and screen-right meant when the stick was pushed,
	// carried along the bark while it is held (zero when released for PauseSeconds); the last stick direction; the snap
	// on a branch (0 / 1 along +axis / -axis, 2 / 3 around, -1 none).
	FVector HeldFwd = FVector::ZeroVector;
	FVector HeldRight = FVector::ZeroVector;
	FVector2D HeldStickDir = FVector2D::ZeroVector;
	float HeldIdle = 0.f;
	bool bPlayerLooking = false;
	int32 SnapChoice = -1;
	// Junction steer: the branch last walking frame (a crossing is a change between a branch and its parent or child); the
	// junction it fired at (its child and parent), where, and how far from there it re-arms; the time left to follow the
	// screen reading; whether that junction's follow is used up; the weight used this frame (debug).
	int32 JunctionLastBranch = INDEX_NONE;
	int32 JunctionChild = INDEX_NONE;
	int32 JunctionParent = INDEX_NONE;
	FVector JunctionAnchor = FVector::ZeroVector;
	float JunctionRearm = 0.f;
	float JunctionAfter = 0.f;
	bool bJunctionSpent = false;
	float JunctionWeightUsed = 0.f;
	// The last live reading (MakeScreenBasis, mode -1), for the input view: the exact fit (-1 none), the low-camera
	// weight, the camera's height above the bark (deg), whether the exact reading behind the wood was used.
	mutable float ReadFit = -1.f;
	mutable float ReadLowCam = 0.f;
	mutable float ReadElevation = 0.f;
	mutable bool bReadBehindExact = false;
	/** ReadingTag() of the reading the held directions were taken with (at the press). */
	FString HeldTag;

	float FollowWait = 0.f;
	double FollowLag = 0.0;
	int32 FollowSnaps = 0;
	float FollowRideOverride = 0.f;
	float FollowReturnScale = 1.f;
	bool bExternalStep = false;

	// Wind push (P3): see SetWindPush.
	FVector WindPush = FVector::ZeroVector;
	FVector WindPushTarget = FVector::ZeroVector;
	FVector WindPushDir = FVector::ZeroVector;
	float WindPushRate = 4.f;
	float WindPushExposure = 0.f;
	float WindPushRatio = 0.f;
	float WindPushCounterShare = 0.f;
	float WindPushStepRadius = 0.f;

	// The player's trail ride (see bRideRamp): whether this ride ramps, its speed, the branch under each followed point
	// (filled as the look-ahead reaches it; -2 not yet known), and the numbers its summary logs.
	bool bPlayerRide = false;
	bool bRideRampActive = false;
	float RideSpeedNow = 600.f;
	TArray<int32> FollowBranch;
	TArray<uint8> FollowForks;
	int32 FollowSerial = 0;
	float RideTime = 0.f;
	double RideDist = 0.0;
	float RideTop = 0.f;
	double RideMaxLag = 0.0;
	int32 RideSnaps0 = 0;
	int32 RideFails0 = 0;
	int32 RideEaseIndex = INDEX_NONE;
	int32 RideEases[5] = { 0, 0, 0, 0, 0 };
	float RideLogTimer = 0.f;
	// Test hook (Leaf.TrailRun).
	FVector DebugSteer = FVector::ZeroVector;
	bool bDebugSprint = false;
};

#include "Ant/AntMovementComponent.h"
#include "AntTreeGame.h"
#include "Tree/TreeActor.h"
#include "Tree/TreeSkeleton.h"
#include "World/PuffballAvoid.h"
#include "Ant/AntPawn.h"
#include "Debug/LeafDebug.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
	FVector ProjectOnPlane(const FVector& V, const FVector& N)
	{
		return V - N * FVector::DotProduct(V, N);
	}

	FVector SlerpNormal(const FVector& From, const FVector& To, double Alpha)
	{
		const FQuat Q = FQuat::FindBetweenNormals(From, To);
		return FQuat::Slerp(FQuat::Identity, Q, Alpha).RotateVector(From).GetSafeNormal();
	}

	FVector MoveTowards(const FVector& Current, const FVector& Target, double MaxDelta)
	{
		const FVector Delta = Target - Current;
		const double Len = Delta.Size();
		return Len <= MaxDelta || Len < UE_SMALL_NUMBER ? Target : Current + Delta * (MaxDelta / Len);
	}

	FVector AnyPerpendicular(const FVector& N)
	{
		const FVector Ref = FMath::Abs(N.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector;
		return ProjectOnPlane(Ref, N).GetSafeNormal();
	}

	/** Window start points for net-displacement telemetry (file-local so Live Coding never adds members). */
	struct FTelemetryScratch
	{
		FVector WindowStart = FVector::ZeroVector;
		FVector StallStart = FVector::ZeroVector;
		bool bInit = false;
	};
	TMap<const UAntMovementComponent*, FTelemetryScratch> GTelemetry;

	/** Control trace state per ant (file-local, like GTelemetry). */
	struct FControlTrace
	{
		int32 LastBranch = INDEX_NONE;
		float LastRadius = 0.f;
		FString LastRule;
		FVector2D LastFwdScreen = FVector2D::ZeroVector;
		FVector LastCamForward = FVector::ForwardVector;
		double OffSince = -1.0;
		double LastOffLog = -10.0;
		double LastJunctionLog = -10.0;
		int32 JunctionLogsThisSecond = 0;
		double LastSpeedLog = -10.0;
		FVector LastSpeedPos = FVector::ZeroVector;
	};
	TMap<const UAntMovementComponent*, FControlTrace> GControlTrace;

	/** Leaf.FollowDiag 1: followers and walkers home that make no headway log what each step does (fillet-walk diagnosis). */
	int32 GFollowDiagOn = 0;
	FAutoConsoleVariableRef CVarFollowDiag(TEXT("Leaf.FollowDiag"), GFollowDiagOn,
		TEXT("Leaf.FollowDiag 0|1: followers (recruits, riders) and ants walking home that make no headway log each step's details, and every follower is checked each step: 'FollowDiag wrong branch' when it stands on another branch than the route point it follows away from a junction, 'FollowDiag jump' when one step moves it farther than the step allows, 'FollowDiag stall' when it makes no 20 cm of headway in 4 s."));
	struct FFollowDiag
	{
		FVector ProgressPos = FVector::ZeroVector;
		double Clock = 0.0;
		double ProgressTime = 0.0;
		double LastLog = -10.0;
		int32 Logged = 0;
	};
	TMap<const UAntMovementComponent*, FFollowDiag> GFollowDiag;

	/** True when this ant should log now (no 20 cm of headway for 4 s; then every 0.25 s, at most 60 lines a stall). */
	bool FollowDiagDue(const UAntMovementComponent* M, const FVector& Pos, float Dt)
	{
		if (!GFollowDiagOn) return false;
		FFollowDiag& D = GFollowDiag.FindOrAdd(M);
		D.Clock += Dt;
		if (FVector::DistSquared(Pos, D.ProgressPos) > 20.0 * 20.0)
		{
			if (D.Logged > 0) UE_LOG(LogLeafline, Log, TEXT("FollowDiag %s: moving again after %d lines"), *M->GetOwner()->GetName(), D.Logged);
			D.ProgressPos = Pos;
			D.ProgressTime = D.Clock;
			D.Logged = 0;
			return false;
		}
		if (D.Clock - D.ProgressTime < 4.0 || D.Logged >= 60) return false;
		if (D.Logged == 0)
		{
			UE_LOG(LogLeafline, Warning, TEXT("FollowDiag stall: %s (%s) made no 20 cm of headway in 4 s at %s"), *M->GetOwner()->GetName(), *UEnum::GetValueAsString(M->GetState()), *Pos.ToCompactString());
		}
		if (D.Logged >= 12 && D.Clock - D.LastLog < 0.25) return false;
		D.LastLog = D.Clock;
		++D.Logged;
		return true;
	}

	/** Leaf.FollowDiag's per-step checks: whether this follower was on a wrong branch last step (one line per episode). */
	TMap<const UAntMovementComponent*, bool> GFollowWrongBranch;

	/** Leaf.FollowDiag: a follower may stand on branch A while the route point it follows is on branch B: the same branch;
	 *  a branch and its parent within the parent's radius plus twice the child's plus 20 cm (plus its fillet zone) of where
	 *  the child starts; two children of one branch, or a child and its own child, each that near its start (a fork, a twig
	 *  on a bough's junction); the ground and a trunk or root within 1.5 m of the ground. Anything else is a wrong branch. */
	bool FollowNearJunction(const FTreeSkeleton& Sk, double GroundZ, int32 A, int32 B, const FVector& P)
	{
		if (A == B) return true;
		const bool bA = Sk.Branches.IsValidIndex(A), bB = Sk.Branches.IsValidIndex(B);
		if (!bA && !bB) return true;
		if (!bA || !bB) return Sk.Branches[bA ? A : B].Level <= 0 && P.Z - GroundZ < 150.0;
		auto AtBase = [&Sk, &P](int32 C)
		{
			const FTreeBranch& Ch = Sk.Branches[C];
			if (!Sk.Branches.IsValidIndex(Ch.Parent) || Ch.Samples.Num() == 0) return false;
			float PR = 0.f;
			TreeSkeleton::SampleAt(Sk.Branches[Ch.Parent], Ch.ParentT, &PR);
			const double CR = Ch.SampleRadius.Num() > 0 ? Ch.SampleRadius[0] : 0.0;
			const double Reach = PR + 2.0 * CR + 20.0 + (Ch.FilletK > 0.f ? (double)Ch.FilletOuter : 0.0);
			return FVector::DistSquared(P, Ch.Samples[0]) <= Reach * Reach;
		};
		const FTreeBranch& BA = Sk.Branches[A];
		const FTreeBranch& BB = Sk.Branches[B];
		if (BA.Parent == B) return AtBase(A);
		if (BB.Parent == A) return AtBase(B);
		if (BA.Parent != INDEX_NONE && BA.Parent == BB.Parent) return AtBase(A) && AtBase(B);
		if (Sk.Branches.IsValidIndex(BA.Parent) && Sk.Branches[BA.Parent].Parent == B) return AtBase(A) && AtBase(BA.Parent);
		if (Sk.Branches.IsValidIndex(BB.Parent) && Sk.Branches[BB.Parent].Parent == A) return AtBase(B) && AtBase(BB.Parent);
		return false;
	}

	/** Leaf.RideRamp: -1 follows each ant's bRideRamp; 0 or 1 sets it for every ant (new workers too). */
	int32 GRideRampOverride = -1;
	/** Leaf.RideLog 1: the player's rides log speed and look-ahead every 0.25 s. */
	int32 GRideLogOn = 0;
	FAutoConsoleVariableRef CVarRideLog(TEXT("Leaf.RideLog"), GRideLogOn,
		TEXT("Leaf.RideLog 0|1: the player's trail rides log speed, the next slow point and the camera's framing every 0.25 s."));
	const TCHAR* const RideEaseNames[5] = { TEXT("none"), TEXT("junction"), TEXT("bend"), TEXT("end"), TEXT("fork") };
}

void UAntMovementComponent::SetRideRampOverride(int32 Value) { GRideRampOverride = Value < 0 ? -1 : (Value != 0 ? 1 : 0); }
int32 UAntMovementComponent::GetRideRampOverride() { return GRideRampOverride; }
bool UAntMovementComponent::IsRideLogOn() { return GRideLogOn != 0; }
bool UAntMovementComponent::IsRideRampOn() const { return GRideRampOverride >= 0 ? GRideRampOverride != 0 : Tuning.bRideRamp; }

float UAntMovementComponent::GetRideBoost() const
{
	if (State != EAntState::Riding || !bRideRampActive) return 0.f;
	const float Span = Tuning.RideTopSpeed - Tuning.RideSpeed;
	return Span > 1.f ? FMath::Clamp((RideSpeedNow - Tuning.RideSpeed) / Span, 0.f, 1.f) : 0.f;
}

UAntMovementComponent::UAntMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

const FTreeField* UAntMovementComponent::GetField()
{
	if (!Tree.IsValid()) Tree = ATreeActor::Get(this);
	return Tree.IsValid() ? &Tree->GetField() : nullptr;
}

namespace
{
	/** Leaf.Tune move sets this session, in order (field, value as typed). */
	TArray<TPair<FString, FString>> GMoveOverrides;
}

void LeafMoveTune::Remember(const FString& Field, const FString& Value)
{
	GMoveOverrides.RemoveAll([&](const TPair<FString, FString>& P) { return P.Key == Field; });
	GMoveOverrides.Emplace(Field, Value);
}

void LeafMoveTune::ApplyTo(FAntMoveTuning& T)
{
	for (const TPair<FString, FString>& O : GMoveOverrides)
	{
		if (FProperty* P = FindFProperty<FProperty>(FAntMoveTuning::StaticStruct(), FName(*O.Key)))
		{
			P->ImportText_Direct(*O.Value, P->ContainerPtrToValuePtr<void>(&T), nullptr, PPF_None);
		}
	}
}

void UAntMovementComponent::BeginPlay()
{
	Super::BeginPlay();
	LeafMoveTune::ApplyTo(Tuning);
	Pos = GetOwner()->GetActorLocation();
	Forward = GetOwner()->GetActorForwardVector();
	SnapToSurface();
}

void UAntMovementComponent::SnapToSurface()
{
	const FTreeField* F = GetField();
	if (!F || !F->IsValid()) return;
	FVector N;
	double Err = 0.0;
	if (!F->Project(Pos, N, Tuning.RideHeight, &Err))
	{
		// A symmetric spot can have no gradient: nudge off it and try again.
		Pos += FVector(0.7, 0.3, 1.1);
		if (!F->Project(Pos, N, Tuning.RideHeight, &Err))
		{
			UE_LOG(LogLeafline, Warning, TEXT("%s: could not place the ant on the surface at %s (error %.2f cm)"),
				*GetOwner()->GetName(), *Pos.ToString(), Err);
		}
	}
	SurfaceNormal = N;
	Up = N;
	Forward = ProjectOnPlane(Forward, N).GetSafeNormal();
	if (Forward.IsNearlyZero()) Forward = AnyPerpendicular(N);
	Velocity = FVector::ZeroVector;
	bPlaced = true;
	ApplyTransform();
}

void UAntMovementComponent::SetMoveInput(const FVector2D& Input, const FVector& InCamForward, const FVector& InCamUp, const FVector& InCamLocation)
{
	MoveInput = Input.GetClampedToMaxSize(1.0);
	CamForward = InCamForward;
	CamUp = InCamUp;
	CamPos = InCamLocation;
	bHasCamPos = !InCamLocation.IsZero();
}

void UAntMovementComponent::SetState(EAntState NewState)
{
	if (NewState == State) return;
	UE_LOG(LogLeafline, Log, TEXT("%s: state %s -> %s"), *GetOwner()->GetName(),
		*UEnum::GetValueAsString(State), *UEnum::GetValueAsString(NewState));
	if (State == EAntState::Riding) LogRideEnd(NewState);
	State = NewState;
	// A ride, grip, cut or fall in between is no crossing, and an active correction does not resume after it.
	ResetJunctionSteer();
}

void UAntMovementComponent::ResetJunctionSteer()
{
	JunctionLastBranch = INDEX_NONE;
	JunctionChild = JunctionParent = INDEX_NONE;
	JunctionAfter = 0.f;
	JunctionRearm = 0.f;
	bJunctionSpent = false;
	JunctionWeightUsed = 0.f;
}

void UAntMovementComponent::TeleportTo(const FVector& Location, const FVector& Facing)
{
	Pos = Location;
	Forward = Facing.GetSafeNormal();
	bPlaced = false;
	ResetJunctionSteer();
	SnapToSurface();
}

bool UAntMovementComponent::PlaceOnBranch(int32 Branch, float T)
{
	GetField();
	if (!Tree.IsValid()) return false;
	const FTreeSkeleton& S = Tree->GetSkeleton();
	if (!S.Branches.IsValidIndex(Branch)) return false;
	float R;
	FVector Tan;
	const FVector C = TreeSkeleton::SampleAt(S.Branches[Branch], T, &R, &Tan);
	FVector Side = ProjectOnPlane(FVector::UpVector, Tan);
	if (Side.SizeSquared() < 1e-4) Side = ProjectOnPlane(FVector::ForwardVector, Tan);
	Side.Normalize();
	TeleportTo(C + Side * (R + 30.0), Tan);
	UE_LOG(LogLeafline, Log, TEXT("Teleported to branch %d (level %d) at t=%.2f, radius %.0f cm"), Branch, S.Branches[Branch].Level, T, R);
	return true;
}

void UAntMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bExternalStep) return;
	Step(DeltaTime, true);
}

void UAntMovementComponent::Step(float DeltaTime, bool bApplyTransform)
{
	const FTreeField* F = GetField();
	if (!F || !F->IsValid()) return;
	if (!bPlaced) SnapToSurface();

	// Substeps keep long frames safe, so only clamp hitches (below 10 fps) instead of slowing the game below 20.
	const float Dt = FMath::Min(DeltaTime, 0.1f);
	// Wind push (P3): only while walking under the player's own feet; gripping, cutting, riding and the rest drop it at once.
	if (State != EAntState::Walking) WindPush = FVector::ZeroVector;
	switch (State)
	{
	case EAntState::Walking:
	case EAntState::WalkingHome:
		TickWalking(Dt);
		break;
	case EAntState::Falling:
		TickFalling(Dt);
		break;
	case EAntState::Riding:
	case EAntState::Returning:
		TickFollow(Dt);
		break;
	default:
		TickRooted(Dt);
		break;
	}
	if (bApplyTransform) ApplyTransform();
	// Input view (P3): the speed lines go on while gripping (no walk, no drift), so a test sees the grip stop the push.
	if (LeafDebug::bInputViz && State == EAntState::Gripping) LogWindSpeed(MakeWindSpeedLine(), -9, 0.f, FVector::ZeroVector);

	if (LeafDebug::bDebugField)
	{
		const UWorld* World = GetWorld();
		DrawDebugLine(World, Pos, Pos + SurfaceNormal * 40.0, FColor::Green, false, -1.f, 0, 0.6f);
		DrawDebugLine(World, Pos, Pos + Up * 30.0, FColor::Blue, false, -1.f, 0, 0.6f);
		DrawDebugLine(World, Pos, Pos + Forward * 30.0, FColor::Red, false, -1.f, 0, 0.6f);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage((uint64)GetUniqueID(), 0.f, FColor::White,
				FString::Printf(TEXT("proj err %.3f cm  branch %d  speed %.0f  stamina %.2f"), LastProjError, CurrentBranch, Velocity.Size(), Stamina));
		}
	}
}

FVector UAntMovementComponent::ComputeWish(const FVector& N) const
{
	// Screen-forward on the surface: away from the camera plus screen-up, both projected onto the tangent plane.
	// Where that projection vanishes (one spot on every thin branch), normalising it would flip its direction from
	// step to step and the ant would vibrate in place. Fade the forward input out there instead.
	// Screen-up only helps when the camera looks at the surface from its front side; seen from behind the surface
	// plane (camera below a branch looking up) it points back toward the camera and would reverse the controls.
	const double Facing = FMath::Clamp(-FVector::DotProduct(CamForward, N) * 2.0, 0.0, 1.0);
	const FVector RawFwd = ProjectOnPlane(CamForward, N) + ProjectOnPlane(CamUp, N) * Facing;
	const double FwdLen = RawFwd.Size();
	const FVector CamRight = FVector::CrossProduct(CamUp, CamForward);
	FVector Fwd, Right;
	if (FwdLen > 0.1)
	{
		Fwd = RawFwd / FwdLen;
		Right = FVector::CrossProduct(N, Fwd);
	}
	else
	{
		Right = ProjectOnPlane(CamRight, N).GetSafeNormal();
		if (Right.IsNearlyZero()) Right = FVector::CrossProduct(N, ProjectOnPlane(Forward, N).GetSafeNormal());
		Fwd = FVector::CrossProduct(Right, N);
	}
	// D must always move toward screen right.
	if (FVector::DotProduct(Right, CamRight) < 0.0) Right = -Right;
	const double FwdGain = FMath::Clamp(FwdLen / 0.35, 0.0, 1.0);
	return (Fwd * (MoveInput.Y * FwdGain) + Right * MoveInput.X).GetClampedToMaxSize(1.0);
}

float UAntMovementComponent::MakeExactScreenBasis(const FVector& N, const FVector& Axis, FVector& OutFwd, FVector& OutRight, bool bAllowBehind) const
{
	OutFwd = OutRight = FVector::ZeroVector;
	// Only on bark that faces the camera: seen through the cutaway from behind, "right on screen" is the opposite turn
	// round the branch, and a fresh press there would reverse an orbit. The fit is already 0 at the silhouette, so the
	// hand-over to the old rule is continuous. (The junction steer reads behind too: there is no orbit to keep there.)
	if (!bAllowBehind && !Tuning.bExactBehind && FVector::DotProduct(N, bHasCamPos ? FVector(CamPos - Pos) : -CamForward) <= 0.0) return 0.f;
	const FVector CamRightV = FVector::CrossProduct(CamUp, CamForward);
	// Two unit tangent directions at the ant: along the branch (or screen-up on the bark) and across it.
	FVector T1 = Axis.IsNearlyZero() ? FVector::ZeroVector : ProjectOnPlane(Axis, N);
	if (T1.SizeSquared() < 0.04) T1 = ProjectOnPlane(CamUp, N);
	if (T1.SizeSquared() < 0.04) T1 = ProjectOnPlane(CamRightV, N);
	if (T1.SizeSquared() < 1e-6) return 0.f;
	T1.Normalize();
	const FVector T2 = FVector::CrossProduct(N, T1).GetSafeNormal();
	// A direction's motion on screen at the ant (x right, y up), with perspective: the derivative of the projection,
	// up to the common 1/depth factor. Without a camera position, orthographic.
	double SX = 0.0, SY = 0.0;
	if (bHasCamPos)
	{
		const FVector Rel = Pos - CamPos;
		const double Z = FMath::Max(FVector::DotProduct(Rel, CamForward), 10.0);
		SX = FVector::DotProduct(Rel, CamRightV) / Z;
		SY = FVector::DotProduct(Rel, CamUp) / Z;
	}
	auto OnScreen = [&](const FVector& V)
	{
		const double VF = FVector::DotProduct(V, CamForward);
		return FVector2D(FVector::DotProduct(V, CamRightV) - SX * VF, FVector::DotProduct(V, CamUp) - SY * VF);
	};
	// J = [img(T1) img(T2)]; the tangent direction c1 T1 + c2 T2 shows on screen as J c, so "up" is J^-1 (0, 1) and
	// "right" J^-1 (1, 0): up = (-b T1 + a T2) / det, right = (d T1 - c T2) / det for J = [[a, b], [c, d]].
	const FVector2D I1 = OnScreen(T1), I2 = OnScreen(T2);
	const double A = I1.X, B = I2.X, C = I1.Y, D = I2.Y;
	const double Det = A * D - B * C;
	const double Longer = FMath::Max(I1.SizeSquared(), I2.SizeSquared());
	if (Longer < 1e-8) return 0.f;
	if (FMath::Abs(Det) / Longer < 0.005) return 0.f; // edge-on: no inverse
	OutFwd = ((-B * T1 + A * T2) / Det).GetSafeNormal();
	OutRight = ((D * T1 - C * T2) / Det).GetSafeNormal();
	if (OutFwd.IsNearlyZero() || OutRight.IsNearlyZero()) return 0.f;
	// The fit: the sine of the angle between W and D on the bark. Foreshortening alone keeps them square (a camera low
	// over the bark still gets W = away, D = sideways); a rolled, grazing view folds D toward W (toward or away from the
	// camera), and there the old rule takes over.
	return (float)FMath::Abs(FVector::DotProduct(FVector::CrossProduct(OutFwd, OutRight), N));
}

void UAntMovementComponent::MakeScreenBasis(const FVector& N, const FVector& Axis, FVector& OutFwd, FVector& OutRight, int32 Mode) const
{
	if (Mode == 1 || Mode == 2 || (Mode < 0 && Tuning.bExactScreenDir))
	{
		// Exact mapping where the bark is seen well enough; back to the old rule where it is seen edge-on.
		FVector EF, ER, LF, LR;
		const float Fit = MakeExactScreenBasis(N, Axis, EF, ER, Mode == 2);
		const float W = Fit <= 0.f ? 0.f : FMath::SmoothStep(Tuning.ExactMinFit, FMath::Max(Tuning.ExactFullFit, Tuning.ExactMinFit + 0.001f), Fit);
		if (Mode < 0) ReadFit = Fit;
		if (W >= 1.f)
		{
			OutFwd = EF;
			OutRight = ER;
		}
		else
		{
			MakeScreenBasis(N, Axis, LF, LR, 0);
			if (W <= 0.f)
			{
				OutFwd = LF;
				OutRight = LR;
			}
			else
			{
				OutFwd = FMath::Lerp(LF, EF, (double)W).GetSafeNormal();
				OutRight = FMath::Lerp(LR, ER, (double)W).GetSafeNormal();
				if (OutFwd.IsNearlyZero()) OutFwd = W >= 0.5f ? EF : LF;
				if (OutRight.IsNearlyZero()) OutRight = W >= 0.5f ? ER : LR;
			}
		}
		return;
	}
	const FVector CamRightV = FVector::CrossProduct(CamUp, CamForward);
	const FVector AP = Axis.IsNearlyZero() ? FVector::ZeroVector : ProjectOnPlane(Axis, N);
	if (AP.SizeSquared() > 0.04)
	{
		// On a branch: read the stick against how the whole branch lies on screen, not the patch of bark under the ant
		// (on the side of a branch running away from you, screen-up there is over the top). Stick along the branch's screen
		// direction walks along it; across it turns the branch's near side that way; diagonals go diagonally. Away from
		// the camera counts as up, so a branch running into the screen reads as running up and W walks along it.
		// A direction's motion on screen at the ant, with perspective: going away from the camera moves a point toward the
		// screen centre (so up for an ant below the centre, left for one right of it).
		double SX = 0.0, SY = 0.0;
		if (bHasCamPos)
		{
			const FVector Rel = Pos - CamPos;
			const double Z = FMath::Max(FVector::DotProduct(Rel, CamForward), 10.0);
			SX = FVector::DotProduct(Rel, CamRightV) / Z;
			SY = FVector::DotProduct(Rel, CamUp) / Z;
		}
		auto OnScreen = [&](const FVector& V)
		{
			const double VF = FVector::DotProduct(V, CamForward);
			return FVector2D(FVector::DotProduct(V, CamRightV) - SX * VF, FVector::DotProduct(V, CamUp) - SY * VF + Tuning.AxisDepthWeight * VF);
		};
		FVector2D Ax2 = OnScreen(Axis);
		FVector AxisW = Axis;
		if (Ax2.SizeSquared() < 1e-4)
		{
			Ax2 = FVector2D(0.0, 1.0);
		}
		Ax2.Normalize();
		const FVector2D Perp2(Ax2.Y, -Ax2.X); // screen-right of the branch's screen direction
		const FVector A = AP.GetSafeNormal();
		// Which way round is "right": the side of the branch facing the camera moves toward Perp2 on screen.
		FVector NFront = -ProjectOnPlane(CamForward, AxisW.GetSafeNormal());
		if (NFront.SizeSquared() < 1e-4) NFront = CamUp;
		NFront.Normalize();
		const FVector AroundFront = FVector::CrossProduct(NFront, AxisW).GetSafeNormal();
		const double Sense = FVector2D::DotProduct(OnScreen(AroundFront), Perp2) >= 0.0 ? 1.0 : -1.0;
		const FVector Around = (FVector::CrossProduct(N, AxisW).GetSafeNormal()) * Sense;
		// The along direction on the bark that matches the axis' sign.
		const FVector AlongW = FVector::DotProduct(A, AxisW) >= 0.0 ? A : -A;
		OutFwd = (AlongW * Ax2.Y + Around * Perp2.Y).GetSafeNormal();
		OutRight = (AlongW * Ax2.X + Around * Perp2.X).GetSafeNormal();
		if (!OutFwd.IsNearlyZero() && !OutRight.IsNearlyZero()) return;
	}
	// Up on screen: screen-up projected onto the surface, plus a little "away from the camera" (the third-person habit
	// that W walks away), so a surface seen edge-on still has an up. Right on screen: screen-right projected.
	const FVector CamRight = FVector::CrossProduct(CamUp, CamForward);
	const FVector UpGoal = CamUp + CamForward * Tuning.ScreenDepthWeight;
	FVector F = ProjectOnPlane(UpGoal, N);
	FVector R = ProjectOnPlane(CamRight, N);
	if (F.SizeSquared() < 0.01 && R.SizeSquared() < 0.01)
	{
		F = ProjectOnPlane(Forward, N);
		R = FVector::CrossProduct(N, F.GetSafeNormal());
	}
	else if (R.SizeSquared() < 0.01)
	{
		// The screen's right points into the wood (left or right edge of a branch): right is round the branch, toward the
		// far side on the right edge and toward the near side on the left edge.
		R = FVector::CrossProduct(N, F.GetSafeNormal());
		const double Side = FVector::DotProduct(N, CamRight) >= 0.0 ? 1.0 : -1.0;
		if (FVector::DotProduct(R, CamRight) * 10.0 + Side * FVector::DotProduct(R, CamForward) < 0.0) R = -R;
	}
	else if (F.SizeSquared() < 0.01)
	{
		F = FVector::CrossProduct(R.GetSafeNormal(), N);
		if (FVector::DotProduct(F, UpGoal) < 0.0) F = -F;
	}
	OutFwd = F.GetSafeNormal();
	OutRight = R.GetSafeNormal();
}

FString UAntMovementComponent::DescribeReading() const
{
	if (!Tuning.bExactScreenDir) return TEXT("old rule (bExactScreenDir off)");
	FString Out;
	const float W = ReadFit <= 0.f ? 0.f : FMath::SmoothStep(Tuning.ExactMinFit, FMath::Max(Tuning.ExactFullFit, Tuning.ExactMinFit + 0.001f), ReadFit);
	if (W >= 1.f) Out = FString::Printf(TEXT("exact (fit %.2f)"), ReadFit);
	else if (W <= 0.f) Out = ReadFit <= 0.f ? FString(TEXT("old rule (bark edge-on or seen through the wood)")) : FString::Printf(TEXT("old rule (fit %.2f, grazing view)"), ReadFit);
	else Out = FString::Printf(TEXT("exact %d%% / old rule %d%% (fit %.2f)"), FMath::RoundToInt(W * 100.f), 100 - FMath::RoundToInt(W * 100.f), ReadFit);
	return Out;
}

FString UAntMovementComponent::ReadingTag() const
{
	if (!Tuning.bExactScreenDir) return FString();
	const float W = ReadFit <= 0.f ? 0.f : FMath::SmoothStep(Tuning.ExactMinFit, FMath::Max(Tuning.ExactFullFit, Tuning.ExactMinFit + 0.001f), ReadFit);
	return W < 0.5f ? FString(TEXT(" (old rule)")) : FString();
}

void UAntMovementComponent::UpdateHeldInput(float Dt, const FVector& N, const FVector& Axis)
{
	if (State != EAntState::Walking)
	{
		HeldFwd = HeldRight = FVector::ZeroVector;
		SnapChoice = -1;
		HeldIdle = 0.f;
		ResetJunctionSteer();
		return;
	}
	if (MoveInput.SizeSquared() <= 0.01)
	{
		// Released: a short dip (a flick through the centre) keeps the snapshot; a pause drops it.
		HeldIdle += Dt;
		if (HeldIdle >= Tuning.PauseSeconds)
		{
			HeldFwd = HeldRight = FVector::ZeroVector;
			SnapChoice = -1;
			ResetJunctionSteer();
		}
		JunctionWeightUsed = 0.f;
		JunctionLastBranch = CurrentBranch;
		return;
	}
	HeldIdle = 0.f;
	const FVector2D Dir = MoveInput.GetSafeNormal();
	// A sudden jump of the stick (W to D, a reversal) is a new input: read the camera again. Gradual turns steer
	// within the snapshot.
	const bool bNew = HeldFwd.IsNearlyZero() ||
		FVector2D::DotProduct(Dir, HeldStickDir) < FMath::Cos(FMath::DegreesToRadians(Tuning.NewInputAngleDeg));
	if (bNew)
	{
		MakeScreenBasis(N, Axis, HeldFwd, HeldRight);
		HeldTag = ReadingTag();
		SnapChoice = -1;
		ResetJunctionSteer(); // a fresh reading: nothing to correct
		JunctionLastBranch = CurrentBranch;
	}
	else if (Tuning.bHeldFollowsLook && bPlayerLooking)
	{
		// The player is turning the camera: the held direction follows their look (not the camera's own roll).
		MakeScreenBasis(N, Axis, HeldFwd, HeldRight);
		HeldTag = ReadingTag();
		ResetJunctionSteer();
		JunctionLastBranch = CurrentBranch;
	}
	else
	{
		SteerHeldAtJunction(Dt, N, Axis);
	}
	HeldStickDir = Dir;
}

int32 UAntMovementComponent::SteerJunctionChild(int32 A, int32 B) const
{
	if (!Tree.IsValid() || A == B) return INDEX_NONE;
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	if (!Br.IsValidIndex(A) || !Br.IsValidIndex(B)) return INDEX_NONE;
	const int32 Child = Br[B].Parent == A ? B : (Br[A].Parent == B ? A : INDEX_NONE);
	if (Child == INDEX_NONE) return INDEX_NONE;
	// Roots are left out: where they meet the trunk at the ground the ant is near home and the views are low and odd.
	if (Br[A].Level < 0 || Br[B].Level < 0) return INDEX_NONE;
	return Br[Child].SampleRadius.Num() > 0 && Br[Child].SampleRadius[0] >= Tuning.JunctionMinRadius ? Child : INDEX_NONE;
}

void UAntMovementComponent::SteerHeldAtJunction(float Dt, const FVector& N, const FVector& Axis)
{
	JunctionWeightUsed = 0.f;
	const int32 Last = JunctionLastBranch;
	JunctionLastBranch = CurrentBranch;
	if (!Tuning.bJunctionSteer || HeldFwd.IsNearlyZero() || State != EAntState::Walking || !Tree.IsValid())
	{
		ResetJunctionSteer();
		JunctionLastBranch = CurrentBranch;
		return;
	}
	const TArray<FTreeBranch>& Br = Tree->GetSkeleton().Branches;
	// A crossing between a branch and its parent or child starts the follow: the carried direction has just been bent
	// through the junction's curve, and the screen reading says where the stick points now. Before the crossing nothing
	// changes (the walks measured were right up to it).
	const int32 Child = (Last != INDEX_NONE && CurrentBranch != Last) ? SteerJunctionChild(Last, CurrentBranch) : INDEX_NONE;
	if (Child != INDEX_NONE)
	{
		const bool bSameJunction = Child == JunctionChild;
		// The same junction again (back across its seam, a gust's push) neither restarts a running follow nor fires again
		// before the ant has been away from it; another junction restarts the follow with its own reading.
		if (!bSameJunction || (!bJunctionSpent && JunctionAfter <= 0.f))
		{
			const FTreeBranch& C = Br[Child];
			JunctionChild = Child;
			JunctionParent = C.Parent;
			JunctionAnchor = Pos;
			const float Base = C.SampleRadius.Num() > 0 ? C.SampleRadius[0] : 0.f;
			JunctionRearm = FMath::Max3(C.FilletOuter, 3.f * Base, 150.f) + FMath::Max(Tuning.JunctionRearmCm, 0.f);
			JunctionAfter = Tuning.JunctionAfterSeconds;
			bJunctionSpent = true;
		}
	}
	// Used up: re-armed for that junction once the ant is well away from where it fired.
	if (bJunctionSpent && JunctionAfter <= 0.f && FVector::Dist(Pos, JunctionAnchor) > JunctionRearm)
	{
		bJunctionSpent = false;
		JunctionChild = JunctionParent = INDEX_NONE;
	}
	if (JunctionAfter <= 0.f) return;
	// The follow belongs to that junction's two branches: onto a third (a twig, the next limb) it stops.
	if (CurrentBranch != JunctionChild && CurrentBranch != JunctionParent)
	{
		JunctionAfter = 0.f;
		return;
	}
	// The last tick follows only for the time that was left.
	const float Step = FMath::Min(Dt, JunctionAfter);
	JunctionAfter -= Step;
	// The live camera's reading of the stick, trusted as far as the bark is seen well (the exact mapping's fit); where it
	// is not (edge-on, a rolled grazing view) the carried direction stays.
	FVector F, R;
	float Trust = 1.f;
	if (Tuning.bExactScreenDir)
	{
		const float Fit = MakeExactScreenBasis(N, Axis, F, R, Tuning.bJunctionExactBehind);
		Trust = Fit <= 0.f ? 0.f : FMath::SmoothStep(Tuning.ExactMinFit, FMath::Max(Tuning.ExactFullFit, Tuning.ExactMinFit + 0.001f), Fit);
	}
	else
	{
		MakeScreenBasis(N, Axis, F, R, 0);
	}
	if (Trust <= 0.f || F.IsNearlyZero() || R.IsNearlyZero()) return;
	// Where the held stick points now, carried and as read; the basis turns as one rotation about the normal by the
	// fraction of the angle between them, so its two axes keep their angle and never meet. A reading that is mirrored
	// against the carried basis (seen through the wood) is not copied: only the held stick's direction converges, the
	// carried handedness stays, so a diagonal never cancels or flips mid-turn.
	const FVector HeldWish = (HeldFwd * MoveInput.Y + HeldRight * MoveInput.X).GetSafeNormal();
	const FVector ReadWish = (F * MoveInput.Y + R * MoveInput.X).GetSafeNormal();
	if (HeldWish.IsNearlyZero() || ReadWish.IsNearlyZero()) return;
	const FVector A = ProjectOnPlane(HeldWish, N).GetSafeNormal(), B = ProjectOnPlane(ReadWish, N).GetSafeNormal();
	if (A.IsNearlyZero() || B.IsNearlyZero()) return;
	const double Angle = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(A, B), N), FVector::DotProduct(A, B));
	if (Tuning.bJunctionGate)
	{
		// Only as far as the carried direction disagrees with the reading: one that is already right stays as it is.
		Trust *= FMath::SmoothStep(Tuning.JunctionGateFromDeg, FMath::Max(Tuning.JunctionGateFullDeg, Tuning.JunctionGateFromDeg + 1.f), (float)FMath::RadiansToDegrees(FMath::Abs(Angle)));
		if (Trust <= 0.f) return;
	}
	// Exponential in time with the trust inside the rate, so the share closed per second does not depend on the frame rate.
	const double Alpha = 1.0 - FMath::Exp(-FMath::Max(Tuning.JunctionFollowRate, 0.f) * Trust * Step);
	const FQuat Turn(N, Angle * Alpha);
	HeldFwd = ProjectOnPlane(Turn.RotateVector(HeldFwd), N).GetSafeNormal();
	HeldRight = ProjectOnPlane(Turn.RotateVector(HeldRight), N).GetSafeNormal();
	JunctionWeightUsed = Trust;
}

int32 UAntMovementComponent::ChooseSnap(const FVector& Dir, const FVector& A, const FVector& Around, int32 Current) const
{
	const FVector Cands[4] = { A, -A, Around, -Around };
	int32 Best = 0;
	double BestScore = -2.0;
	for (int32 k = 0; k < 4; ++k)
	{
		const double S = FVector::DotProduct(Dir, Cands[k]);
		if (S > BestScore)
		{
			BestScore = S;
			Best = k;
		}
	}
	if (Current >= 0 && Current < 4 && BestScore <= FVector::DotProduct(Dir, Cands[Current]) + Tuning.SnapStickiness) return Current;
	return Best;
}

void UAntMovementComponent::GetWishDebug(FVector& OutHeld, FVector& OutFresh) const
{
	OutHeld = OutFresh = FVector::ZeroVector;
	if (MoveInput.SizeSquared() <= 0.01) return;
	if (!HeldFwd.IsNearlyZero()) OutHeld = (HeldFwd * MoveInput.Y + HeldRight * MoveInput.X).GetSafeNormal();
	// The branch axis at the ant, as TickWalking finds it.
	FVector Axis = FVector::ZeroVector;
	if (Tree.IsValid() && Tree->GetSkeleton().Branches.IsValidIndex(CurrentBranch))
	{
		const FTreeBranch& B = Tree->GetSkeleton().Branches[CurrentBranch];
		int32 Nearest = 0;
		double Best = TNumericLimits<double>::Max();
		for (int32 i = 0; i < B.Samples.Num(); ++i)
		{
			const double D2 = FVector::DistSquared(Pos, B.Samples[i]);
			if (D2 < Best) { Best = D2; Nearest = i; }
		}
		if (B.Samples.Num() > 1)
		{
			const int32 Lo = FMath::Max(Nearest - 1, 0), Hi = FMath::Min(Nearest + 1, B.Samples.Num() - 1);
			Axis = (B.Samples[Hi] - B.Samples[Lo]).GetSafeNormal();
		}
	}
	FVector F, R;
	MakeScreenBasis(SurfaceNormal, Axis, F, R);
	OutFresh = (F * MoveInput.Y + R * MoveInput.X).GetSafeNormal();
}

FVector UAntMovementComponent::PreviewWish(const FVector2D& Input, const FVector& N, const FVector& Axis, float BranchBlend, float RadiusHere, float DistToEnd) const
{
	const double InputMag = FMath::Min(Input.Size(), 1.0);
	if (InputMag < 0.05) return FVector::ZeroVector;
	FVector AP = Axis.IsNearlyZero() ? FVector::ZeroVector : ProjectOnPlane(Axis, N);
	const double APLen = AP.Size();
	const FVector A = APLen > 1e-3 ? AP / APLen : FVector::ZeroVector;
	const double TipFade = FMath::Clamp(APLen / 0.6, 0.0, 1.0);
	const double AroundRate = FMath::Clamp(RadiusHere / 30.0, 0.2, 1.0);
	if (Tuning.ControlStyle == 0)
	{
		FVector F = HeldFwd, R = HeldRight;
		if (F.IsNearlyZero()) MakeScreenBasis(N, Axis, F, R);
		const FVector Raw = (F * Input.Y + R * Input.X).GetSafeNormal() * InputMag;
		if (BranchBlend <= 0.f || A.IsNearlyZero() || !Tuning.bSnapOnBranches) return Raw;
		const FVector Around = FVector::CrossProduct(N, A).GetSafeNormal();
		// The live snap applies to the live stick; a pretend input picks its own.
		const int32 Choice = ChooseSnap(Raw.GetSafeNormal(), A, Around, Input.Equals(MoveInput, 0.05) ? SnapChoice : -1);
		FVector Target;
		if (Choice <= 1) Target = A * ((Choice == 0 ? 1.0 : -1.0) * InputMag * TipFade * (Choice == 0 ? FMath::Clamp(DistToEnd / 50.0, 0.15, 1.0) : 1.0));
		else Target = Around * ((Choice == 2 ? 1.0 : -1.0) * InputMag * AroundRate * TipFade);
		return FMath::Lerp(Raw, Target, (double)BranchBlend);
	}
	// Steering wheel (ControlStyle 1): camera-relative, with W along the branch end picked at press and A/D round it.
	FVector2D Saved = Input;
	const double Facing = FMath::Clamp(-FVector::DotProduct(CamForward, N) * 2.0, 0.0, 1.0);
	const FVector RawFwd = ProjectOnPlane(CamForward, N) + ProjectOnPlane(CamUp, N) * Facing;
	const FVector CamRight = FVector::CrossProduct(CamUp, CamForward);
	FVector Fwd = RawFwd.GetSafeNormal(), Right = FVector::CrossProduct(N, Fwd);
	if (FVector::DotProduct(Right, CamRight) < 0.0) Right = -Right;
	const FVector Cam = (Fwd * (Saved.Y * FMath::Clamp(RawFwd.Size() / 0.35, 0.0, 1.0)) + Right * Saved.X).GetClampedToMaxSize(1.0);
	if (BranchBlend <= 0.f || A.IsNearlyZero()) return Cam;
	FVector Away = WheelAway;
	if (Away.IsNearlyZero())
	{
		double S = FVector::DotProduct(Axis, CamForward) + 0.7 * FVector::DotProduct(Axis, CamUp);
		if (FMath::Abs(S) < 0.15) S = FVector::DotProduct(Axis, Forward);
		Away = S >= 0.0 ? Axis : -Axis;
	}
	double X = Saved.X, Y = Saved.Y;
	if (FMath::Abs(X) < 0.35 * FMath::Abs(Y)) X = 0.0;
	if (FMath::Abs(Y) < 0.35 * FMath::Abs(Saved.X)) Y = 0.0;
	const int32 Sense = (Saved.Y >= 0.0 ? 1 : -1) * (FVector::DotProduct(Away, Axis) >= 0.0 ? 1 : -1);
	const FVector Clockwise = FVector::CrossProduct(N, Away).GetSafeNormal();
	return FMath::Lerp(Cam, A * (Sense * FMath::Abs(Y) * TipFade) + Clockwise * (X * AroundRate * TipFade), (double)BranchBlend);
}

void UAntMovementComponent::UpdateInputViz(float Dt, const FVector& Axis, float RadiusHere, float ThinBlend, float BranchBlend, bool bWheel, bool bWantsMove,
	const FVector& LastWish, const FVector& LastIntent, float DistToEnd)
{
	const APawn* PawnOwner = Cast<APawn>(GetOwner());
	if (!PawnOwner || !PawnOwner->IsPlayerControlled()) return;
	APlayerController* PC = Cast<APlayerController>(PawnOwner->GetController());
	UWorld* World = GetWorld();
	if (!World || !PC) return;
	FControlTrace& T = GControlTrace.FindOrAdd(this);
	const double Now = World->GetTimeSeconds();
	const FVector N = SurfaceNormal;
	const bool bWalking = State == EAntState::Walking;
	const bool bScreen = Tuning.ControlStyle == 0;
	int32 Level = -9;
	if (Tree.IsValid() && Tree->GetSkeleton().Branches.IsValidIndex(CurrentBranch)) Level = Tree->GetSkeleton().Branches[CurrentBranch].Level;

	// The rule in charge, in words and colour.
	FString Rule;
	FColor RuleColor = FColor::Cyan;
	if (bScreen)
	{
		const TCHAR* Snap = (SnapChoice == 0 || SnapChoice == 1) ? TEXT("along") : (SnapChoice >= 2 ? TEXT("around") : TEXT("free"));
		if (BranchBlend >= 0.99f) { Rule = FString::Printf(TEXT("screen direction, branch: %s"), Snap); RuleColor = FColor::Orange; }
		else if (BranchBlend > 0.01f) { Rule = FString::Printf(TEXT("screen direction, %d%% branch (%s)"), FMath::RoundToInt(BranchBlend * 100.f), Snap); RuleColor = FColor::Yellow; }
		else { Rule = TEXT("screen direction, free"); }
		if (Tuning.bExactScreenDir) Rule += TEXT(", exact mapping");
	}
	else if (bWantsMove && !bWheel && ThinBlend > 0.01f) { Rule = TEXT("thin-branch rules (gentle stick)"); RuleColor = FColor::Magenta; }
	else if (BranchBlend >= 0.99f) { Rule = TEXT("steering wheel"); RuleColor = FColor::Orange; }
	else if (BranchBlend > 0.01f) { Rule = FString::Printf(TEXT("mix: wheel %d%%, camera %d%%"), FMath::RoundToInt(BranchBlend * 100.f), 100 - FMath::RoundToInt(BranchBlend * 100.f)); RuleColor = FColor::Yellow; }
	else { Rule = TEXT("camera-relative"); }
	if (!bWalking) { Rule = FString::Printf(TEXT("%s (no stick control)"), *UEnum::GetValueAsString(State)); RuleColor = FColor::Silver; }

	auto ScreenDir = [&](const FVector& Dir) -> FVector2D
	{
		FVector2D S0, S1;
		if (Dir.IsNearlyZero() || !PC->ProjectWorldLocationToScreen(Pos, S0) || !PC->ProjectWorldLocationToScreen(Pos + Dir.GetSafeNormal() * 30.0, S1)) return FVector2D::ZeroVector;
		return (S1 - S0).GetSafeNormal();
	};
	auto Angle2D = [](const FVector2D& P, const FVector2D& Q) -> double
	{
		if (P.IsNearlyZero() || Q.IsNearlyZero()) return 0.0;
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(P, Q), -1.0, 1.0)));
	};
	const FVector FwdPreview = bWalking ? PreviewWish(FVector2D(0.0, 1.0), N, Axis, BranchBlend, RadiusHere, DistToEnd) : FVector::ZeroVector;
	const FVector2D FwdScreen = ScreenDir(FwdPreview);
	const double CamTurn = Dt > 0.f ? FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(CamForward, T.LastCamForward), -1.0, 1.0))) / Dt : 0.0;
	T.LastCamForward = CamForward;

	// Control trace 1: every junction crossing while the stick is held (at most three lines a second).
	if (CurrentBranch != T.LastBranch)
	{
		if (bWantsMove && bWalking && T.LastBranch != INDEX_NONE && CurrentBranch != INDEX_NONE)
		{
			if (Now - T.LastJunctionLog >= 1.0)
			{
				T.LastJunctionLog = Now;
				T.JunctionLogsThisSecond = 0;
			}
			if (++T.JunctionLogsThisSecond <= 3)
			{
				UE_LOG(LogLeafline, Log, TEXT("Control trace: onto branch %d (level %d, r %.0f cm, %s) from branch %d (r %.0f cm, %s); forward moved %.0f deg on screen; stick (%.2f, %.2f)"),
					CurrentBranch, Level, RadiusHere, *Rule, T.LastBranch, T.LastRadius, *T.LastRule, Angle2D(T.LastFwdScreen, FwdScreen), MoveInput.X, MoveInput.Y);
			}
		}
		T.LastBranch = CurrentBranch;
	}
	T.LastRadius = RadiusHere;
	T.LastRule = Rule;
	T.LastFwdScreen = FwdScreen;

	// Control trace 2: the ant has moved more than 60 degrees away from the stick's direction on screen for a third of
	// a second (at most a line a second).
	const FVector2D StickScreen = FVector2D(MoveInput.X, -MoveInput.Y).GetSafeNormal();
	const FVector2D MoveScreen = ScreenDir(Velocity.SizeSquared() > 100.0 ? Velocity : FVector::ZeroVector);
	const double Off = Angle2D(StickScreen, MoveScreen);
	if (bWantsMove && bWalking && !MoveScreen.IsNearlyZero() && Off > 60.0)
	{
		if (T.OffSince < 0.0) T.OffSince = Now;
		if (Now - T.OffSince > 0.33 && Now - T.LastOffLog > 1.0)
		{
			T.LastOffLog = Now;
			UE_LOG(LogLeafline, Log, TEXT("Control trace: moving %.0f deg off the stick's screen direction for %.1f s: %s, branch %d (level %d, r %.0f cm), stick (%.2f, %.2f), snapshot %s, camera turning %.0f deg/s"),
				Off, Now - T.OffSince, *Rule, CurrentBranch, Level, RadiusHere, MoveInput.X, MoveInput.Y, HeldFwd.IsNearlyZero() ? TEXT("none") : TEXT("held"), CamTurn);
		}
	}
	else
	{
		T.OffSince = -1.0;
	}

	// Leaf.ScreenDirLog: where W/A/S/D point on screen under both mappings (the raw held basis; the snap is off by default).
	if (LeafDebug::ScreenDirLogs > 0 && bWalking && bScreen)
	{
		--LeafDebug::ScreenDirLogs;
		auto Deg = [&](const FVector& Dir) -> double
		{
			const FVector2D S = ScreenDir(Dir);
			if (S.IsNearlyZero()) return -1.0;
			const double A = FMath::RadiansToDegrees(FMath::Atan2(-S.Y, S.X)); // screen y grows downward
			return A < 0.0 ? A + 360.0 : A;
		};
		auto Err = [](double Got, double Want) { return Got < 0.0 ? -1.0 : FMath::Abs(FMath::Fmod(Got - Want + 540.0, 360.0) - 180.0); };
		FString Parts;
		for (int32 Mode = 0; Mode <= 1; ++Mode)
		{
			FVector F, R;
			MakeScreenBasis(N, Axis, F, R, Mode);
			const double W = Deg(F), A = Deg(-R), S = Deg(-F), Dd = Deg(R);
			const double Worst = FMath::Max(FMath::Max(Err(W, 90.0), Err(A, 180.0)), FMath::Max(Err(S, 270.0), Err(Dd, 0.0)));
			Parts += FString::Printf(TEXT("%s W %.0f A %.0f S %.0f D %.0f (worst %.0f off)%s"), Mode == 0 ? TEXT("current:") : TEXT("exact:"),
				W, A, S, Dd, Worst, Mode == 0 ? TEXT("   ") : TEXT(""));
		}
		FVector EF, ER;
		const float Fit = MakeExactScreenBasis(N, Axis, EF, ER);
		const FVector Rel = (Pos - CamPos).GetSafeNormal();
		UE_LOG(LogLeafline, Log, TEXT("Screen dirs: %s; fit %.2f, view %.0f deg to the bark, branch %d (level %d, r %.0f cm), axis on screen %.0f deg, switch %s"),
			*Parts, Fit, FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(-FVector::DotProduct(Rel, N), -1.0, 1.0))), CurrentBranch, Level, RadiusHere,
			Deg(Axis), Tuning.bExactScreenDir ? TEXT("on") : TEXT("off"));
	}

	LeafDebug::InputVizLines.Reset();
	LeafDebug::InputVizLabels.Reset();
	if (!LeafDebug::bInputViz) return;
	// The view: where W / A / S / D would go from here (short paths over the bark), the live stick (white), the held
	// direction before the branch rules (thin cyan) and the actual movement (green).
	const FTreeField* Field = Tree.IsValid() ? &Tree->GetField() : nullptr;
	auto DrawPath = [&](const FVector& Dir, const FColor& Col, float Radius, const TCHAR* Label)
	{
		if (Dir.IsNearlyZero() || !Field) return;
		FVector P = Pos, Nn = N, D = Dir.GetSafeNormal();
		const double StepLen = 10.0 * FMath::Clamp(Dir.Size(), 0.2, 1.0);
		for (int32 i = 0; i < 6; ++i)
		{
			FVector Q = P + D * StepLen, Qn;
			double Err = 0.0;
			if (!Field->Project(Q, Qn, Tuning.RideHeight, &Err)) break;
			// With depth: a path that goes over an edge and round the back disappears there instead of seeming to cross the
			// front (the end marker stays on top).
			DrawDebugLine(World, P + Nn * 2.0, Q + Qn * 2.0, Col, false, -1.f, SDPG_World, 1.0f);
			D = ProjectOnPlane(FQuat::FindBetweenNormals(Nn, Qn).RotateVector(D), Qn).GetSafeNormal();
			P = Q;
			Nn = Qn;
		}
		DrawDebugSphere(World, P + Nn * 1.5, Radius, 8, Col, false, -1.f, SDPG_Foreground, 0.6f);
		if (Label) LeafDebug::InputVizLabels.Add({ P + Nn * (Radius + 4.0), Label, Col });
	};
	if (bWalking)
	{
		const FColor Dim(RuleColor.R / 2 + 40, RuleColor.G / 2 + 40, RuleColor.B / 2 + 40);
		// The labels say which reading the paths come from when it is not the exact mapping: the held one (taken at the
		// press) while the stick is held, else what a press now would read; so in a fallback the W path and its label
		// show where the ant will go and why.
		FVector LiveF, LiveR;
		MakeScreenBasis(N, Axis, LiveF, LiveR);
		const FString Tag = (bScreen && !HeldFwd.IsNearlyZero()) ? HeldTag : (bScreen ? ReadingTag() : FString());
		DrawPath(FwdPreview, RuleColor, 4.f, *(FString(TEXT("W")) + Tag));
		DrawPath(PreviewWish(FVector2D(0.0, -1.0), N, Axis, BranchBlend, RadiusHere, DistToEnd), Dim, 2.5f, *(FString(TEXT("S")) + Tag));
		DrawPath(PreviewWish(FVector2D(-1.0, 0.0), N, Axis, BranchBlend, RadiusHere, DistToEnd), Dim, 2.5f, *(FString(TEXT("A")) + Tag));
		DrawPath(PreviewWish(FVector2D(1.0, 0.0), N, Axis, BranchBlend, RadiusHere, DistToEnd), Dim, 2.5f, *(FString(TEXT("D")) + Tag));
		if (bWantsMove)
		{
			DrawPath(LastWish, FColor::White, 5.f, nullptr);
			DrawDebugLine(World, Pos + N * 2.0, Pos + N * 2.0 + LastIntent * 35.0, FColor::Cyan, false, -1.f, SDPG_Foreground, 0.4f);
		}
	}
	DrawDebugLine(World, Pos + N * 2.5, Pos + N * 2.5 + Velocity * 0.25, FColor::Green, false, -1.f, SDPG_Foreground, 1.2f);

	// Wind push (P3): the drift (orange, from the tip of the walk) and the speeds against the wind along the bark, on screen
	// and in the log every half second (the acceptance test reads these lines).
	if (!WindPush.IsNearlyZero())
	{
		const FVector Tip = Pos + N * 2.5 + Velocity * 0.25;
		DrawDebugLine(World, Tip, Tip + WindPush * 0.25, FColor::Orange, false, -1.f, SDPG_Foreground, 1.2f);
	}
	const FString SpeedLine = MakeWindSpeedLine();
	if (bWalking) LogWindSpeed(SpeedLine, Level, RadiusHere, Axis);
	LeafDebug::InputVizColor = RuleColor;
	LeafDebug::InputVizLines.Add(FString::Printf(TEXT("Input view (F3): %s"), *Rule));
	if (bScreen)
	{
		FVector LiveF, LiveR;
		MakeScreenBasis(N, Axis, LiveF, LiveR);
		LeafDebug::InputVizLines.Add(FString::Printf(TEXT("a press now reads: %s%s"), *DescribeReading(),
			HeldFwd.IsNearlyZero() ? TEXT("") : *FString::Printf(TEXT("   held since the press:%s"), HeldTag.IsEmpty() ? TEXT(" exact") : *HeldTag)));
	}
	LeafDebug::InputVizLines.Add(FString::Printf(TEXT("branch %d (level %d), radius %.0f cm   branch rules %d%%   snapshot %s"),
		CurrentBranch, Level, RadiusHere, FMath::RoundToInt(BranchBlend * 100.f), bScreen ? (HeldFwd.IsNearlyZero() ? TEXT("none (live camera)") : TEXT("held")) : TEXT("n/a")));
	LeafDebug::InputVizLines.Add(FString::Printf(TEXT("stick (%.2f, %.2f)   camera turning %.0f deg/s   ControlStyle %d, snap on branches %s"),
		MoveInput.X, MoveInput.Y, CamTurn, Tuning.ControlStyle, Tuning.bSnapOnBranches ? TEXT("on") : TEXT("off")));
	LeafDebug::InputVizLines.Add(TEXT("white: your stick   cyan: held direction   green: actual movement   W/A/S/D: where each would go"));
	LeafDebug::InputVizLines.Add(FString::Printf(TEXT("orange: wind push   %s"), *SpeedLine));
}

FString UAntMovementComponent::MakeWindSpeedLine() const
{
	const FVector N = SurfaceNormal;
	const FVector UpwindAlong = ProjectOnPlane(-WindPushDir, N);
	auto FromUpwind = [&](const FVector& V) -> FString
	{
		if (V.SizeSquared() < 25.0) return TEXT("-");
		if (UpwindAlong.SizeSquared() < 1e-4) return TEXT("square on");
		return FString::Printf(TEXT("%.0f deg"), FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(V.GetSafeNormal(), UpwindAlong.GetSafeNormal()), -1.0, 1.0))));
	};
	// Rooted states (gripping) neither walk nor drift, whatever Velocity last held.
	const bool bMoving = State == EAntState::Walking;
	const FVector Walk = bMoving ? Velocity : FVector::ZeroVector;
	const FVector Net = Walk + WindPush;
	return FString::Printf(TEXT("walk %.0f cm/s at %s, wind push %.0f (target %.0f), net %.0f cm/s at %s from upwind; exposure %.2f, force/hold %.2f"),
		Walk.Size(), *FromUpwind(Walk), WindPush.Size(), WindPushTarget.Size(), Net.Size(), *FromUpwind(Net), WindPushExposure, WindPushRatio);
}

void UAntMovementComponent::LogWindSpeed(const FString& SpeedLine, int32 Level, float RadiusHere, const FVector& Axis)
{
	// Every half second for the player's ant while the input view is on: the speeds, and how fast the ant really moved
	// since the last line (its displacement over the bark, so a test sees the walk and the drift together).
	const APawn* PawnOwner = Cast<APawn>(GetOwner());
	const UWorld* World = GetWorld();
	if (!PawnOwner || !PawnOwner->IsPlayerControlled() || !World) return;
	FControlTrace& T = GControlTrace.FindOrAdd(this);
	const double Now = World->GetTimeSeconds();
	if (Now - T.LastSpeedLog < 0.5) return;
	const double Span = Now - T.LastSpeedLog;
	const double Measured = Span < 1.0 ? FVector::Dist(Pos, T.LastSpeedPos) / Span : -1.0;
	T.LastSpeedLog = Now;
	T.LastSpeedPos = Pos;
	// Headway: the net motion against the drift (positive: full input gains on it), and on a branch where the ant is round
	// it from the windward line (0 windward, 180 lee), so a test sees an ant pushed round a twig or working back against it.
	const bool bMoving = State == EAntState::Walking;
	const FVector Net = (bMoving ? Velocity : FVector::ZeroVector) + WindPush;
	const double Headway = WindPush.IsNearlyZero() ? 0.0 : -FVector::DotProduct(Net, WindPush.GetSafeNormal());
	FString Round = TEXT("-");
	if (!Axis.IsNearlyZero())
	{
		const FVector A = Axis.GetSafeNormal();
		const FVector Out = ProjectOnPlane(SurfaceNormal, A).GetSafeNormal(), Windward = ProjectOnPlane(-WindPushDir, A).GetSafeNormal();
		if (!Out.IsNearlyZero() && !Windward.IsNearlyZero())
		{
			Round = FString::Printf(TEXT("%.0f deg"), FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Out, Windward), -1.0, 1.0))));
		}
	}
	UE_LOG(LogLeafline, Log, TEXT("Input view speed: %s; measured %.0f cm/s, %s, stick (%.2f, %.2f), branch %d (level %d, r %.0f cm), against the push %+.0f cm/s, round the branch %s from windward"),
		*SpeedLine, Measured, *UEnum::GetValueAsString(State), MoveInput.X, MoveInput.Y, CurrentBranch, Level, RadiusHere, Headway, *Round);
}

FVector UAntMovementComponent::CapWindPush(const FVector& Drift, const FVector& N, const FVector& Axis, float RadiusHere, float CarryFactor) const
{
	// P3 review: the drift is at most WindPushCounterShare of what full input moves the ant: along a branch the walk, round
	// it the lap limit (MaxLapsPerSecond laps a second: 25 cm/s on a 4 cm twig), so full input always makes headway.
	// The base walk (no sprint, no trail boost) is what any player has.
	if (WindPushCounterShare <= 0.f || Drift.IsNearlyZero()) return Drift;
	const double Base = FMath::Max(Tuning.WalkSpeed * CarryFactor, 1.f);
	const double MaxTotal = WindPushCounterShare * Base;
	const FVector AlongDir = Axis.IsNearlyZero() ? FVector::ZeroVector : ProjectOnPlane(Axis, N).GetSafeNormal();
	if (AlongDir.IsNearlyZero()) return Drift.GetClampedToMaxSize(MaxTotal);
	const FVector RoundDir = FVector::CrossProduct(N, AlongDir).GetSafeNormal();
	double RoundFull = Base;
	if (Tuning.MaxLapsPerSecond > 0.f && RadiusHere < 1.0e5f) RoundFull = FMath::Min(RoundFull, Tuning.MaxLapsPerSecond * 2.0 * PI * RadiusHere);
	const double MaxRound = WindPushCounterShare * RoundFull;
	const double A = FVector::DotProduct(Drift, AlongDir);
	const double R = FMath::Clamp(FVector::DotProduct(Drift, RoundDir), -MaxRound, MaxRound);
	return (AlongDir * A + RoundDir * R).GetClampedToMaxSize(MaxTotal);
}

void UAntMovementComponent::TickWalking(float Dt)
{
	const FTreeField* F = GetField();
	const bool bWantsMove = MoveInput.SizeSquared() > 0.01 || !DebugSteer.IsNearlyZero();
	UpdateStamina(Dt, bWantsMove);

	const float CarryFactor = FMath::Clamp(1.f - Tuning.SpeedLossPerMass * CarriedMass, Tuning.MinCarrySpeedFactor, 1.f);
	TrailBoost = FMath::FInterpTo(TrailBoost, bOnTrail ? Tuning.TrailSpeedMultiplier : 1.f, Dt, 4.f);
	const float Speed = Tuning.WalkSpeed * CarryFactor * TrailBoost * (bSprinting ? Tuning.SprintMultiplier : 1.f);
	FVector N = SurfaceNormal;
	const FVector Start = Pos;
	double MaxErr = 0.0;

	// Thin branches: walk along the axis like a tightrope instead of spiralling round it. The input picks the
	// direction; when it points across the branch the last direction is kept (SpareInt holds the sign).
	FVector Axis = FVector::ZeroVector;
	float ThinBlend = 0.f;
	float RadiusHere = 1.0e6f;
	float DistToEnd = 1.0e6f;
	if (Tree.IsValid())
	{
		const TArray<FTreeBranch>& Branches = Tree->GetSkeleton().Branches;
		if (Branches.IsValidIndex(CurrentBranch))
		{
			const FTreeBranch& B = Branches[CurrentBranch];
			int32 Nearest = 0;
			double Best = TNumericLimits<double>::Max();
			for (int32 i = 0; i < B.Samples.Num(); ++i)
			{
				const double D2 = FVector::DistSquared(Pos, B.Samples[i]);
				if (D2 < Best)
				{
					Best = D2;
					Nearest = i;
				}
			}
			const int32 Lo = FMath::Max(Nearest - 1, 0), Hi = FMath::Min(Nearest + 1, B.Samples.Num() - 1);
			Axis = (B.Samples[Hi] - B.Samples[Lo]).GetSafeNormal();
			ThinBlend = 1.f - FMath::SmoothStep(15.f, 70.f, B.SampleRadius[Nearest]);
			RadiusHere = B.SampleRadius[Nearest];
			DistToEnd = B.Length() - B.SampleDist[Nearest];
		}
	}
	// The steering wheel reaches further than the old thin-branch rules: on mid-size limbs (up to about 2 m radius)
	// camera-relative "right" still pointed into the wood at the silhouette and the ant stalled at the tangent point.
	const float WheelBlend = Tuning.bSteeringWheel ? FMath::Max(ThinBlend, 1.f - FMath::SmoothStep(Tuning.WheelFullRadius, FMath::Max(Tuning.WheelFadeRadius, Tuning.WheelFullRadius + 1.f), RadiusHere)) : 0.f;
	if (ThinBlend <= 0.f && WheelBlend <= 0.f)
	{
		SpareInt = 0;
		AroundSign = 0;
	}
	// Steering wheel: fix which way along the branch W means when the stick is first held on a thin branch and keep it
	// until the stick is let go. Onto the next branch it carries over by continuity.
	// Screen-direction controls (ControlStyle 0): branches resolve the held screen direction into along or around over
	// the same radii as the wheel; the snapshot of the camera is taken or kept here, once a frame.
	const bool bScreen = Tuning.ControlStyle == 0;
	const float BranchBlend = bScreen
		? 1.f - FMath::SmoothStep(Tuning.SnapFullRadius, FMath::Max(Tuning.SnapFadeRadius, Tuning.SnapFullRadius + 1.f), RadiusHere)
		: WheelBlend;
	if (bScreen)
	{
		UpdateHeldInput(Dt, N, Axis);
	}
	else
	{
		HeldFwd = HeldRight = FVector::ZeroVector;
		SnapChoice = -1;
	}
	if (!bScreen && Tuning.bSteeringWheel && WheelBlend > 0.f && MoveInput.SizeSquared() > 0.04 && !Axis.IsNearlyZero())
	{
		if (WheelAway.IsNearlyZero())
		{
			double S = FVector::DotProduct(Axis, CamForward) + 0.7 * FVector::DotProduct(Axis, CamUp);
			if (FMath::Abs(S) < 0.15) S = FVector::DotProduct(Axis, Forward); // branch across the screen: the way the ant faces
			WheelAway = S >= 0.0 ? Axis : -Axis;
		}
		else
		{
			WheelAway = FVector::DotProduct(Axis, WheelAway) >= 0.0 ? Axis : -Axis;
		}
	}
	else
	{
		WheelAway = FVector::ZeroVector;
	}
	const bool bWheel = !WheelAway.IsNearlyZero();
	FVector LastWish = FVector::ZeroVector, LastIntent = FVector::ZeroVector;

	// Wind push (P3): a separate drift on top of the walk, eased toward what the wind wants (the pawn sets the target, or
	// stops it at once); none walking home after a fall. Held to what full input can counter on this branch.
	{
		const FVector PushTarget = State == EAntState::Walking ? CapWindPush(ProjectOnPlane(WindPushTarget, N), N, Axis, RadiusHere, CarryFactor) : FVector::ZeroVector;
		const double Blend = 1.0 - FMath::Exp(-FMath::Max(WindPushRate, 0.f) * Dt);
		WindPush = CapWindPush(ProjectOnPlane(WindPush + (PushTarget - WindPush) * Blend, N), N, Axis, RadiusHere, CarryFactor);
		if (PushTarget.IsNearlyZero() && WindPush.SizeSquared() < 0.25) WindPush = FVector::ZeroVector;
	}
	const double Expected = FMath::Max(Velocity.Size() + WindPush.Size(), (double)Speed) * Dt;
	int32 Steps = FMath::Clamp(FMath::CeilToInt(Expected / FMath::Max(Tuning.MaxSubstep, 1.f)), 1, 24);
	// The drift never moves the ant more than WindPushStepRadius of the branch radius in one substep (a 100 ms frame moved
	// it 6.5 cm at once, more than a twig's radius). On the thinnest twig in a very long frame, less drift rather than a skip.
	if (WindPushStepRadius > 0.f && !WindPush.IsNearlyZero() && RadiusHere < 1.0e5f)
	{
		const double MaxStep = FMath::Max((double)WindPushStepRadius * RadiusHere, 0.05);
		const double DriftStep = WindPush.Size() * Dt;
		Steps = FMath::Clamp(FMath::Max(Steps, FMath::CeilToInt(DriftStep / MaxStep)), 1, 24);
		if (DriftStep / Steps > MaxStep) WindPush *= MaxStep * Steps / DriftStep;
	}
	const float H = Dt / Steps;

	for (int32 s = 0; s < Steps; ++s)
	{
		FVector Wish;
		if (State == EAntState::WalkingHome)
		{
			Wish = HomeWish(N);
		}
		else if (bScreen && !HeldFwd.IsNearlyZero())
		{
			// The held screen direction, carried along the bark since the stick was pushed.
			const FVector Raw = HeldFwd * MoveInput.Y + HeldRight * MoveInput.X;
			Wish = Raw.SizeSquared() > 1e-4 ? Raw.GetSafeNormal() * FMath::Min(MoveInput.Size(), 1.0) : ComputeWish(N);
		}
		else
		{
			Wish = ComputeWish(N);
		}
		LastIntent = Wish;
		const bool bBranchRules = bScreen ? (BranchBlend > 0.f && !Axis.IsNearlyZero()) : (ThinBlend > 0.f || bWheel);
		if (bBranchRules && bWantsMove && State == EAntState::Walking)
		{
			// At a branch tip the axis turns into the surface normal; fade the push there so the ant comes to rest at
			// the tip instead of overshooting the apex back and forth.
			const FVector AP = ProjectOnPlane(Axis, N);
			const double APLen = AP.Size();
			// Exactly on the apex the axis has no direction along the surface; use the body's facing, which points the
			// way the ant came up, so reversing still leads back down.
			const FVector A = APLen > 1e-3 ? AP / APLen : ProjectOnPlane(Forward, N).GetSafeNormal();
			const double TipFade = FMath::Clamp(APLen / 0.6, 0.0, 1.0);
			if (!A.IsNearlyZero())
			{
				const double InputMag = FMath::Min(MoveInput.Size(), 1.0);
				// Tip latch, in spare members: SpareVector = (stick direction when the ant settled at the apex, 1) or
				// zero; SpareFloat = 1 while leaving the apex. Both clear once the ant is off the rounded tip.
				const FVector2D Stick = MoveInput.GetSafeNormal();
				if (TipFade >= 1.0)
				{
					SpareVector = FVector::ZeroVector;
					SpareFloat = 0.f;
				}
				if (SpareVector.Z > 0.5)
				{
					// Settled at the apex: hold until the stick turns round, then leave at full push. (There the faded
					// push is near zero in both directions, so without this the ant could never get off again.)
					if (FVector2D::DotProduct(Stick, FVector2D(SpareVector.X, SpareVector.Y)) < 0.0)
					{
						SpareVector = FVector::ZeroVector;
						SpareFloat = 1.f;
					}
					SpareInt = SpareFloat > 0.f ? -1 : 1;
				}
				else if (SpareFloat > 0.f)
				{
					SpareInt = -1;
				}
				else if (bScreen)
				{
					// Screen direction on a branch: along or around, whichever is closer to the held direction.
					const FVector Ar = FVector::CrossProduct(N, A).GetSafeNormal();
					if (Tuning.bSnapOnBranches && TipFade >= 1.0)
					{
						SnapChoice = ChooseSnap(Wish.GetSafeNormal(), A, Ar, SnapChoice);
						// Walking along: the held direction bends with the twig, so a curving twig stays "along" and the next
						// twig is joined by continuity (it is not re-judged against a direction the twig has turned away from).
						if (SnapChoice <= 1 && !HeldFwd.IsNearlyZero())
						{
							const FVector Cand = SnapChoice == 0 ? A : -A;
							const FQuat Align = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Wish.GetSafeNormal(), Cand), (double)BranchBlend);
							HeldFwd = ProjectOnPlane(Align.RotateVector(HeldFwd), N).GetSafeNormal();
							HeldRight = ProjectOnPlane(Align.RotateVector(HeldRight), N).GetSafeNormal();
						}
					}
					if (SnapChoice == 0 || SnapChoice == 1)
					{
						SpareInt = SnapChoice == 0 ? 1 : -1;
					}
					else if (SpareInt == 0)
					{
						SpareInt = FVector::DotProduct(Wish, A) >= 0.0 ? 1 : -1;
					}
					if (SpareInt > 0 && TipFade < 0.3 && SnapChoice <= 1) SpareVector = FVector(Stick.X, Stick.Y, 1.0);
				}
				else if (bWheel)
				{
					// W heads the way WheelAway points, S the other way; pure A/D keeps the last sense.
					if (FMath::Abs(MoveInput.Y) > 0.35 * FMath::Abs(MoveInput.X))
					{
						const int32 AwaySign = FVector::DotProduct(WheelAway, Axis) >= 0.0 ? 1 : -1;
						SpareInt = (MoveInput.Y >= 0.0 ? 1 : -1) * AwaySign;
					}
					else if (SpareInt == 0)
					{
						SpareInt = FVector::DotProduct(Forward, A) >= 0.0 ? 1 : -1;
					}
					if (SpareInt > 0 && TipFade < 0.3) SpareVector = FVector(Stick.X, Stick.Y, 1.0);
				}
				else
				{
					const double Along = FVector::DotProduct(Wish, A);
					if (FMath::Abs(Along) > 0.25 * InputMag)
					{
						SpareInt = Along >= 0.0 ? 1 : -1;
					}
					else if (SpareInt == 0)
					{
						SpareInt = FVector::DotProduct(Forward, A) >= 0.0 ? 1 : -1;
					}
					if (SpareInt > 0 && TipFade < 0.3) SpareVector = FVector(Stick.X, Stick.Y, 1.0);
				}
				// Heading for the free end of a thin branch: slow down over the last half metre so the rounded tip
				// (only a few cm of curve) is reached at a crawl, and fade the push over the cap so the ant comes to rest
				// at the apex instead of overshooting it back and forth.
				const double TipSlow = SpareInt > 0 ? FMath::Clamp(DistToEnd / 50.0, 0.15, 1.0) : 1.0;
				const double Fade = SpareFloat > 0.f ? 1.0 : TipFade;
				// Sideways input that is clearly meant (more than about 27 degrees off the branch) walks the ant round the
				// branch; small sideways parts are dropped, so walking along a thin branch never spirals. The sense of
				// rotation and the share of sideways input are taken when the stick settles on a direction and kept while it
				// holds it, so the ant goes all the way round, behind the branch too: there the screen-relative wish would
				// fade out at the silhouette and then point the other way. Not on the rounded tip.
				const FVector Around = FVector::CrossProduct(N, A).GetSafeNormal();
				const double AlongPart = FVector::DotProduct(Wish, A);
				const double AroundPart = FVector::DotProduct(Wish, Around);
				const double WishLen = Wish.Size();
				const FVector2D StickDir = MoveInput.GetSafeNormal();
				if (TipFade < 1.0 || StickDir.IsNearlyZero() || FVector2D::DotProduct(StickDir, AroundStick) < 0.7)
				{
					AroundSign = 0;
				}
				if (AroundSign == 0 && TipFade >= 1.0 && WishLen > 1e-3)
				{
					const double Frac = FMath::Abs(AroundPart) / WishLen;
					if (Frac > 0.45)
					{
						AroundSign = AroundPart >= 0.0 ? 1 : -1;
						AroundStick = StickDir;
						AroundKeep = (float)FMath::SmoothStep(0.45, 0.8, Frac);
					}
				}
				const double Keep = AroundSign != 0 ? AroundKeep : 0.0;
				// Round a thin twig at most about one lap a second: at full walking speed a 6 cm twig spun the ant (and the
				// view) round five times a second.
				const double AroundRate = FMath::Clamp(RadiusHere / 30.0, 0.2, 1.0);
				const double AlongMag = InputMag * (1.0 - Keep) + FMath::Abs(AlongPart) * Keep;
				if (bScreen)
				{
					// At the rounded tip the snap holds (the axis turns into the normal there); the latch decides the sense.
					const bool bLatch = SpareVector.Z > 0.5 || SpareFloat > 0.f;
					FVector Target;
					if (bLatch || SnapChoice == 0 || SnapChoice == 1) Target = A * (SpareInt * InputMag * Fade * TipSlow);
					else if (SnapChoice >= 2) Target = Around * ((SnapChoice == 2 ? 1.0 : -1.0) * InputMag * AroundRate * TipFade);
					else Target = Wish.GetSafeNormal() * InputMag; // no snapping: the held direction as it is
					Wish = FMath::Lerp(Wish, Target, (double)BranchBlend);
				}
				else if (bWheel)
				{
					// Steering wheel: Y along, X round (clockwise looking along WheelAway, i.e. as seen from behind). Each
					// axis is dropped when it is a small part of the input, so W alone never spirals and D alone never drifts.
					double X = MoveInput.X, Y = MoveInput.Y;
					if (FMath::Abs(X) < 0.35 * FMath::Abs(Y)) X = 0.0;
					if (FMath::Abs(Y) < 0.35 * FMath::Abs(MoveInput.X)) Y = 0.0;
					// UE is left-handed (X forward, Y right, Z up): up x forward = right, so on top of the branch D goes right.
					const FVector Clockwise = FVector::CrossProduct(N, WheelAway).GetSafeNormal();
					Wish = FMath::Lerp(Wish, A * (SpareInt * FMath::Abs(Y) * Fade * TipSlow) + Clockwise * (X * AroundRate * TipFade), (double)WheelBlend);
				}
				else
				{
					Wish = FMath::Lerp(Wish, A * (SpareInt * AlongMag * Fade * TipSlow) + Around * (AroundSign * InputMag * Keep * AroundRate), (double)ThinBlend);
				}
			}
		}

		// Screen direction on thin wood: going round is limited to MaxLapsPerSecond (walking along is not), so a diagonal on
		// a twig is a gentle spiral, not five laps a second.
		if (bScreen && State == EAntState::Walking && Tuning.MaxLapsPerSecond > 0.f && !Axis.IsNearlyZero() && RadiusHere < 1.0e5f && Speed > 1.f)
		{
			const FVector AlongDir = ProjectOnPlane(Axis, N).GetSafeNormal();
			if (!AlongDir.IsNearlyZero())
			{
				const FVector RoundDir = FVector::CrossProduct(N, AlongDir).GetSafeNormal();
				const double RoundPart = FVector::DotProduct(Wish, RoundDir);
				const double MaxRound = Tuning.MaxLapsPerSecond * 2.0 * PI * RadiusHere / Speed;
				if (FMath::Abs(RoundPart) > MaxRound) Wish -= RoundDir * (RoundPart - FMath::Sign(RoundPart) * MaxRound);
			}
		}

		// Soft boundary on the ground: turn the ant back toward the trunk.
		if (Tree.IsValid() && Pos.Z < 600.0)
		{
			FVector Out = Pos - Tree->GetSkeleton().TrunkBase;
			Out.Z = 0.0;
			const double R = Out.Size();
			if (R > Tuning.BoundaryRadius && R > UE_SMALL_NUMBER)
			{
				const FVector OutDir = Out / R;
				const double Push = FMath::Clamp((R - Tuning.BoundaryRadius) / FMath::Max(Tuning.BoundaryWidth, 1.f), 0.0, 1.0);
				const double Outward = FVector::DotProduct(Wish, OutDir);
				if (Outward > 0.0) Wish -= OutDir * Outward * Push;
				Wish += ProjectOnPlane(-OutDir, N).GetSafeNormal() * Push;
				Wish = Wish.GetClampedToMaxSize(1.0);
			}
		}

		// Test hook (Leaf.TrailRun): walk toward a world direction instead of the stick.
		if (!DebugSteer.IsNearlyZero() && State == EAntState::Walking) Wish = ProjectOnPlane(DebugSteer, N).GetSafeNormal();
		// A faded-out wish (at a tip, or where the camera direction vanishes) means "stay": stop cleanly.
		if (Wish.SizeSquared() < 0.01) Wish = FVector::ZeroVector;
		LastWish = Wish;
		const FVector Target = Wish * Speed;
		float Rate = Wish.IsNearlyZero() ? Tuning.Deceleration : Tuning.Acceleration;
		// Brake hard when the wish turns against the motion, so the ant never swings back and forth over a point.
		if (FVector::DotProduct(Target, Velocity) < 0.0) Rate = Tuning.Deceleration * 2.5f;
		Velocity = ProjectOnPlane(MoveTowards(Velocity, Target, Rate * H), N);
		const FVector Prev = Pos;
		// The walk plus the wind push (P3; zero unless FWindTuning::bEmptyPush pushes this ant).
		Pos += (Velocity + WindPush) * H;

		FVector NewN;
		double Err = 0.0;
		if (!F->Project(Pos, NewN, Tuning.RideHeight, &Err))
		{
			// Never commit a failed projection: stay on the last good pose and lose speed.
			++ProjFailCount;
			Pos = Prev;
			Velocity *= 0.5;
			WindPush *= 0.5;
			continue;
		}
		MaxErr = FMath::Max(MaxErr, Err);
		// Carry the velocity over the curve into the new tangent plane without losing speed; the held screen directions
		// ride along the same way, so a held stick keeps going straight over the bark.
		const FQuat Turn = FQuat::FindBetweenNormals(N, NewN);
		Velocity = ProjectOnPlane(Turn.RotateVector(Velocity), NewN);
		if (!WindPush.IsNearlyZero()) WindPush = ProjectOnPlane(Turn.RotateVector(WindPush), NewN);
		if (!HeldFwd.IsNearlyZero())
		{
			HeldFwd = ProjectOnPlane(Turn.RotateVector(HeldFwd), NewN).GetSafeNormal();
			HeldRight = ProjectOnPlane(Turn.RotateVector(HeldRight), NewN).GetSafeNormal();
		}
		N = NewN;
	}

	SurfaceNormal = N;
	LastProjError = MaxErr;
	F->Distance(Pos, &CurrentBranch);
	UpdateOrientation(Dt);
	if (State == EAntState::WalkingHome && FollowDiagDue(this, Pos, Dt))
	{
		const FVector GP = F->RawGradient(Pos);
		UE_LOG(LogLeafline, Log, TEXT("FollowDiag %s WalkingHome: pos %s (d %.2f, |g| %.2f, br %d) n %s; wish %s vel %s; steps %d maxerr %.2f fails %d"),
			*GetOwner()->GetName(), *Pos.ToCompactString(), F->Distance(Pos), GP.Size(), CurrentBranch, *N.ToCompactString(),
			*LastWish.ToCompactString(), *Velocity.ToCompactString(), Steps, MaxErr, ProjFailCount);
	}
	UpdateTelemetry(Dt, FVector::Dist(Start, Pos), bWantsMove);
	UpdateInputViz(Dt, Axis, RadiusHere, ThinBlend, BranchBlend, bWheel, bWantsMove, LastWish, LastIntent, DistToEnd);
}

void UAntMovementComponent::StartFollow(const TArray<FTrailPoint>& Points, int32 StartIndex, int32 Direction, EAntState FollowState, bool bInPlayerRide)
{
	if (Points.Num() < 2) return;
	FollowPoints = Points;
	FollowIndex = FMath::Clamp(StartIndex, 0, Points.Num() - 1);
	FollowFrac = 0.0;
	MaxFollowDev = 0.f;
	MaxFollowLag = 0.f;
	FollowDir = Direction >= 0 ? 1 : -1;
	bFollowFinished = false;
	FollowWait = 0.f;
	FollowLag = 0.0;
	SetState(FollowState);
	bPlayerRide = bInPlayerRide && FollowState == EAntState::Riding;
	bRideRampActive = bPlayerRide && IsRideRampOn();
	RideSpeedNow = Tuning.RideSpeed;
	FollowBranch.Reset();
	FollowForks.Reset();
	++FollowSerial;
	RideTime = 0.f;
	RideDist = 0.0;
	RideTop = 0.f;
	RideMaxLag = 0.0;
	RideSnaps0 = FollowSnaps;
	RideFails0 = ProjFailCount;
	RideEaseIndex = INDEX_NONE;
	for (int32& E : RideEases) E = 0;
	RideLogTimer = 0.f;
}

void UAntMovementComponent::LogRideEnd(EAntState NewState)
{
	if (!bPlayerRide) return;
	const TCHAR* Why = bFollowFinished ? TEXT("end of the trail")
		: NewState == EAntState::Walking ? (MoveInput.SizeSquared() > 0.04 ? TEXT("stepped off") : TEXT("let go"))
		: NewState == EAntState::Gripping ? TEXT("grip")
		: NewState == EAntState::Falling ? TEXT("blown off")
		: TEXT("state change");
	UE_LOG(LogLeafline, Log, TEXT("%s: ride over (%s): %.1f m in %.1f s, average %.0f cm/s, top %.0f cm/s, ramp %s; eased for %d junctions, %d forks, %d bends, %d end; %d snaps, %d projection fails, max lag %.0f cm"),
		*GetOwner()->GetName(), Why, RideDist / 100.0, RideTime, RideTime > 0.f ? RideDist / RideTime : 0.0, RideTop,
		bRideRampActive ? TEXT("on") : TEXT("off"), RideEases[1], RideEases[4], RideEases[2], RideEases[3], FollowSnaps - RideSnaps0,
		ProjFailCount - RideFails0, RideMaxLag);
	bPlayerRide = false;
	bRideRampActive = false;
}

double UAntMovementComponent::RideDistToSlow(double Window, int32& OutKind, int32& OutIndex)
{
	OutKind = 0;
	OutIndex = INDEX_NONE;
	const FTreeField* F = GetField();
	const int32 Num = FollowPoints.Num();
	const int32 First = FollowIndex + FollowDir;
	if (!F || !FollowPoints.IsValidIndex(FollowIndex) || !FollowPoints.IsValidIndex(First))
	{
		OutKind = 3;
		OutIndex = FollowIndex;
		return 0.0;
	}
	if (FollowBranch.Num() != Num) FollowBranch.Init(-2, Num);
	auto BranchAt = [&](int32 i)
	{
		if (FollowBranch[i] == -2)
		{
			int32 B = INDEX_NONE;
			F->Distance(FollowPoints[i].Pos, &B);
			FollowBranch[i] = B;
		}
		return FollowBranch[i];
	};
	// A chord of about 30 cm from point k (Step -1 or +1 along the array), for the bend test. It stops before a step
	// more than three times longer than what it has so far, so a short dogleg between two long straight steps (short
	// routes) is measured on its own instead of being smoothed away.
	auto Chord = [&](int32 k, int32 Step)
	{
		int32 j = k;
		double Acc = 0.0;
		for (int32 n = 0; n < 12 && FollowPoints.IsValidIndex(j + Step); ++n)
		{
			const double Seg = FVector::Dist(FollowPoints[j].Pos, FollowPoints[j + Step].Pos);
			if (Acc >= 5.0 && Seg > 3.0 * Acc) break;
			j += Step;
			Acc += Seg;
			if (Acc >= 30.0) break;
		}
		return FollowPoints[j].Pos - FollowPoints[k].Pos;
	};
	const bool bForks = Tuning.bRideEaseForks && FollowForks.Num() == Num;
	const bool bBends = Tuning.RideBendDeg < 179.f;
	const double CosBend = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(Tuning.RideBendDeg, 1.f, 179.f)));
	// The ant is FollowFrac along the segment from FollowIndex to First: measure from there.
	double Dist = -FollowFrac * FVector::Dist(FollowPoints[FollowIndex].Pos, FollowPoints[First].Pos);
	int32 Prev = BranchAt(FollowIndex);
	for (int32 k = First; FollowPoints.IsValidIndex(k); k += FollowDir)
	{
		Dist += FVector::Dist(FollowPoints[k - FollowDir].Pos, FollowPoints[k].Pos);
		if (Dist > Window) return Window;
		const int32 B = BranchAt(k);
		if (B != Prev) { OutKind = 1; OutIndex = k; return FMath::Max(Dist, 0.0); }
		Prev = B;
		if (bForks && FollowForks[k]) { OutKind = 4; OutIndex = k; return FMath::Max(Dist, 0.0); }
		if (!FollowPoints.IsValidIndex(k + FollowDir)) { OutKind = 3; OutIndex = k; return FMath::Max(Dist, 0.0); }
		if (bBends)
		{
			const FVector In = -Chord(k, -FollowDir), Out = Chord(k, FollowDir);
			if (In.SizeSquared() > 25.0 && Out.SizeSquared() > 25.0 && FVector::DotProduct(In.GetSafeNormal(), Out.GetSafeNormal()) < CosBend)
			{
				OutKind = 2;
				OutIndex = k;
				return FMath::Max(Dist, 0.0);
			}
		}
	}
	return Window;
}

float UAntMovementComponent::UpdateRideRamp(float Dt)
{
	const float Base = Tuning.RideSpeed;
	const float Top = FMath::Max(Tuning.RideTopSpeed, Base);
	const float Brake = FMath::Max(Tuning.RideBrake, 10.f);
	// Look as far ahead as braking from the top speed takes, plus the lead.
	const double Window = (double(Top) * Top - double(Base) * Base) / (2.0 * Brake) + Tuning.RideSlowLead + 50.0;
	int32 Kind = 0, Index = INDEX_NONE;
	const double ToSlow = RideDistToSlow(Window, Kind, Index);
	// Junctions and bends ease to RideJunctionSpeed (RideSpeed unless set higher), the end to RideSpeed.
	const float Slow = Kind == 3 ? Base : FMath::Clamp(Tuning.RideJunctionSpeed, Base, Top);
	const float Cap = Kind == 0 ? Top : (float)FMath::Sqrt(double(Slow) * Slow + 2.0 * Brake * FMath::Max(ToSlow - Tuning.RideSlowLead, 0.0));
	const float Accel = (Top - Base) / FMath::Max(Tuning.RideRampSeconds, 0.1f);
	const float Ramped = FMath::Min(RideSpeedNow + Accel * Dt, Top);
	if (Ramped > Cap)
	{
		// Easing back: along the braking curve; a slow point found late (rare) brakes harder rather than jumping.
		RideSpeedNow = FMath::Max(FMath::Max(Cap, Base), RideSpeedNow - 3.f * Brake * Dt);
		if (Index != RideEaseIndex && RideSpeedNow > Slow + 1.f)
		{
			RideEaseIndex = Index;
			++RideEases[Kind];
			if (GRideLogOn) UE_LOG(LogLeafline, Log, TEXT("%s: ride eases for a %s %.1f m ahead (%.0f cm/s)"), *GetOwner()->GetName(), RideEaseNames[Kind], ToSlow / 100.0, RideSpeedNow);
		}
	}
	else
	{
		RideSpeedNow = Ramped;
	}
	RideLogTimer -= Dt;
	if (GRideLogOn && RideLogTimer <= 0.f)
	{
		RideLogTimer = 0.25f;
		UE_LOG(LogLeafline, Log, TEXT("%s: ride %.0f cm/s (cap %.0f), next %s %.1f m, branch %d, lag %.0f cm, point %d of %d"), *GetOwner()->GetName(),
			RideSpeedNow, Cap, RideEaseNames[Kind], ToSlow / 100.0, CurrentBranch, FollowLag, FollowIndex, FollowPoints.Num());
	}
	return RideSpeedNow;
}

void UAntMovementComponent::StopFollow()
{
	if (State == EAntState::Riding || State == EAntState::Returning) SetState(EAntState::Walking);
	FollowPoints.Reset();
}

void UAntMovementComponent::TickFollow(float Dt)
{
	// Riding ends on any movement input; the input then drives the walk this frame.
	if (State == EAntState::Riding && MoveInput.SizeSquared() > 0.04)
	{
		StopFollow();
		TickWalking(Dt);
		return;
	}
	UpdateStamina(Dt, false);

	const float CarryFactor = FMath::Clamp(1.f - Tuning.SpeedLossPerMass * CarriedMass, Tuning.MinCarrySpeedFactor, 1.f);
	float Speed = State == EAntState::Riding ? (FollowRideOverride > 0.f ? FollowRideOverride : Tuning.RideSpeed)
	                                         : Tuning.WalkSpeed * CarryFactor * FollowReturnScale;
	if (State == EAntState::Riding && bRideRampActive) Speed = UpdateRideRamp(Dt);
	// A ramped ride is substepped like walking (MaxSubstep), so the faster straight steps toward the point followed
	// never cut across thin wood. Without the ramp a ride steps once a frame, as before.
	// A ramped ride takes steps no longer than RideStepLimit (half the branch radius, at most MaxSubstep), half as many
	// again as its speed needs so a lagging ant can catch up within that limit: even a 100 ms frame at the top speed
	// (Step clamps frames there) moves at most 2 cm a step on a 4 cm twig, never across it.
	const FVector RideFrom = Pos;
	int32 Steps = 1;
	double MaxMove = -1.0;
	if (bRideRampActive)
	{
		MaxMove = RideStepLimit();
		Steps = FMath::Clamp(FMath::CeilToInt(1.5 * Speed * Dt / MaxMove), 1, 64);
	}
	const bool bWasPlayerRide = bPlayerRide;
	for (int32 s = 0; s < Steps && (State == EAntState::Riding || State == EAntState::Returning); ++s)
	{
		TickFollowStep(Dt / Steps, Speed, MaxMove);
	}
	if (bWasPlayerRide)
	{
		RideTime += Dt;
		RideDist += FVector::Dist(RideFrom, Pos);
		RideTop = FMath::Max(RideTop, Speed);
		RideMaxLag = FMath::Max(RideMaxLag, FollowLag);
	}
}

double UAntMovementComponent::RideStepLimit() const
{
	double R = 1.0e6;
	if (Tree.IsValid())
	{
		const TArray<FTreeBranch>& Branches = Tree->GetSkeleton().Branches;
		auto RadiusNear = [&Branches](int32 B, const FVector& P)
		{
			const FTreeBranch& Br = Branches[B];
			double Best = TNumericLimits<double>::Max();
			float Radius = 1.0e6f;
			for (int32 i = 0; i < Br.Samples.Num(); ++i)
			{
				const double D2 = FVector::DistSquared(P, Br.Samples[i]);
				if (D2 < Best) { Best = D2; Radius = Br.SampleRadius[i]; }
			}
			return (double)Radius;
		};
		if (Branches.IsValidIndex(CurrentBranch)) R = RadiusNear(CurrentBranch, Pos);
		// A little ahead on the trail (the look-ahead has looked its branch up): onto a thinner twig.
		const int32 Ahead = FollowIndex + 3 * FollowDir;
		if (FollowBranch.IsValidIndex(Ahead) && Branches.IsValidIndex(FollowBranch[Ahead]))
		{
			R = FMath::Min(R, RadiusNear(FollowBranch[Ahead], FollowPoints[Ahead].Pos));
		}
	}
	return FMath::Clamp(0.5 * R, 2.0, (double)FMath::Max(Tuning.MaxSubstep, 2.f));
}

void UAntMovementComponent::TickFollowStep(float Dt, float Speed, double MaxMove)
{
	const FTreeField* F = GetField();
	// Where this step starts: on the bark (projected by the last step). A ramped ride falls back here, never to a point
	// nobody projected.
	const FVector LastGood = Pos;
	const bool bChecked = MaxMove >= 0.0;
	// The point being followed waits for an ant that falls behind (a concave corner where the ground meets the trunk,
	// a sharp turn), so the straight step toward it never cuts through wood and pins the ant there. The wait is
	// bounded so a stuck ant still gets on, and a follow only finishes once the ant has reached the end.
	{
		const int32 NextIdx = FollowIndex + FollowDir;
		const FVector Cur = FollowPoints.IsValidIndex(NextIdx)
			? FMath::Lerp(FollowPoints[FollowIndex].Pos, FollowPoints[NextIdx].Pos, FollowFrac)
			: FollowPoints[FollowIndex].Pos;
		FollowLag = FVector::Dist(Pos, Cur);
		// The point followed can lie under the walking surface: a long step between two route points cuts through the wood
		// (test walks leave steps of metres across a limb), and a fillet covers a route laid on the field without fillets.
		// The ant then rides on the bark above it, so count only how far it trails that, not the depth. Otherwise the lag
		// stays over 30 cm, the point waits, and each one-second snap moves it on by one tick (about 1 cm/s: laden recruits
		// were rescued after 420 s at junctions). Only with fillets, so the field without them walks exactly as before
		// (where the same creep is shorter).
		if (F->HasFillets())
		{
			const double Buried = Tuning.RideHeight - F->Distance(Cur);
			if (Buried > 0.0) FollowLag = FMath::Max(FollowLag - Buried, 0.0);
		}
		// Pinned for a second (wood between the ant and the point it follows): step onto the route point itself, which
		// is on the bark. A small jump, rare, and it keeps every follower on its route.
		if (FollowLag > 30.0 && FollowWait > 1.f)
		{
			// A ramped ride snaps only onto a point projected onto the bark (a short route's straight step can run through
			// wood); if that fails it keeps waiting, and the point moves on after 2 s as before.
			FVector SnapPos = Cur, SnapN;
			if (!bChecked || F->Project(SnapPos, SnapN, Tuning.RideHeight))
			{
				Pos = bChecked ? SnapPos : Cur;
				FollowLag = 0.0;
				FollowWait = 0.f;
				++FollowSnaps;
			}
		}
		const bool bAtEnd = !FollowPoints.IsValidIndex(NextIdx);
		FollowWait = (FollowLag > 30.0 || bAtEnd) ? FollowWait + Dt : 0.f;
		if (bAtEnd && (FollowLag < 20.0 || FollowWait >= 2.f)) bFollowFinished = true;
	}
	double Remaining = (FollowLag > 30.0 && FollowWait < 2.f) ? 0.0 : Speed * Dt;
	const double Remaining0 = Remaining;
	while (Remaining > 0.0 && !bFollowFinished)
	{
		const int32 Next = FollowIndex + FollowDir;
		if (!FollowPoints.IsValidIndex(Next)) break; // at the end: finishes once the ant is there (above)
		const double SegLen = FMath::Max(FVector::Dist(FollowPoints[FollowIndex].Pos, FollowPoints[Next].Pos), 0.01);
		const double Left = SegLen * (1.0 - FollowFrac);
		if (Remaining < Left)
		{
			FollowFrac += Remaining / SegLen;
			Remaining = 0.0;
		}
		else
		{
			Remaining -= Left;
			FollowIndex = Next;
			FollowFrac = 0.0;
		}
	}
	const int32 Next = FollowIndex + FollowDir;
	const FVector Target = FollowPoints.IsValidIndex(Next)
		? FMath::Lerp(FollowPoints[FollowIndex].Pos, FollowPoints[Next].Pos, FollowFrac)
		: FollowPoints[FollowIndex].Pos;

	// Ease onto the path (riding starts up to RideReach away), then track it.
	const FVector Start = Pos;
	Pos = MoveTowards(Pos, Target, bChecked ? FMath::Min(Speed * 2.0 * Dt + 1.0, MaxMove) : Speed * 2.0 * Dt + 1.0);
	const FVector Tried = Pos;
	FVector N;
	double Err = 0.0;
	const bool bProjOk = F->Project(Pos, N, Tuning.RideHeight, &Err);
	if (!bProjOk)
	{
		++ProjFailCount;
		Pos = bChecked ? LastGood : Start;
		N = SurfaceNormal;
	}
	if (GFollowDiagOn && Tree.IsValid() && bProjOk)
	{
		// The soak's checks: on the route point's branch (away from junctions), and no step longer than the step allows.
		int32 Here = INDEX_NONE, There = INDEX_NONE;
		F->Distance(Pos, &Here);
		F->Distance(Target, &There);
		const bool bWrong = !FollowNearJunction(Tree->GetSkeleton(), F->GroundZ, Here, There, Pos);
		bool& bWasWrong = GFollowWrongBranch.FindOrAdd(this);
		if (bWrong && !bWasWrong)
		{
			UE_LOG(LogLeafline, Warning, TEXT("FollowDiag wrong branch: %s (%s) stands on branch %d, the route point it follows is on branch %d, away from a junction, at %s (target %s, lag %.1f cm, point %d of %d)"),
				*GetOwner()->GetName(), *UEnum::GetValueAsString(State), Here, There, *Pos.ToCompactString(), *Target.ToCompactString(), FollowLag,
				FollowIndex, FollowPoints.Num());
		}
		bWasWrong = bWrong;
		// Through the wood: one step farther than it allows AND the bark under the ant now faces the other way (it was put
		// on the far side of what it stood on). A longer step without that is the projection out of a junction's crease.
		const double Moved = FVector::Dist(Start, Pos);
		const double Allowed = (bChecked ? FMath::Min(Speed * 2.0 * Dt + 1.0, MaxMove) : Speed * 2.0 * Dt + 1.0) + 2.0;
		const double Turn = FVector::DotProduct(SurfaceNormal.GetSafeNormal(), N.GetSafeNormal());
		if (Moved > Allowed && Turn < 0.0)
		{
			int32 FromBr = INDEX_NONE;
			F->Distance(Start, &FromBr);
			UE_LOG(LogLeafline, Warning, TEXT("FollowDiag jump through the wood: %s (%s) moved %.1f cm in one step (the step allows %.1f) and the bark under it turned %.0f degrees, branch %d to %d, at %s"),
				*GetOwner()->GetName(), *UEnum::GetValueAsString(State), Moved, Allowed, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Turn, -1.0, 1.0))),
				FromBr, Here, *Pos.ToCompactString());
		}
	}
	if (FollowDiagDue(this, Pos, Dt))
	{
		int32 Br = INDEX_NONE;
		const double DPos = F->Distance(Pos, &Br);
		double DTarget = 0.0;
		const FVector GT = F->RawGradient(Target, &DTarget);
		const FVector GP = F->RawGradient(Pos);
		FString Pts;
		for (int32 k = -2; k <= 2; ++k)
		{
			const int32 I = FollowIndex + k * FollowDir;
			if (!FollowPoints.IsValidIndex(I)) continue;
			Pts += FString::Printf(TEXT(" [%d %s d%.1f]"), I, *FollowPoints[I].Pos.ToCompactString(), F->Distance(FollowPoints[I].Pos));
		}
		UE_LOG(LogLeafline, Log, TEXT("FollowDiag %s %s: pos %s (d %.2f, |g| %.2f, br %d) n %s; target %s (d %.2f, |g| %.2f) idx %d/%d frac %.2f dir %d; lag %.1f wait %.2f rem %.1f; tried %s proj %s err %.2f; snaps %d fails %d;%s"),
			*GetOwner()->GetName(), *UEnum::GetValueAsString(State), *Pos.ToCompactString(), DPos, GP.Size(), Br, *N.ToCompactString(),
			*Target.ToCompactString(), DTarget, GT.Size(), FollowIndex, FollowPoints.Num(), FollowFrac, FollowDir, FollowLag, FollowWait, Remaining0,
			*Tried.ToCompactString(), bProjOk ? TEXT("ok") : TEXT("FAIL"), Err, FollowSnaps, ProjFailCount, *Pts);
	}
	SurfaceNormal = N;
	LastProjError = Err;
	// R1's corridor check (read only): how far this follower is from its route's line (the segments round the point it
	// follows), the largest since the follow started.
	{
		// The nearest of the route's segments within 15 points either way of the point followed (a lagging ant is behind it).
		double Dev = TNumericLimits<double>::Max();
		for (int32 k = -15; k <= 15; ++k)
		{
			const int32 I0 = FollowIndex + k, I1 = I0 + 1;
			if (!FollowPoints.IsValidIndex(I0) || !FollowPoints.IsValidIndex(I1)) continue;
			Dev = FMath::Min(Dev, FMath::PointDistToSegment(Pos, FollowPoints[I0].Pos, FollowPoints[I1].Pos));
		}
		if (Dev < TNumericLimits<double>::Max() && Dev > MaxFollowDev)
		{
			MaxFollowDev = float(Dev);
			MaxFollowDevAt = Pos;
		}
		MaxFollowLag = FMath::Max(MaxFollowLag, float(FollowLag));
	}
	Velocity = Dt > 0.f ? ProjectOnPlane((Pos - Start) / Dt, N) : FVector::ZeroVector;
	F->Distance(Pos, &CurrentBranch);
	UpdateOrientation(Dt);

	if (bFollowFinished && State == EAntState::Riding)
	{
		StopFollow();
		bFollowFinished = false;
	}
}

void UAntMovementComponent::StartFall(const FVector& WindDirection)
{
	FollowPoints.Reset();
	// Never into the bark: most blow-offs happen on the windward face, where the wind points into the wood, and the ant
	// used to fly straight through the trunk (the camera then showed only bark). Keep the along-surface part of the
	// wind and peel the ant off the surface.
	FVector W = WindDirection.GetSafeNormal2D();
	const double Into = FVector::DotProduct(W, SurfaceNormal);
	if (Into < 0.0) W -= SurfaceNormal * Into;
	FallVelocity = W * 520.0 + SurfaceNormal * 260.0 + FVector::UpVector * 120.0;
	FallSpinAxis = FVector::CrossProduct(FVector::UpVector, WindDirection).GetSafeNormal();
	if (FallSpinAxis.IsNearlyZero()) FallSpinAxis = FVector::RightVector;
	SetState(EAntState::Falling);
}

void UAntMovementComponent::TickFalling(float Dt)
{
	// A simple ballistic drop that ignores branches, with air drag and a tumble, until the ground.
	const FTreeField* F = GetField();
	FallVelocity.Z -= 980.0 * Dt;
	FallVelocity *= FMath::Max(0.0, 1.0 - 0.35 * Dt);
	Pos += FallVelocity * Dt;
	// Glance off wood on the way down instead of passing through it.
	if (Pos.Z > F->GroundZ + 50.0 && F->Distance(Pos) < 0.0)
	{
		FVector P = Pos, N;
		if (F->Project(P, N, 2.0))
		{
			Pos = P;
			const double VN = FVector::DotProduct(FallVelocity, N);
			if (VN < 0.0) FallVelocity -= N * (1.4 * VN);
		}
	}
	Velocity = FallVelocity;
	const FQuat Spin(FallSpinAxis, 7.0 * Dt);
	Up = Spin.RotateVector(Up).GetSafeNormal();
	Forward = Spin.RotateVector(Forward).GetSafeNormal();
	if (Pos.Z <= F->GroundZ + Tuning.RideHeight + 1.0 && FallVelocity.Z < 0.0)
	{
		Pos.Z = F->GroundZ + Tuning.RideHeight + 20.0;
		// Fell through the root flare: step out of the trunk before settling on the ground.
		FVector FromAxis = Pos - HomeTrunkBase;
		FromAxis.Z = 0.0;
		if (F->Distance(Pos) < 0.0 && FromAxis.SizeSquared() > 1.0)
		{
			Pos = FVector(HomeTrunkBase.X, HomeTrunkBase.Y, Pos.Z) + FromAxis.GetSafeNormal() * (HomeTrunkRadius + 350.0);
		}
		FVector N;
		F->Project(Pos, N, Tuning.RideHeight);
		SurfaceNormal = N;
		Velocity = FVector::ZeroVector;
		F->Distance(Pos, &CurrentBranch);
		SetState(EAntState::WalkingHome);
		UE_LOG(LogLeafline, Log, TEXT("%s: landed at %s, walking home"), *GetOwner()->GetName(), *Pos.ToString());
	}
	UpdateStamina(Dt, false);
}

FVector UAntMovementComponent::HomeWish(const FVector& N) const
{
	// Head for the nest along the ground, walking round the trunk when it is in the way.
	FVector ToNest = HomeTarget - Pos;
	ToNest.Z = 0.0;
	FVector FromAxis = Pos - HomeTrunkBase;
	FromAxis.Z = 0.0;
	const double R = FromAxis.Size();
	FVector Wish = ToNest.GetSafeNormal();
	if (R > UE_SMALL_NUMBER && R < HomeTrunkRadius + 400.0)
	{
		const FVector Out = FromAxis / R;
		if (FVector::DotProduct(Wish, -Out) > 0.2)
		{
			FVector Tangent = FVector::CrossProduct(FVector::UpVector, Out);
			if (FVector::DotProduct(Tangent, ToNest) < 0.0) Tangent = -Tangent;
			Wish = (Tangent + Out * 0.4).GetSafeNormal();
		}
	}
	return ProjectOnPlane(Wish, N).GetSafeNormal();
}

void UAntMovementComponent::TickRooted(float Dt)
{
	const FTreeField* F = GetField();
	UpdateStamina(Dt, false);
	Velocity = MoveTowards(Velocity, FVector::ZeroVector, Tuning.Deceleration * Dt);
	Pos += Velocity * Dt;
	FVector N;
	double Err = 0.0;
	F->Project(Pos, N, Tuning.RideHeight, &Err);
	SurfaceNormal = N;
	LastProjError = Err;
	UpdateOrientation(Dt);
}

void UAntMovementComponent::UpdateOrientation(float Dt)
{
	Up = SlerpNormal(Up, SurfaceNormal, 1.0 - FMath::Exp(-Tuning.UpRate * Dt));
	Forward = ProjectOnPlane(Forward, Up).GetSafeNormal();
	if (Forward.IsNearlyZero()) Forward = AnyPerpendicular(Up);

	const FVector V = ProjectOnPlane(Velocity, Up);
	if (V.SizeSquared() > 25.0)
	{
		// Turn about the body's up so a reversal never tips the body out of its plane.
		const FVector Desired = V.GetSafeNormal();
		const double Angle = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Forward, Desired), Up), FVector::DotProduct(Forward, Desired));
		const double Alpha = 1.0 - FMath::Exp(-Tuning.TurnRate * Dt);
		Forward = FQuat(Up, Angle * Alpha).RotateVector(Forward).GetSafeNormal();
	}
}

void UAntMovementComponent::UpdateStamina(float Dt, bool bWantsMove)
{
	bSprinting = (bSprintInput || bDebugSprint) && !bSprintLocked && bWantsMove && State == EAntState::Walking && Stamina > 0.f;
	if (State == EAntState::WalkingHome) bSprinting = false;
	if (bSprinting)
	{
		Stamina -= (Tuning.StaminaDrain + Tuning.StaminaDrainPerMass * CarriedMass) * Dt;
		if (Stamina <= 0.f)
		{
			Stamina = 0.f;
			bSprintLocked = true;
			bSprintReleasedSinceLock = false;
			bSprinting = false;
			UE_LOG(LogLeafline, Log, TEXT("%s: stamina empty"), *GetOwner()->GetName());
		}
	}
	else
	{
		Stamina = FMath::Min(1.f, Stamina + Tuning.StaminaRegen * Dt);
		// Holding sprint through the empty bar no longer restarts it in stutters as the bar refills: the button must be
		// let go and pressed again (owner note).
		if (bSprintLocked && !bSprintInput) bSprintReleasedSinceLock = true;
		if (bSprintLocked && bSprintReleasedSinceLock && Stamina >= Tuning.StaminaResumeThreshold) bSprintLocked = false;
	}
}

void UAntMovementComponent::UpdateTelemetry(float Dt, double Moved, bool bHadInput)
{
	MaxProjErrWindow = FMath::Max(MaxProjErrWindow, LastProjError);
	MovedWindow += Moved;
	if (Tree.IsValid())
	{
		const FTreeSkeleton& S = Tree->GetSkeleton();
		VisitedLevels.Add(S.Branches.IsValidIndex(CurrentBranch) ? S.Branches[CurrentBranch].Level : -2);
	}

	// Stalls are judged on net displacement, so circling or vibrating in place counts as a stall.
	FTelemetryScratch& Scratch = GTelemetry.FindOrAdd(this);
	if (!Scratch.bInit)
	{
		Scratch.WindowStart = Scratch.StallStart = Pos;
		Scratch.bInit = true;
	}
	if (bHadInput)
	{
		StallTimer += Dt;
		StallMoved += Moved;
		if (StallTimer >= 1.f)
		{
			const double Net = FVector::Dist(Scratch.StallStart, Pos);
			const double ExpectedMin = Tuning.WalkSpeed * Tuning.MinCarrySpeedFactor * 0.25 * StallTimer;
			if (Net < ExpectedMin)
			{
				++StallCount;
				UE_LOG(LogLeafline, Warning, TEXT("%s: stall, net %.1f cm (path %.1f cm) in %.1f s at %s (branch %d, normal %s)"),
					*GetOwner()->GetName(), Net, StallMoved, StallTimer, *Pos.ToString(), CurrentBranch, *SurfaceNormal.ToString());
			}
			StallTimer = 0.f;
			StallMoved = 0.0;
			Scratch.StallStart = Pos;
		}
	}
	else
	{
		StallTimer = 0.f;
		StallMoved = 0.0;
		Scratch.StallStart = Pos;
	}

	LogTimer += Dt;
	if (LogTimer >= 5.f)
	{
		if (LeafDebug::AutoMove != 0.f || LeafDebug::AutoStrafe != 0.f || LeafDebug::bDebugField)
		{
			TArray<int32> Levels = VisitedLevels.Array();
			Levels.Sort();
			FString LevelStr;
			for (int32 L : Levels) LevelStr += FString::Printf(TEXT("%s%d"), LevelStr.IsEmpty() ? TEXT("") : TEXT(","), L);
			UE_LOG(LogLeafline, Log, TEXT("AutoMove: path %.0f cm, net %.0f cm in %.1f s, max projection error %.3f cm, stalls %d, projection failures %d, branch %d, z %.0f, levels visited [%s]"),
				MovedWindow, FVector::Dist(Scratch.WindowStart, Pos), LogTimer, MaxProjErrWindow, StallCount, ProjFailCount, CurrentBranch, Pos.Z, *LevelStr);
		}
		Scratch.WindowStart = Pos;
		LogTimer = 0.f;
		MovedWindow = 0.0;
		MaxProjErrWindow = 0.0;
	}
}

void UAntMovementComponent::ApplyTransform()
{
	AActor* Owner = GetOwner();
	if (!Owner) return;
	const FQuat Q = FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat();
	Owner->SetActorLocationAndRotation(Pos, Q, false, nullptr, ETeleportType::TeleportPhysics);

	// Display only: the actor stays at the walking position (everything in the sim reads that); the visuals are lifted
	// onto a junction's skirt where one covers the ant, and tilted from the walking normal to the skirt's.
	ShownPos = Pos;
	ShownUp = Up;
	FVector P = Pos, N = SurfaceNormal;
	bool bLift = State != EAntState::Falling && Tree.IsValid() && Tree->LiftOntoSkirts(P, N, Tuning.RideHeight);
	// Game Off N2: recruits and scouts walking home go round a puffball (display only, like the lift; World/PuffballAvoid.h).
	FQuat Turn = FQuat::Identity;
	const AAntPawn* AntOwner = Cast<AAntPawn>(Owner);
	FVector RoundOffset;
	float RoundYaw = 0.f;
	if (State != EAntState::Falling && AntOwner && (AntOwner->IsRecruit() || State == EAntState::Returning) && Tree.IsValid()
		&& LeafPuffballs::WalkRound(GetWorld(), this, P, Forward, N, RoundOffset, RoundYaw))
	{
		FVector RP = P + RoundOffset, RN = N;
		if (Tree->GetVisualField().Project(RP, RN, Tuning.RideHeight))
		{
			P = RP;
			N = RN;
			Turn = FQuat(N, RoundYaw);
			bLift = true;
		}
	}
	USceneComponent* Shown = ShownComponent.Get();
	if (bLift)
	{
		const FQuat Tilt = FQuat::FindBetweenNormals(SurfaceNormal, N);
		ShownPos = P;
		ShownUp = Tilt.RotateVector(Up);
		if (Shown)
		{
			const FQuat Inv = Q.Inverse();
			Shown->SetRelativeLocationAndRotation(Inv.RotateVector(P - Pos), Inv * Turn * Tilt * Q);
		}
	}
	else if (bShownLifted && Shown)
	{
		Shown->SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::Identity);
	}
	bShownLifted = bLift;
}

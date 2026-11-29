// Console commands for the puff shot (Game Off N2b; World/BirdPuffShot.cpp). Leaf.Tune bird bPuffShot is the switch.
#include "AntTreeGame.h"
#include "World/BirdSystem.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Ant/AntCamera.h"
#include "Debug/LeafDebug.h"
#include "Game/LeaflinePlayerController.h"
#include "Colony/LineSystem.h"
#include "World/DayDirector.h"
#include "Tree/TreeActor.h"
#include "Tree/TreeField.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Containers/Ticker.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "InputKeyEventArgs.h"

namespace
{
	/** Leaf.PodFire ... wait: retries left (every 0.25 sim s until an arc reaches the bird). */
	int32 GFireRetries = 0;
	int32 GAimRetries = 0;
	/** N2c: the puffball Leaf.PodView last looked at (Leaf.PuffBreath -1 starts its breath). */
	int32 GLastViewPuff = 0;
	/** The bird's distance from the launch over the retries (m; the log says how near it came). */
	float GWaitMin = 1e9f, GWaitMax = 0.f;

	ABirdSystem* ShotBird(UWorld* World)
	{
		ABirdSystem* B = World ? ABirdSystem::Get(World) : nullptr;
		if (!B) UE_LOG(LogLeafline, Warning, TEXT("Puff shot commands need a running game"));
		return B;
	}

	AAntPawn* MyAnt(UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AAntPawn>(PC->GetPawn()) : nullptr;
	}

	/** Turns the follow camera so that the aim (camera forward tilted up by PuffAimLift) leaves along Dir. */
	void AimCameraFor(UWorld* World, const ABirdSystem* B, const FVector& Dir)
	{
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		AAntCamera* Cam = PC ? PC->GetAntCamera() : nullptr;
		if (!Cam) return;
		const float Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Dir.Z, -1.f, 1.f))) - B->Tuning.PuffAimLift;
		Cam->DebugAimDirection(Dir.GetSafeNormal2D(), Pitch);
	}

	FAutoConsoleCommandWithWorldAndArgs CmdPodPick(
		TEXT("Leaf.PodPick"),
		TEXT("Leaf.PodPick: the cut button's pick for the controlled ant (a whole puffball in reach, no piece; Leaf.PuffballGo n 40 first). Taken at the next fixed step."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = ShotBird(World);
			if (!B) return;
			AAntPawn* A = MyAnt(World);
			const bool bOk = B->RequestPick(A);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodPick: %s (puffball in reach %d, puff shot on %d)"), bOk ? TEXT("requested") : TEXT("nothing to pick"),
				B->GetPuffballInReach(A), B->IsPuffShotOn() ? 1 : 0);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPodDrop(
		TEXT("Leaf.PodDrop"),
		TEXT("Leaf.PodDrop: the drop button with a pod: the controlled ant puts it down where it stands (next fixed step)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = ShotBird(World);
			if (!B) return;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodDrop: %s"), B->RequestDropPod(MyAnt(World)) ? TEXT("requested") : TEXT("no pod in hand"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPodFire(
		TEXT("Leaf.PodFire"),
		TEXT("Leaf.PodFire <bird|birdnow|birdlate|cam|near|miss|at X Y Z|dir Yaw Pitch> [aimcam] [wait]: fire the controlled ant's pod (next fixed step). bird: the low arc that meets the bird where it will be (lead); birdnow: at where it is drawn now; birdlate: during a dive, timed so the pod meets the bird 0.4 s before its pass (in the dive's last CommitSeconds); wait: if no arc reaches the bird yet, try again every 0.25 sim s for up to 60 s; cam: along the camera as the button does; near: at the bark 1.5 m ahead of the ant; miss: 8 m wide of the bird; at: a world point (cm); dir: world yaw and pitch (degrees). aimcam also turns the camera so its aim matches."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = ShotBird(World);
			AAntPawn* A = MyAnt(World);
			if (!B || !A || !A->GetAntMovement()) return;
			const FString Mode = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("bird"));
			FVector Dir = FVector::ZeroVector;
			bool bOk = false;
			const FVector From = B->PodLaunchPos(A);
			ALineSystem* L = ALineSystem::Get(World);
			// indive: only once a dive has run 1 s (or, with birdlate, once one has started); until then try again.
			float DiveElapsed = 0.f, DiveWarn = 0.f;
			if (Args.Contains(TEXT("indive")) && (!B->GetDiveClock(DiveElapsed, DiveWarn) || (Mode != TEXT("birdlate") && DiveElapsed < 1.f)))
			{
				if (L && ++GFireRetries < 240) L->ScheduleAtSim(L->GetSimTime() + 0.1, FString(TEXT("Leaf.PodFire ")) + FString::Join(Args, TEXT(" ")));
				else UE_LOG(LogLeafline, Log, TEXT("Leaf.PodFire %s indive: no dive came"), *Mode);
				return;
			}
			if (Mode == TEXT("birdlate"))
			{
				float T = 0.f, Elapsed = 0.f, Warn = 0.f;
				if (!B->GetDiveClock(Elapsed, Warn))
				{
					UE_LOG(LogLeafline, Log, TEXT("Leaf.PodFire birdlate: the bird is not diving"));
					return;
				}
				bOk = B->SolveShotAtBird(A, true, Dir, &T);
				if (!bOk && L && ++GFireRetries < 240)
				{
					// Out of reach at the dive's start (it comes in from far): try again as it closes.
					L->ScheduleAtSim(L->GetSimTime() + 0.1, FString(TEXT("Leaf.PodFire ")) + FString::Join(Args, TEXT(" ")));
					return;
				}
				const float FireAt = Warn - 0.4f - T; // dive seconds when it should leave
				if (bOk && FireAt > Elapsed + 0.02f && L)
				{
					L->ScheduleAtSim(L->GetSimTime() + (FireAt - Elapsed), TEXT("Leaf.PodFire birdlate"));
					UE_LOG(LogLeafline, Log, TEXT("Leaf.PodFire birdlate: flight %.2f s; fires %.2f s into the %.2f s dive (now %.2f)"), T, FireAt, Warn, Elapsed);
					return;
				}
			}
			else if (Mode == TEXT("bird") || Mode == TEXT("birdnow"))
			{
				bOk = B->SolveShotAtBird(A, Mode == TEXT("bird"), Dir);
			}
			else if (Mode == TEXT("miss"))
			{
				FVector BirdAt;
				if (B->GetBirdBody(BirdAt))
				{
					const FVector Side = FVector::CrossProduct(BirdAt - From, FVector::UpVector).GetSafeNormal();
					bOk = B->SolveShotAt(From, BirdAt + Side * 800.f, Dir);
				}
			}
			else if (Mode == TEXT("cam"))
			{
				const APlayerController* PC = World->GetFirstPlayerController();
				if (PC && PC->PlayerCameraManager)
				{
					Dir = B->AimDirFor(PC->PlayerCameraManager->GetCameraRotation().Vector());
					bOk = true;
				}
			}
			else if (Mode == TEXT("near"))
			{
				const FVector Ahead = A->GetAntMovement()->GetSurfacePosition() + A->GetActorForwardVector() * 150.f;
				bOk = B->SolveShotAt(From, Ahead, Dir);
			}
			else if (Mode == TEXT("at") && Args.Num() >= 4)
			{
				bOk = B->SolveShotAt(From, FVector(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), FCString::Atof(*Args[3])), Dir);
			}
			else if (Mode == TEXT("dir") && Args.Num() >= 3)
			{
				Dir = FRotator(FCString::Atof(*Args[2]), FCString::Atof(*Args[1]), 0.f).Vector();
				bOk = true;
			}
			{
				FVector BirdAt;
				if (B->GetBirdBody(BirdAt))
				{
					const float Dm = FVector::Dist(BirdAt, From) / 100.f;
					GWaitMin = FMath::Min(GWaitMin, Dm);
					GWaitMax = FMath::Max(GWaitMax, Dm);
				}
			}
			if (!bOk)
			{
				if (Args.Contains(TEXT("wait")) && L)
				{
					if (GFireRetries <= 0) GFireRetries = 240;
					if (--GFireRetries > 0)
					{
						L->ScheduleAtSim(L->GetSimTime() + 0.25, FString(TEXT("Leaf.PodFire ")) + FString::Join(Args, TEXT(" ")));
						return;
					}
				}
				UE_LOG(LogLeafline, Log, TEXT("Leaf.PodFire %s: no arc reaches it (or no bird out); the bird was %.1f to %.1f m from the launch"), *Mode, GWaitMin, GWaitMax);
				GWaitMin = 1e9f;
				GWaitMax = 0.f;
				return;
			}
			if (GFireRetries > 0 && !Args.Contains(TEXT("indive"))) UE_LOG(LogLeafline, Log, TEXT("Leaf.PodFire %s: an arc reaches it after %d tries; the bird was %.1f to %.1f m from the launch meanwhile"), *Mode, 240 - GFireRetries, GWaitMin, GWaitMax);
			GFireRetries = 0;
			GWaitMin = 1e9f;
			GWaitMax = 0.f;
			if (Args.Contains(TEXT("aimcam"))) AimCameraFor(World, B, Dir);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodFire %s: %s"), *Mode, B->RequestFire(A, Dir) ? TEXT("requested") : TEXT("no pod in hand"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPodAim(
		TEXT("Leaf.PodAim"),
		TEXT("Leaf.PodAim <seconds> [bird|birdnow] [indive] [within<M>]: hold the cut button for seconds (Leaf.Hold cut) with a pod in hand: the aim shows (arc, ring, time slowed, camera eased out) and the release fires along the camera, as a player does. bird: the camera follows the bird every frame through the hold so the aim meets it (lead; birdnow: where it is drawn), as a player tracking it. indive: wait until a dive has run 1 s; within<M>: also wait until the bird is within M metres of the ant (tries every 0.1 sim s, up to 60 s)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = ShotBird(World);
			AAntPawn* A = MyAnt(World);
			if (!B || !A) return;
			const float Seconds = Args.Num() > 0 ? FMath::Max(FCString::Atof(*Args[0]), 0.1f) : 2.f;
			const bool bTrack = Args.Num() > 1 && (Args[1].ToLower() == TEXT("bird") || Args[1].ToLower() == TEXT("birdnow"));
			const bool bLead = Args.Num() > 1 && Args[1].ToLower() == TEXT("bird");
			float Within = -1.f;
			for (const FString& S : Args)
			{
				if (S.StartsWith(TEXT("within"))) Within = FCString::Atof(*S.Mid(6));
			}
			float Elapsed = 0.f, Warn = 0.f;
			FVector BirdAt;
			const bool bDiving = B->GetDiveClock(Elapsed, Warn);
			const bool bHaveBird = B->GetBirdBody(BirdAt);
			const float Dist = bHaveBird ? FVector::Dist(BirdAt, B->PodLaunchPos(A)) / 100.f : 1e9f;
			// clear: also wait for a lead arc to the bird with no wood before it gets there (a player waits for an opening).
			bool bBlocked = false;
			if (Args.Contains(TEXT("clear")))
			{
				FVector Dir, End, N;
				float T = 0.f;
				bool bSnap = false;
				bBlocked = !B->SolveShotAtBird(A, bLead, Dir, &T)
					|| (B->PredictShot(B->PodLaunchPos(A), Dir * B->Tuning.PuffLaunchSpeed, nullptr, End, N, bSnap) == ABirdSystem::EPodEnd::Wood
						&& FVector::Dist(End, B->PodLaunchPos(A)) < B->Tuning.PuffLaunchSpeed * T * 0.9f);
			}
			const bool bWait = (Args.Contains(TEXT("indive")) && (!bDiving || Elapsed < 1.f)) || (Within > 0.f && Dist > Within) || bBlocked;
			if (bWait)
			{
				ALineSystem* L = ALineSystem::Get(World);
				if (L && ++GAimRetries < 600) L->ScheduleAtSim(L->GetSimTime() + 0.1, FString(TEXT("Leaf.PodAim ")) + FString::Join(Args, TEXT(" ")));
				else UE_LOG(LogLeafline, Log, TEXT("Leaf.PodAim: the wait ran out (diving %d, the bird %.1f m away, arc blocked %d)"), bDiving ? 1 : 0, Dist, bBlocked ? 1 : 0);
				return;
			}
			GAimRetries = 0;
			LeafDebug::HoldCut = Seconds;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodAim: holding the cut button %.1f s (holds a pod %d); the bird %s, %.1f m away%s"), Seconds, B->HasPod(A) ? 1 : 0,
				bDiving ? *FString::Printf(TEXT("%.2f s into a %.2f s dive"), Elapsed, Warn) : TEXT("not diving"), Dist, bTrack ? TEXT("; the camera follows it") : TEXT(""));
			if (!bTrack) return;
			TWeakObjectPtr<UWorld> WeakWorld(World);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakWorld, bLead](float)
			{
				UWorld* W = WeakWorld.Get();
				ABirdSystem* Bd = W ? ABirdSystem::Get(W) : nullptr;
				AAntPawn* Me = MyAnt(W);
				if (!Bd || !Me || LeafDebug::HoldCut <= 0.f) return false;
				FVector Dir;
				if (Bd->SolveShotAtBird(Me, bLead, Dir))
				{
					AimCameraFor(W, Bd, Dir);
					Bd->DebugAimDir = Dir;
				}
				return true;
			}));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPodTarget(
		TEXT("Leaf.PodTarget"),
		TEXT("Leaf.PodTarget [metres] [seed]: a dive at another scout near the pod holder: a second worker is put on a bough's windward side with a piece (Leaf.BirdCover's spot), the controlled ant (with its pod) metres (default 6) along the bough from it, and the bird is called (Leaf.BirdNow)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = ShotBird(World);
			AAntPawn* A = MyAnt(World);
			ADayDirector* D = ADayDirector::Get(World);
			ATreeActor* Tree = ATreeActor::Get(World);
			if (!B || !A || !D || !Tree) return;
			if (Args.Num() > 0 && Args[0] == TEXT("call"))
			{
				// The bird is called again every 0.5 sim s (up to 40 times) while it circles and nobody has scared it.
				const int32 Left = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 40;
				if (B->GetState() != EBirdState::Circling || B->GetScaredCount() > 0) return;
				B->DiveNow();
				if (Left > 1)
				{
					if (ALineSystem* L = ALineSystem::Get(World)) L->ScheduleAtSim(L->GetSimTime() + 0.5, FString::Printf(TEXT("Leaf.PodTarget call %d"), Left - 1));
				}
				return;
			}
			const float Metres = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 6.f;
			// behind: the pod holder goes up the scout's way (behind it), so the dive comes in toward the holder.
			const float Side = Args.Contains(TEXT("behind")) ? -1.f : 1.f;
			FVector Pos, Normal, Along;
			if (!B->FindCoverSpot(TEXT("windward"), 0, Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1, Pos, Normal, Along))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.PodTarget: no windward spot found"));
				return;
			}
			AAntPawn* Other = nullptr;
			for (int32 i = 0; i < D->NumWorkers() && !Other; ++i)
			{
				if (D->GetWorkerPawn(i) && D->GetWorkerPawn(i) != A) Other = D->GetWorkerPawn(i);
			}
			if (!Other)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.PodTarget: no second worker"));
				return;
			}
			if (Other->IsCarrying() && Other->GetAntMovement()->GetState() == EAntState::Returning)
			{
				// A scout walking home laden (Leaf.TestLines): it stays on its way; the pod holder goes beside it.
				Pos = Other->GetAntMovement()->GetSurfacePosition();
				Normal = Other->GetAntMovement()->GetSurfaceNormal();
				Along = Other->GetActorForwardVector();
			}
			else
			{
				Other->GetAntMovement()->TeleportTo(Pos + Normal * 5.f, Along);
				Other->GiveFragment(0.6f);
			}
			FVector Q = Pos + Along * (Side * Metres * 100.f) + Normal * 5.f, N;
			if (!Tree->GetField().Project(Q, N, 5.0)) Q = Pos + Along * (Side * Metres * 100.f) + Normal * 5.f;
			A->GetAntMovement()->TeleportTo(Q, -Along * Side);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodTarget: worker %d laden at %s; worker %d (holds a pod %d) %.1f m from it; Leaf.BirdNow"), Other->GetWorkerIndex(),
				*Pos.ToCompactString(), A->GetWorkerIndex(), B->HasPod(A) ? 1 : 0, FVector::Dist(Q, Pos) / 100.0);
			if (ALineSystem* L = ALineSystem::Get(World)) L->ScheduleAtSim(L->GetSimTime() + 0.25, TEXT("Leaf.PodTarget call 40"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPodView(
		TEXT("Leaf.PodView"),
		TEXT("Leaf.PodView <n> <metres> [trail|look|eye|off]: the motes' check (eye: the camera held 1 m over the trail point looking at the puffball; off ends that hold) (overseer, 28 Nov): put the controlled ant on today's line routes at the point nearest to metres (straight) from puffball n, and turn the follow camera along the route toward the cut (trail, default: a player walking up, not told where to look) or at the puffball (look). Logs the distance and the angle between the view and the puffball."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABirdSystem* B = ShotBird(World);
			ALineSystem* L = ALineSystem::Get(World);
			ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
			AAntPawn* A = PC ? PC->GetAnt() : nullptr;
			if (!B || !L || !A || Args.Num() < 2) return;
			FVector PPos, PN, PAlong;
			float Dia = 0.f;
			bool bBurst = false;
			const float Want = FCString::Atof(*Args[1]) * 100.f;
			ATreeActor* SightTree = ATreeActor::Get(World);
			// The route point within 3 m of the distance that sees puffball i (Err < -500), else the nearest to the distance.
			auto Search = [&](int32 i, const FTrailPoint*& OutBest, const FTrailPoint*& OutNext, float& OutErr)
			{
				OutBest = OutNext = nullptr;
				OutErr = 1e9f;
				FVector Pp, Pn, Pa;
				float D = 0.f;
				bool bB = false;
				if (!B->GetPuffball(i, Pp, Pn, Pa, D, bB)) return;
				TArray<int32> NearLeaves;
				B->LeavesNear(B->GetPuffballBough(i), Pp, NearLeaves);
				for (const FColonyLine& Line : L->GetLines())
				{
					for (int32 k = 0; k + 1 < Line.Route.Num(); ++k)
					{
						float Err = FMath::Abs(float(FVector::Dist(Line.Route[k].Pos, Pp)) - Want);
						if (Err < 300.f && SightTree)
						{
							// The same test as the placement's (wood, the own branch top, the puffball's own leaves).
							const FVector Eye = Line.Route[k].Pos + Line.Route[k].Normal * 100.f;
							if (B->LineSees(Eye, Pp + Pn * (D * 0.6f), &NearLeaves)) Err -= 1000.f;
						}
						if (Err < OutErr)
						{
							OutErr = Err;
							OutBest = &Line.Route[k];
							OutNext = &Line.Route[FMath::Min(k + 4, Line.Route.Num() - 1)];
						}
					}
				}
			};
			// best: the first of today's whole puffballs that a route point at this distance sees (else puffball 0).
			int32 Index = FCString::Atoi(*Args[0]);
			if (Args[0] == TEXT("best"))
			{
				Index = 0;
				for (int32 i = 0; i < B->NumPuffballs(); ++i)
				{
					const FTrailPoint* Bp;
					const FTrailPoint* Np;
					float E = 0.f;
					if (B->GetPuffball(i, PPos, PN, PAlong, Dia, bBurst) && !bBurst)
					{
						Search(i, Bp, Np, E);
						if (E < -500.f) { Index = i; break; }
					}
				}
			}
			if (!B->GetPuffball(Index, PPos, PN, PAlong, Dia, bBurst))
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.PodView: no puffball %s"), *Args[0]);
				return;
			}
			GLastViewPuff = Index;
			const bool bEyeView = Args.Num() > 2 && Args[2].ToLower() == TEXT("eye");
			const bool bLook = bEyeView || (Args.Num() > 2 && Args[2].ToLower() == TEXT("look"));
			if (AAntCamera* C0 = PC->GetAntCamera()) C0->EndExternalDrive();
			// N2c: among route points within 3 m of the distance asked, one that sees the puffball (a player passing along
			// the trail gets that view); else the nearest to the distance.
			const FTrailPoint* Best = nullptr;
			const FTrailPoint* Next = nullptr;
			float BestErr = 1e9f;
			Search(Index, Best, Next, BestErr);
			if (!Best)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.PodView: no line routes today (Leaf.TestLines first)"));
				return;
			}
			const FVector Up = (Next->Pos - Best->Pos).GetSafeNormal();
			A->GetAntMovement()->TeleportTo(Best->Pos + Best->Normal * 3.f, Up);
			AAntCamera* Cam = PC->GetAntCamera();
			const FVector Dir = bLook ? (PPos - Best->Pos).GetSafeNormal() : Up;
			const float Pitch = bLook ? FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Dir.Z, -1.f, 1.f))) : FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Dir.Z, -1.f, 1.f))), -30.f, 30.f);
			if (Cam && bEyeView)
			{
				// eye: the camera held 1 m over this trail point, looking at the puffball's top (what a player standing
				// here sees when glancing toward it).
				const FVector Eye = Best->Pos + Best->Normal * 100.f;
				const FVector Look = PPos + PN * (Dia * 0.7f);
				Cam->BeginExternalDrive();
				Cam->DriveExternal(FTransform((Look - Eye).Rotation(), Eye), Cam->GetFieldOfView(), Look);
			}
			else if (Cam)
			{
				Cam->SetTarget(A, false);
				// After the camera's next ticks have caught up with the teleport (as Leaf.PuffballGo does), then held a moment.
				TWeakObjectPtr<AAntCamera> WeakCam(Cam);
				const FVector Flat = Dir.GetSafeNormal2D().IsNearlyZero() ? FVector::ForwardVector : Dir.GetSafeNormal2D();
				for (const float Delay : { 0.3f, 0.8f, 1.3f })
				{
					FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakCam, Flat, Pitch](float)
					{
						if (AAntCamera* C = WeakCam.Get()) C->DebugAimDirection(Flat, Pitch);
						return false;
					}), Delay);
				}
			}
			// Is the column in sight from here (1 m over the ant): its foot, and 3 and 6 m up it?
			FString Sight;
			if (ATreeActor* Tree = ATreeActor::Get(World))
			{
				const FVector Eye = Best->Pos + Best->Normal * 100.f;
				for (const float Rise : { 30.f, 300.f, 600.f })
				{
					double Hit = 1.0;
					const bool bBlocked = Tree->GetField().March(Eye, PPos + FVector(0, 0, Rise), 5.0, Hit);
					Sight += FString::Printf(TEXT(" %.0f m up %s;"), Rise / 100.f, bBlocked ? TEXT("behind wood") : TEXT("in sight"));
				}
			}
			const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Dir, (PPos - Best->Pos).GetSafeNormal()), -1.f, 1.f)));
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodView: worker %d on a line route %.1f m from puffball %d (%.0f cm, %s), view %s, %.0f degrees off the puffball%s"),
				A->GetWorkerIndex(), FVector::Dist(Best->Pos, PPos) / 100.0, Index, Dia, bBurst ? TEXT("burst") : TEXT("whole"),
				bEyeView ? TEXT("held over the trail at the puffball") : bLook ? TEXT("at the puffball") : TEXT("along the route toward the cut"), Off,
				BestErr < -500.f ? TEXT("; this point sees it") : TEXT("; no route point at this distance sees it"));
			UE_LOG(LogLeafline, Log, TEXT("Leaf.PodView: the column from 1 m over the ant:%s"), *Sight);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPuffBreath(
		TEXT("Leaf.PuffBreath"),
		TEXT("Leaf.PuffBreath [n]: puffball n (default 0) breathes now: its breath clock is shifted so a new breath starts (N2c, shots; display only)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			// -1: the puffball Leaf.PodView last looked at.
			const int32 N = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
			if (ABirdSystem* B = ShotBird(World)) B->DebugBreathNow(N < 0 ? GLastViewPuff : N);
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPodInfo(
		TEXT("Leaf.PodInfo"),
		TEXT("Leaf.PodInfo: the puff shot's state (the pod, who holds it, shots today, scares, the bird)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ABirdSystem* B = ShotBird(World)) B->LogPod();
		}));

	// F2: a key pressed and let go as if from the device (the aim's cancel on right mouse or the pad's B, the cut on the
	// pad's X), held for real seconds. While a key is held the cut button counts without window focus (unattended runs
	// render offscreen) and the cut button's device poll reads it as down.
	struct FKeyHold { TWeakObjectPtr<UWorld> World; FKey Key; double Until = 0.0; };
	TArray<FKeyHold> GKeyHolds;
	FTSTicker::FDelegateHandle GKeyTicker;

	void SendTestKey(UWorld* World, const FKey& Key, EInputEvent Event)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC) return;
		FViewport* Viewport = PC->GetLocalPlayer() && PC->GetLocalPlayer()->ViewportClient ? PC->GetLocalPlayer()->ViewportClient->Viewport : nullptr;
		PC->InputKey(FInputKeyEventArgs(Viewport, FInputDeviceId::CreateFromInternalId(0), Key, Event, FPlatformTime::Cycles64()));
	}

	bool IsCutKey(const FKey& K) { return K == EKeys::LeftMouseButton || K == EKeys::E || K == EKeys::Gamepad_FaceButton_Left; }

	bool TickKeyHolds(float)
	{
		const double Now = FPlatformTime::Seconds();
		bool bCut = false;
		for (int32 i = GKeyHolds.Num() - 1; i >= 0; --i)
		{
			FKeyHold& H = GKeyHolds[i];
			if (!H.World.IsValid()) { GKeyHolds.RemoveAt(i); continue; }
			if (Now >= H.Until)
			{
				SendTestKey(H.World.Get(), H.Key, IE_Released);
				UE_LOG(LogLeafline, Log, TEXT("Leaf.Key: %s up"), *H.Key.GetFName().ToString());
				GKeyHolds.RemoveAt(i);
				continue;
			}
			bCut |= IsCutKey(H.Key);
		}
		LeafDebug::bCutTestActive = GKeyHolds.Num() > 0;
		LeafDebug::CutTestPhys = bCut ? 1 : (GKeyHolds.Num() > 0 ? 0 : -1);
		if (GKeyHolds.Num() == 0)
		{
			GKeyTicker.Reset();
			return false;
		}
		return true;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdKey(
		TEXT("Leaf.Key"),
		TEXT("Leaf.Key <key name> [seconds]: press a key or pad button as if from the device and let go after that many real seconds (default 0.15). Names as UE's keys: RightMouseButton, Gamepad_FaceButton_Right (B), Gamepad_FaceButton_Left (X), E, G. Tests the puff shot's cancel on keyboard and pad (F2)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 1 || !World) return;
			const FKey Key(*Args[0]);
			if (!Key.IsValid())
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.Key: no key named %s"), *Args[0]);
				return;
			}
			const double Seconds = Args.Num() > 1 ? FMath::Max(0.02, FCString::Atod(*Args[1])) : 0.15;
			GKeyHolds.Add({ World, Key, FPlatformTime::Seconds() + Seconds });
			LeafDebug::bCutTestActive = true;
			if (IsCutKey(Key)) LeafDebug::CutTestPhys = 1;
			else if (LeafDebug::CutTestPhys < 0) LeafDebug::CutTestPhys = 0;
			SendTestKey(World, Key, IE_Pressed);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.Key: %s down for %.2f s (real)"), *Key.GetFName().ToString(), Seconds);
			if (!GKeyTicker.IsValid()) GKeyTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickKeyHolds), 0.f);
		}));

	// F2: the clocks every interval of real time: the time dilation, the sim clock, the sound's global pitch, the dive.
	struct FTimeLog { TWeakObjectPtr<UWorld> World; double Start = 0.0, Until = 0.0, Next = 0.0, Every = 0.1, Sim0 = 0.0; };
	FTimeLog GTimeLog;
	FTSTicker::FDelegateHandle GTimeTicker;

	bool TickTimeLog(float)
	{
		UWorld* World = GTimeLog.World.Get();
		const double Now = FPlatformTime::Seconds();
		if (!World || Now > GTimeLog.Until)
		{
			if (World) UE_LOG(LogLeafline, Log, TEXT("TimeLog: done"));
			GTimeTicker.Reset();
			return false;
		}
		if (Now < GTimeLog.Next) return true;
		GTimeLog.Next = Now + GTimeLog.Every;
		const ALineSystem* L = ALineSystem::Get(World);
		const ABirdSystem* B = ABirdSystem::Get(World);
		float Elapsed = 0.f, Warn = 0.f;
		const bool bDive = B && B->GetDiveClock(Elapsed, Warn);
		UE_LOG(LogLeafline, Log, TEXT("TimeLog: real +%.2f s, dilation x%.3f, sim +%.3f s, pitch x%.3f, aiming %d, slow %.2f, fov %.1f%s"), Now - GTimeLog.Start,
			UGameplayStatics::GetGlobalTimeDilation(World), L ? L->GetSimTime() - GTimeLog.Sim0 : -1.0, B ? B->GetAimPitch() : -1.f,
			B && B->IsAimSlowActive() ? 1 : 0, B ? B->GetAimSlowAmount() : 0.f, B ? B->GetAimFovPull() : 0.f,
			bDive ? *FString::Printf(TEXT(", dive %.3f of %.2f s"), Elapsed, Warn) : TEXT(""));
		return true;
	}

	FAutoConsoleCommandWithWorldAndArgs CmdTimeLog(
		TEXT("Leaf.TimeLog"),
		TEXT("Leaf.TimeLog <seconds> [interval]: log the time dilation, the sim clock, the sound's global pitch and the dive clock every interval (real seconds, default 0.1) for that long (F2, the puff shot's slow time)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World) return;
			const double Now = FPlatformTime::Seconds();
			const ALineSystem* L = ALineSystem::Get(World);
			GTimeLog.World = World;
			GTimeLog.Start = Now;
			GTimeLog.Next = Now;
			GTimeLog.Until = Now + (Args.Num() > 0 ? FCString::Atod(*Args[0]) : 5.0);
			GTimeLog.Every = Args.Num() > 1 ? FMath::Max(0.01, FCString::Atod(*Args[1])) : 0.1;
			GTimeLog.Sim0 = L ? L->GetSimTime() : 0.0;
			if (!GTimeTicker.IsValid()) GTimeTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickTimeLog), 0.f);
		}));
}

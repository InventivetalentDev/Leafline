// Trail ride tests (P6, docs/briefs/gameoff-weekend.md): Leaf.RideRamp switches the ride's speed-up for every ant;
// Leaf.TrailRun times the controlled ant along the trail in reach walking, sprinting or riding. The logic is in named
// functions (see CLAUDE.md on Live Coding and console command lambdas).
#include "AntTreeGame.h"
#include "Debug/LeafDebug.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Colony/TrailNetwork.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/LeaflinePlayerController.h"
#include "Ant/AntCamera.h"
#include "HAL/IConsoleManager.h"
#include "World/DayDirector.h"
#include "Tree/TreeActor.h"
#include "HAL/PlatformProcess.h"

namespace RideTest
{
	enum class EMode : uint8 { Walk, Sprint, RideFlat, Ride };

	const TCHAR* ModeName(EMode M)
	{
		switch (M)
		{
		case EMode::Walk: return TEXT("walk");
		case EMode::Sprint: return TEXT("sprint");
		case EMode::RideFlat: return TEXT("ride (constant speed)");
		default: return TEXT("ride (speeding up)");
		}
	}

	struct FRun
	{
		bool bActive = false;
		bool bTicker = false;
		bool bHome = false;
		EMode Mode = EMode::Walk;
		TArray<EMode> Queue;
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AAntPawn> Ant;
		int32 Path = INDEX_NONE;
		int32 StartIndex = 0;
		int32 Index = 0;
		double StartTime = 0.0;
		double Timeout = 400.0;
		double WaitUntil = -1.0;   // between the runs of a queue
		double SettleUntil = -1.0; // after a teleport home, before the clock starts
		double Walked = 0.0;
		double SprintTime = 0.0;
		FVector LastPos = FVector::ZeroVector;
		FVector StartPos = FVector::ZeroVector;
		bool bRode = false;
		int32 OverrideBefore = -1;
		double ProgressTime = 0.0; // when Index last moved on (a walk that makes none for 4 s is stuck)
		bool bShots = false;     // a screenshot 6 s into each ride ("shots")
		bool bShotTaken = false;
		bool bShotAimed = false;
		bool bAcross = false;    // 3 s into each ride the camera turns across it and is then left alone ("across")
		bool bHitch = false;     // "hitch[<cm>]": a 100 ms stall every 0.25 s while the rider is on wood under that radius (30)
		float HitchRadius = 30.f;
		float FromCm = 0.f;      // "from<m>": runs start this far along the trail (a laden ant at the nest would deposit)
		float Laden = 0.f;       // "laden<size>": the ant carries a piece of that size from the start of each run
		double LastHitch = -10.0;
		int32 Hitches = 0;
	};
	FRun GRun;
	/** The trail of the last run, for "home" from where no trail is in reach (say, at the end of the last one). */
	int32 GLastPath = INDEX_NONE;

	AAntPawn* ControlledAnt(UWorld* World)
	{
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		return PC ? PC->GetAnt() : nullptr;
	}

	ATrailNetwork* TrailsOf(UWorld* World)
	{
		ADayDirector* D = World ? ADayDirector::Get(World) : nullptr;
		return D ? D->GetTrails() : nullptr;
	}

	double TrailLength(const TArray<FTrailPoint>& P, int32 From, int32 To)
	{
		double L = 0.0;
		for (int32 i = FMath::Max(From, 0) + 1; i <= To && i < P.Num(); ++i) L += FVector::Dist(P[i - 1].Pos, P[i].Pos);
		return L;
	}

	void ReleaseInputs()
	{
		if (AAntPawn* Ant = GRun.Ant.Get())
		{
			if (UAntMovementComponent* M = Ant->GetAntMovement()) M->SetDebugSteer(FVector::ZeroVector, false);
		}
		LeafDebug::HoldFollow = 0.f;
	}

	void Finish(const TCHAR* Why)
	{
		ReleaseInputs();
		UAntMovementComponent::SetRideRampOverride(GRun.OverrideBefore);
		GRun.bActive = false;
		GRun.Queue.Reset();
		UE_LOG(LogLeafline, Log, TEXT("TrailRun: done (%s)"), Why);
	}

	/** Starts the next run: home to the trail's start if asked, then the clock starts once the ant has settled. */
	void BeginMode(EMode Mode)
	{
		UWorld* World = GRun.World.Get();
		AAntPawn* Ant = GRun.Ant.Get();
		ATrailNetwork* Trails = TrailsOf(World);
		if (!World || !Ant || !Trails || !Trails->GetPoints(GRun.Path).IsValidIndex(1))
		{
			Finish(TEXT("no trail"));
			return;
		}
		const TArray<FTrailPoint>& P = Trails->GetPoints(GRun.Path);
		GRun.Mode = Mode;
		GRun.bRode = false;
		GRun.bShotTaken = GRun.bShotAimed = false;
		GRun.Hitches = 0;
		GRun.SettleUntil = -1.0;
		int32 From = 0;
		while (From + 2 < P.Num() && TrailLength(P, 0, From) < GRun.FromCm) ++From;
		if (GRun.bHome)
		{
			if (Ant->GetAntMovement()->GetState() == EAntState::Riding) Ant->GetAntMovement()->StopFollow();
			Ant->GetAntMovement()->TeleportTo(P[From].Pos, P[FMath::Min(From + 6, P.Num() - 1)].Pos - P[From].Pos);
			GRun.SettleUntil = World->GetTimeSeconds() + 1.0;
		}
		if (GRun.Laden > 0.f && !Ant->IsCarrying())
		{
			Ant->GiveFragment(GRun.Laden);
			UE_LOG(LogLeafline, Log, TEXT("TrailRun %s: carrying a %.2f piece (mass %.1f)"), ModeName(Mode), GRun.Laden, Ant->GetCarriedMass());
		}
		if (Mode == EMode::RideFlat || Mode == EMode::Ride) UAntMovementComponent::SetRideRampOverride(Mode == EMode::Ride ? 1 : 0);
		GRun.StartIndex = GRun.Index = GRun.bHome ? From : GRun.StartIndex;
		GRun.StartTime = GRun.ProgressTime = World->GetTimeSeconds();
		GRun.Walked = GRun.SprintTime = 0.0;
		GRun.LastPos = GRun.StartPos = Ant->GetAntMovement()->GetSurfacePosition();
	}

	/** One run ended: log it, then start the next of the queue after a pause (and full stamina before a sprint). */
	void EndMode(const TCHAR* Why, bool bReached)
	{
		UWorld* World = GRun.World.Get();
		AAntPawn* Ant = GRun.Ant.Get();
		ATrailNetwork* Trails = TrailsOf(World);
		ReleaseInputs();
		if (World && Ant && Trails)
		{
			const TArray<FTrailPoint>& P = Trails->GetPoints(GRun.Path);
			const double T = World->GetTimeSeconds() - GRun.StartTime;
			const double L = TrailLength(P, GRun.StartIndex, P.Num() - 1);
			const FVector Pos = Ant->GetAntMovement()->GetSurfacePosition();
			UE_LOG(LogLeafline, Log, TEXT("TrailRun %s: %s after %.1f s: trail %d from point %d (%.1f m of trail to its end, %.1f m up), at point %d of %d (%.0f cm from the end, %.1f m of trail covered), moved %.1f m, %.0f cm/s along the trail, sprinting %.0f%% of the time, state %s"),
				ModeName(GRun.Mode), Why, T, GRun.Path, GRun.StartIndex, L / 100.0, (P.Last().Pos.Z - GRun.StartPos.Z) / 100.0, GRun.Index, P.Num(),
				FVector::Dist(Pos, P.Last().Pos), TrailLength(P, GRun.StartIndex, GRun.Index) / 100.0, GRun.Walked / 100.0, T > 0.0 && bReached ? L / T : 0.0, T > 0.0 ? 100.0 * GRun.SprintTime / T : 0.0,
				*UEnum::GetValueAsString(Ant->GetAntMovement()->GetState()));
		}
		if (GRun.Queue.Num() > 0 && World)
		{
			GRun.WaitUntil = World->GetTimeSeconds() + 1.5;
			return;
		}
		Finish(TEXT("all runs logged"));
	}

	bool Tick(float)
	{
		if (!GRun.bActive)
		{
			GRun.bTicker = false;
			return false;
		}
		UWorld* World = GRun.World.Get();
		AAntPawn* Ant = GRun.Ant.Get();
		ATrailNetwork* Trails = TrailsOf(World);
		UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
		if (!World || !M || !Trails || !Trails->GetPoints(GRun.Path).IsValidIndex(1))
		{
			Finish(TEXT("the world, the ant or the trail is gone"));
			GRun.bTicker = false;
			return false;
		}
		const double Now = World->GetTimeSeconds();
		if (GRun.WaitUntil >= 0.0)
		{
			const bool bSprintNext = GRun.Queue.Num() > 0 && GRun.Queue[0] == EMode::Sprint;
			if (Now < GRun.WaitUntil || (bSprintNext && M->GetStamina() < 0.999f)) return true;
			GRun.WaitUntil = -1.0;
			BeginMode(GRun.Queue[0]);
			GRun.Queue.RemoveAt(0);
			return true;
		}
		if (GRun.SettleUntil >= 0.0)
		{
			if (Now < GRun.SettleUntil) return true;
			GRun.SettleUntil = -1.0;
			GRun.StartTime = GRun.ProgressTime = Now;
			GRun.LastPos = GRun.StartPos = M->GetSurfacePosition();
		}
		const TArray<FTrailPoint>& P = Trails->GetPoints(GRun.Path);
		const FVector Pos = M->GetSurfacePosition();
		GRun.Walked += FVector::Dist(Pos, GRun.LastPos);
		GRun.LastPos = Pos;
		if (M->IsSprinting()) GRun.SprintTime += World->GetDeltaSeconds();
		// Progress: the trail point nearest the ant, a little behind to a good way ahead of the last one.
		{
			int32 Best = GRun.Index;
			double BestD2 = TNumericLimits<double>::Max();
			for (int32 k = FMath::Max(GRun.Index - 5, 0); k < FMath::Min(GRun.Index + 60, P.Num()); ++k)
			{
				const double D2 = FVector::DistSquared(P[k].Pos, Pos);
				if (D2 < BestD2) { BestD2 = D2; Best = k; }
			}
			if (Best > GRun.Index) GRun.ProgressTime = Now;
			GRun.Index = FMath::Max(GRun.Index, Best);
		}
		const double Elapsed = Now - GRun.StartTime;
		const double ToEnd = FVector::Dist(Pos, P.Last().Pos);
		if (GRun.Mode == EMode::Ride || GRun.Mode == EMode::RideFlat)
		{
			LeafDebug::HoldFollow = 0.5f;
			const bool bRiding = M->GetState() == EAntState::Riding;
			// Screenshots: at 5 s the camera turns to look along the ride (as a player would), at 6 s the shot. With
			// "across" it turns across the ride at 3 s instead (the ant then crosses the view) and is left alone.
			ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(World->GetFirstPlayerController());
			if (bRiding && GRun.bAcross && !GRun.bShotAimed && Elapsed >= 3.0 && PC && PC->GetAntCamera())
			{
				GRun.bShotAimed = true;
				const FVector Side = FVector::CrossProduct(M->GetBodyUp(), M->GetBodyForward()).GetSafeNormal();
				PC->GetAntCamera()->DebugAimDirection(Side, PC->GetAntCamera()->Tuning.DefaultPitch);
				UE_LOG(LogLeafline, Log, TEXT("TrailRun %s: camera turned across the ride at %.1f s, %.0f cm/s"), ModeName(GRun.Mode), Elapsed, M->GetRideSpeedNow());
			}
			if (bRiding && GRun.bShots && !GRun.bAcross && !GRun.bShotAimed && Elapsed >= 5.0 && PC && PC->GetAntCamera())
			{
				GRun.bShotAimed = true;
				PC->GetAntCamera()->DebugAimDirection(M->GetBodyForward(), PC->GetAntCamera()->Tuning.DefaultPitch);
			}
			if (bRiding && GRun.bShots && !GRun.bShotTaken && Elapsed >= 6.0 && PC)
			{
				GRun.bShotTaken = true;
				UE_LOG(LogLeafline, Log, TEXT("TrailRun %s: screenshot at %.1f s, %.0f cm/s"), ModeName(GRun.Mode), Elapsed, M->GetRideSpeedNow());
				PC->ConsoleCommand(TEXT("shot showui"));
			}
			// Forced hitches on thin wood: the next frame is 100 ms long (the longest a step takes), at speed on a twig.
			if (bRiding && GRun.bHitch && Now - GRun.LastHitch > 0.25)
			{
				const ATreeActor* Tree = ATreeActor::Get(World);
				const int32 B = M->GetCurrentBranch();
				float Radius = 1.0e6f;
				if (Tree && Tree->GetSkeleton().Branches.IsValidIndex(B))
				{
					const FTreeBranch& Br = Tree->GetSkeleton().Branches[B];
					double Best = TNumericLimits<double>::Max();
					for (int32 i = 0; i < Br.Samples.Num(); ++i)
					{
						const double D2 = FVector::DistSquared(Pos, Br.Samples[i]);
						if (D2 < Best) { Best = D2; Radius = Br.SampleRadius[i]; }
					}
				}
				if (Radius < GRun.HitchRadius)
				{
					GRun.LastHitch = Now;
					++GRun.Hitches;
					UE_LOG(LogLeafline, Log, TEXT("TrailRun %s: 100 ms hitch %d on branch %d (radius %.0f cm) at %.0f cm/s"), ModeName(GRun.Mode), GRun.Hitches, B,
						Radius, M->GetRideSpeedNow());
					FPlatformProcess::Sleep(0.1f);
				}
			}
			if (bRiding) GRun.bRode = true;
			if (GRun.bRode && (!bRiding || ToEnd < 20.0))
			{
				const bool bAtEnd = GRun.Index >= P.Num() - 3 || ToEnd < 100.0;
				EndMode(bAtEnd ? TEXT("reached the end") : TEXT("the ride ended early"), bAtEnd);
				return true;
			}
			if (!GRun.bRode && Elapsed > 2.0)
			{
				EndMode(TEXT("never started riding"), false);
				return true;
			}
		}
		else
		{
			// The last point (the leaf's base) can lie where the walk cannot quite reach: within 80 cm of trail counts.
			if (TrailLength(P, GRun.Index, P.Num() - 1) < 80.0 || ToEnd < 40.0)
			{
				EndMode(TEXT("reached the end"), true);
				return true;
			}
			if (Now - GRun.ProgressTime > 4.0)
			{
				EndMode(TEXT("stuck (no progress along the trail for 4 s)"), false);
				return true;
			}
			// Steer for the trail about 50 cm ahead of the nearest point, as a player keeping to it would.
			int32 T = GRun.Index;
			for (double Acc = 0.0; T < P.Num() - 1 && Acc < 50.0; ++T) Acc += FVector::Dist(P[T].Pos, P[T + 1].Pos);
			M->SetDebugSteer((P[T].Pos - Pos).GetSafeNormal(), GRun.Mode == EMode::Sprint);
		}
		if (Elapsed > GRun.Timeout) EndMode(TEXT("timed out"), false);
		return true;
	}

	void StartRuns(const TArray<FString>& Args, UWorld* World)
	{
		const FString What = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("all"));
		if (What == TEXT("stop"))
		{
			if (GRun.bActive) Finish(TEXT("stopped"));
			return;
		}
		AAntPawn* Ant = ControlledAnt(World);
		ATrailNetwork* Trails = TrailsOf(World);
		ADayDirector* D = World ? ADayDirector::Get(World) : nullptr;
		if (!Ant || !Ant->GetAntMovement() || !Trails)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.TrailRun: needs a running day with a controlled ant"));
			return;
		}
		TArray<EMode> Modes;
		if (What == TEXT("walk")) Modes = { EMode::Walk };
		else if (What == TEXT("sprint")) Modes = { EMode::Sprint };
		else if (What == TEXT("ride")) Modes = { EMode::Ride };
		else if (What == TEXT("rideflat")) Modes = { EMode::RideFlat };
		else if (What == TEXT("rides")) Modes = { EMode::RideFlat, EMode::Ride };
		else if (What == TEXT("all")) Modes = { EMode::Walk, EMode::Sprint, EMode::RideFlat, EMode::Ride };
		else
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.TrailRun <walk|sprint|ride|rideflat|rides|all|stop> [home] [shots] [across] [hitch[<cm>]] [from<m>] [laden<size>] [timeout s]"));
			return;
		}
		if (GRun.bActive) Finish(TEXT("replaced by a new run"));
		const UAntMovementComponent* M = Ant->GetAntMovement();
		int32 Path = INDEX_NONE, Index = 0;
		bool bForceHome = false;
		if (!Trails->FindRideStart(M->GetSurfacePosition(), D ? D->Tuning.RideReach : 60.f, M->GetBodyForward(), Path, Index, Ant->GetPathIndex()))
		{
			// Not in reach: the other worker's trail that starts nearest the ant (within 4 m, say at the nest), from its start.
			double Best = 400.0 * 400.0;
			for (int32 p = 0; p < Trails->NumPaths(); ++p)
			{
				const TArray<FTrailPoint>& Pts = Trails->GetPoints(p);
				if (p == Ant->GetPathIndex() || Pts.Num() < 2) continue;
				const double D2 = FVector::DistSquared(Pts[0].Pos, M->GetSurfacePosition());
				if (D2 < Best) { Best = D2; Path = p; Index = 0; }
			}
			const bool bHomeAsked = Args.ContainsByPredicate([](const FString& A) { return A.Equals(TEXT("home"), ESearchCase::IgnoreCase); });
			if (Path == INDEX_NONE && bHomeAsked && GLastPath != INDEX_NONE && GLastPath < Trails->NumPaths() && Trails->GetPoints(GLastPath).Num() > 1)
			{
				Path = GLastPath;
				Index = 0;
				Best = 0.0;
			}
			if (Path == INDEX_NONE)
			{
				UE_LOG(LogLeafline, Warning, TEXT("Leaf.TrailRun: no trail in reach (stand on another worker's trail, at the nest for the whole climb)"));
				return;
			}
			bForceHome = true;
			UE_LOG(LogLeafline, Log, TEXT("Leaf.TrailRun: no trail within ride reach; trail %d starts %.0f cm away, so each run starts there"), Path, FMath::Sqrt(Best));
		}
		const bool bTicker = GRun.bTicker; // a ticker still registered keeps serving the new run
		GRun = FRun();
		GRun.bTicker = bTicker;
		GRun.bActive = true;
		GRun.World = World;
		GRun.Ant = Ant;
		GRun.Path = GLastPath = Path;
		GRun.StartIndex = Index;
		GRun.OverrideBefore = UAntMovementComponent::GetRideRampOverride();
		// Several runs always start from the trail's start; one run from where the ant stands unless "home" is given.
		GRun.bHome = bForceHome || Modes.Num() > 1 || Args.ContainsByPredicate([](const FString& A) { return A.Equals(TEXT("home"), ESearchCase::IgnoreCase); });
		for (int32 i = 1; i < Args.Num(); ++i)
		{
			if (Args[i].IsNumeric()) GRun.Timeout = FMath::Max(10.0, FCString::Atod(*Args[i]));
			if (Args[i].Equals(TEXT("shots"), ESearchCase::IgnoreCase)) GRun.bShots = true;
			if (Args[i].Equals(TEXT("across"), ESearchCase::IgnoreCase)) GRun.bAcross = true;
			if (Args[i].StartsWith(TEXT("hitch"), ESearchCase::IgnoreCase))
			{
				GRun.bHitch = true;
				if (Args[i].Len() > 5) GRun.HitchRadius = FMath::Max(1.f, FCString::Atof(*Args[i].Mid(5)));
			}
			if (Args[i].StartsWith(TEXT("from"), ESearchCase::IgnoreCase)) GRun.FromCm = 100.f * FMath::Max(0.f, FCString::Atof(*Args[i].Mid(4)));
			if (Args[i].StartsWith(TEXT("laden"), ESearchCase::IgnoreCase)) GRun.Laden = FMath::Clamp(FCString::Atof(*Args[i].Mid(5)), 0.f, 1.f);
		}
		const TArray<FTrailPoint>& P = Trails->GetPoints(Path);
		UE_LOG(LogLeafline, Log, TEXT("TrailRun: %s on trail %d (%d points, %.1f m from its start, %.1f m from point %d), timeout %.0f s"),
			*What, Path, P.Num(), TrailLength(P, 0, P.Num() - 1) / 100.0, TrailLength(P, Index, P.Num() - 1) / 100.0, Index, GRun.Timeout);
		GRun.Queue = Modes;
		const EMode First = GRun.Queue[0];
		GRun.Queue.RemoveAt(0);
		BeginMode(First);
		if (GRun.bActive && !GRun.bTicker)
		{
			GRun.bTicker = true;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&RideTest::Tick));
		}
	}

	/** Leaf.TrailFork <metres> [degrees]: a new trail that copies the trail in reach (from its start) for that many metres,
	 *  then turns off it by that angle (30) round the surface normal for 3 m, every point projected onto the bark. */
	void MakeTrailFork(const TArray<FString>& Args, UWorld* World)
	{
		AAntPawn* Ant = ControlledAnt(World);
		ATrailNetwork* Trails = TrailsOf(World);
		const ATreeActor* Tree = World ? ATreeActor::Get(World) : nullptr;
		ADayDirector* D = World ? ADayDirector::Get(World) : nullptr;
		if (!Ant || !Trails || !Tree || Args.Num() < 1)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.TrailFork <metres> [degrees]: needs a running day, a controlled ant and a trail in reach"));
			return;
		}
		const UAntMovementComponent* M = Ant->GetAntMovement();
		int32 Path = INDEX_NONE, Index = 0;
		if (!Trails->FindRideStart(M->GetSurfacePosition(), D ? D->Tuning.RideReach : 60.f, M->GetBodyForward(), Path, Index, Ant->GetPathIndex()))
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.TrailFork: no trail in reach"));
			return;
		}
		const TArray<FTrailPoint>& P = Trails->GetPoints(Path);
		const double At = 100.0 * FMath::Max(1.0, FCString::Atod(*Args[0]));
		const double Deg = Args.Num() > 1 ? FCString::Atod(*Args[1]) : 30.0;
		TArray<FTrailPoint> Fork;
		int32 Split = 0;
		for (double Along = 0.0; Split < P.Num(); ++Split)
		{
			if (Split > 0) Along += FVector::Dist(P[Split - 1].Pos, P[Split].Pos);
			// From 1.5 m up, so a ride from the nest takes the original trail (the newer path would win a tie there).
			if (Along >= 150.0) Fork.Add(P[Split]);
			if (Along >= At) break;
		}
		if (Split + 1 >= P.Num() || Fork.Num() < 2)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.TrailFork: trail %d is shorter than %.0f m"), Path, At / 100.0);
			return;
		}
		const FTreeField& F = Tree->GetField();
		FVector Pos = Fork.Last().Pos, N = Fork.Last().Normal;
		FVector Dir = (P[Split + 1].Pos - P[Split].Pos).GetSafeNormal();
		Dir = FQuat(N, FMath::DegreesToRadians(Deg)).RotateVector(Dir);
		for (int32 k = 0; k < 30; ++k)
		{
			Dir = (Dir - N * FVector::DotProduct(Dir, N)).GetSafeNormal();
			FVector Q = Pos + Dir * 10.0, QN;
			if (!F.Project(Q, QN, M->Tuning.RideHeight)) break;
			Fork.Add({ Q, QN });
			Pos = Q;
			N = QN;
		}
		const int32 NewPath = Trails->AddRoutePath(Fork);
		UE_LOG(LogLeafline, Log, TEXT("Leaf.TrailFork: trail %d copies trail %d for %.1f m (to point %d), then turns %.0f deg off it for %.1f m"),
			NewPath, Path, At / 100.0, Split, Deg, (Fork.Num() - Split - 1) * 0.1);
	}

	void SetRideRamp(const TArray<FString>& Args, UWorld* World)
	{
		AAntPawn* Ant = ControlledAnt(World);
		const UAntMovementComponent* M = Ant ? Ant->GetAntMovement() : nullptr;
		int32 Value;
		if (Args.Num() > 0) Value = FCString::Atoi(*Args[0]);
		else Value = (M ? M->IsRideRampOn() : UAntMovementComponent::GetRideRampOverride() == 1) ? 0 : 1;
		UAntMovementComponent::SetRideRampOverride(Value);
		const FAntMoveTuning T = M ? M->Tuning : FAntMoveTuning();
		if (Value < 0)
		{
			UE_LOG(LogLeafline, Log, TEXT("Leaf.RideRamp: each ant's bRideRamp decides (this ant: %s)"), M && M->IsRideRampOn() ? TEXT("speeding up") : TEXT("constant"));
		}
		else if (Value)
		{
			UE_LOG(LogLeafline, Log, TEXT("Leaf.RideRamp 1: trail rides speed up from %.0f to %.0f cm/s over %.1f s, easing back before junctions and the end; the camera pulls back at speed"), T.RideSpeed, T.RideTopSpeed, T.RideRampSeconds);
		}
		else
		{
			UE_LOG(LogLeafline, Log, TEXT("Leaf.RideRamp 0: trail rides at a constant %.0f cm/s, as before"), T.RideSpeed);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs CmdRideRamp(
		TEXT("Leaf.RideRamp"),
		TEXT("Leaf.RideRamp [0|1|-1]: trail rides speed up (1) or keep the constant speed of before (0), for every ant from now on; -1 leaves it to each ant's bRideRamp. No argument toggles."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SetRideRamp));

	FAutoConsoleCommandWithWorldAndArgs CmdTrailFork(
		TEXT("Leaf.TrailFork"),
		TEXT("Leaf.TrailFork <metres> [degrees]: lay a trail that copies the trail in reach for that many metres, then turns off it by that angle (30) for 3 m (a fork in the scent trails with no branch junction; tests the ride's fork easing)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&MakeTrailFork));

	FAutoConsoleCommandWithWorldAndArgs CmdTrailRun(
		TEXT("Leaf.TrailRun"),
		TEXT("Leaf.TrailRun <walk|sprint|ride|rideflat|rides|all|stop> [home] [shots] [across] [hitch[<cm>]] [from<m>] [laden<size>] [timeout s]: time the controlled ant along the trail in reach to its end (walk and sprint steer along it, ride holds the ride button with the speed-up on, rideflat with it off). Several runs (rides, all) each start from the trail's start; home does that for one run too; shots takes a screenshot 6 s into each ride; across turns the camera across each ride 3 s in and leaves it; hitch stalls the game 100 ms every 0.25 s while the rider is on wood under 30 cm radius (hitch60: 60 cm); from5 starts runs 5 m along the trail; laden0.4 gives the ant a 0.4 piece at the start of each run."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StartRuns));
}

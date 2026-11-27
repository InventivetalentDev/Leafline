// N1 step 2 tests (knot dents, docs/briefs/gameoff-new-features.md, test 5): Leaf.KnotWalk walks the controlled ant over a
// knot (straight across, along the rim, round it) at walk, sprint and ride speed, laden and empty, and logs what the
// walker and the camera did; Leaf.KnotOnRoute puts test knots on a line's route so recruits cross them. The logic is in
// named functions (CLAUDE.md: Live Coding and console command lambdas).
#include "AntTreeGame.h"
#include "Debug/LeafDebug.h"
#include "Tree/TreeActor.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Ant/AntCamera.h"
#include "Colony/ColonyTypes.h"
#include "Colony/LineSystem.h"
#include "Colony/TrailNetwork.h"
#include "Camera/PlayerCameraManager.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Game/LeaflinePlayerController.h"
#include "HAL/IConsoleManager.h"
#include "World/DayDirector.h"
#include "EngineUtils.h"

namespace KnotWalkTest
{
	enum class EPath : uint8 { Across, Rim, Round };
	enum class ESpeed : uint8 { Walk, Sprint, Ride };

	struct FCase
	{
		EPath Path = EPath::Across;
		ESpeed Speed = ESpeed::Walk;
		bool bLaden = false;
	};

	const TCHAR* PathName(EPath P) { return P == EPath::Across ? TEXT("across") : P == EPath::Rim ? TEXT("along the rim") : TEXT("round"); }
	const TCHAR* SpeedName(ESpeed S) { return S == ESpeed::Walk ? TEXT("walk") : S == ESpeed::Sprint ? TEXT("sprint") : TEXT("ride"); }
	/** A generous top speed per case (cm/s), for telling a snap from fast going (walking on a trail is 1.7 times as fast,
	 *  and the ride trails of earlier cases lie on the later paths). */
	double SpeedBound(ESpeed S) { return S == ESpeed::Walk ? 450.0 : S == ESpeed::Sprint ? 850.0 : 1250.0; }

	struct FState
	{
		bool bActive = false;
		bool bTicker = false;
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AAntPawn> Ant;
		int32 Knot = INDEX_NONE;
		TArray<FCase> Queue;
		FCase Case;
		TArray<FTrailPoint> Points;
		double PathLength = 0.0;
		int32 Nearest = 0;
		double Start = 0.0;       // the clock of this case (after settling)
		double SettleUntil = -1.0;
		double WaitUntil = -1.0;  // between cases
		double LastProgress = 0.0;
		bool bRode = false;
		bool bStarted = false;
		FVector LastPos = FVector::ZeroVector;
		FVector LastCam = FVector::ZeroVector;
		FVector LastN = FVector::UpVector;
		double Walked = 0.0;
		double TopSpeed = 0.0;
		double MaxStep = 0.0;       // largest frame step beyond what the speed bound allows (cm)
		double MaxTurn = 0.0;       // largest change of the drawn up vector in one frame, scaled to a 60 fps frame (deg)
		int32 Frames = 0;
		double MaxRawTurn = 0.0;    // ... and of the raw surface normal (the drawn one follows it with UpRate)
		FVector LastUp = FVector::UpVector;
		double MaxProjErr = 0.0;
		double MaxDent = 0.0;       // deepest dent under the ant (cm)
		double MinCamField = 1.0e9; // camera's distance to the walking field (cm; < 0 inside wood)
		double MinCamMesh = 1.0e9;  // ... and to the field without dents (the drawn mesh)
		double MaxCamJump = 0.0;    // camera frame jump beyond the ant's own step (cm)
		double MinToCentre = 1.0e9;
		double InHollow = 0.0;
		double SlowFor = 0.0;
		double StallTime = 0.0;
		int32 Stalls = 0;
		int32 Passed = 0;
		int32 Failed = 0;
	};
	FState G;

	AAntPawn* ControlledAnt(UWorld* World)
	{
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		return PC ? PC->GetAnt() : nullptr;
	}

	/** The case's path over the knot, as points 1.5 cm above the walking field (the ants' ride height). A straight line
	 *  stops where it would leave the knot's branch. */
	void BuildPoints(const ATreeActor& Tree, const FTreeKnot& K, const FCase& C, TArray<FTrailPoint>& Out)
	{
		Out.Reset();
		const FTreeField& Field = Tree.GetField();
		const double RA = K.Radius * K.Aspect, R = K.Radius;
		TArray<FVector> Raw;
		if (C.Path == EPath::Round)
		{
			// A bit more than a full turn on an oval 1.25 times the hollow's: over the rim's inner slope.
			for (int32 i = 0; i <= 72; ++i)
			{
				const double A = 2.0 * PI * i / 64.0;
				Raw.Add(K.Center + K.Along * (1.25 * RA * FMath::Cos(A)) + K.Side * (1.25 * R * FMath::Sin(A)));
			}
		}
		else
		{
			// Rides start further back, so the ride's speed-up has built by the knot.
			const double Before = C.Speed == ESpeed::Ride ? 700.0 : 200.0;
			const double After = C.Speed == ESpeed::Ride ? 250.0 : 200.0;
			const FVector Off = C.Path == EPath::Rim ? K.Side * (1.3 * R) : FVector::ZeroVector;
			for (double S = -Before; S <= After + 1.0; S += 10.0) Raw.Add(K.Center + Off + K.Along * S);
		}
		bool bStarted = false;
		for (const FVector& P0 : Raw)
		{
			FVector P = P0 + K.Normal * 30.0, N;
			int32 Branch = INDEX_NONE;
			const bool bOk = Field.Project(P, N, 1.5) && FVector::Dist(P, P0) < 45.0;
			if (bOk) Field.Distance(P, &Branch);
			if (!bOk || Branch != K.Branch)
			{
				if (bStarted) break; // left the branch past the knot: the path ends here
				continue;            // not on the branch yet (before the knot): start later
			}
			bStarted = true;
			FTrailPoint& T = Out.AddDefaulted_GetRef();
			T.Pos = P;
			T.Normal = N;
		}
	}

	void ResetMetrics(const FVector& Pos, const FVector& Cam, const FVector& N)
	{
		G.LastPos = Pos;
		G.LastCam = Cam;
		G.LastN = N;
		G.LastUp = N;
		G.Frames = 0;
		G.Walked = G.TopSpeed = G.MaxStep = G.MaxTurn = G.MaxRawTurn = G.MaxProjErr = G.MaxDent = G.MaxCamJump = G.InHollow = G.SlowFor = G.StallTime = 0.0;
		G.MinCamField = G.MinCamMesh = G.MinToCentre = 1.0e9;
		G.Stalls = 0;
		G.Nearest = 0;
		G.bRode = false;
	}

	void Release()
	{
		if (AAntPawn* Ant = G.Ant.Get())
		{
			if (UAntMovementComponent* M = Ant->GetAntMovement()) M->SetDebugSteer(FVector::ZeroVector, false);
		}
		LeafDebug::HoldFollow = 0.f;
	}

	void Finish(const TCHAR* Why)
	{
		Release();
		G.bActive = false;
		G.Queue.Reset();
		UE_LOG(LogLeafline, Log, TEXT("KnotWalk: done (%s): %d passed, %d failed"), Why, G.Passed, G.Failed);
	}

	/** Puts the ant at the start of the next case (with or without a piece) and lets it settle a second. */
	bool BeginCase()
	{
		UWorld* World = G.World.Get();
		AAntPawn* Ant = G.Ant.Get();
		ATreeActor* Tree = ATreeActor::Get(World);
		if (!World || !Ant || !Tree || !Tree->GetKnots().IsValidIndex(G.Knot) || G.Queue.Num() == 0) return false;
		G.Case = G.Queue[0];
		G.Queue.RemoveAt(0);
		const FTreeKnot& K = Tree->GetKnots()[G.Knot];
		BuildPoints(*Tree, K, G.Case, G.Points);
		if (G.Points.Num() < 4)
		{
			UE_LOG(LogLeafline, Warning, TEXT("KnotWalk knot %d %s: no path on the knot's branch"), G.Knot, PathName(G.Case.Path));
			++G.Failed;
			return BeginCase();
		}
		G.PathLength = 0.0;
		for (int32 i = 1; i < G.Points.Num(); ++i) G.PathLength += FVector::Dist(G.Points[i - 1].Pos, G.Points[i].Pos);
		UAntMovementComponent* M = Ant->GetAntMovement();
		if (M->GetState() == EAntState::Riding) M->StopFollow();
		if (G.Case.bLaden && !Ant->IsCarrying()) Ant->GiveFragment(0.5f);
		if (!G.Case.bLaden && Ant->IsCarrying()) Ant->ClearFragment();
		M->TeleportTo(G.Points[0].Pos, G.Points[FMath::Min(5, G.Points.Num() - 1)].Pos - G.Points[0].Pos);
		if (ALeaflinePlayerController* PC = Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()))
		{
			if (PC->GetAntCamera()) PC->GetAntCamera()->SetTarget(Ant, false);
		}
		if (G.Case.Speed == ESpeed::Ride)
		{
			// The test trail: the path itself, as another worker's trail the ant can ride.
			ADayDirector* D = ADayDirector::Get(World);
			if (ATrailNetwork* Trails = D ? D->GetTrails() : nullptr)
			{
				const int32 Path = Trails->StartPath(G.Points[0].Pos, G.Points[0].Normal, true);
				for (int32 i = 1; i < G.Points.Num(); ++i) Trails->AddPoint(Path, G.Points[i].Pos, G.Points[i].Normal, true);
			}
		}
		G.bStarted = false;
		// A sprint starts with full stamina (up to 8 s of waiting); everything else after a second's settling.
		G.SettleUntil = World->GetTimeSeconds() + 1.0;
		return true;
	}

	void EndCase(const TCHAR* Why, bool bReached)
	{
		Release();
		// A snap: a step well beyond the speed, the drawn ant turning more than 15 degrees in a 60 fps frame, or the camera
		// jumping more than 8 cm beyond the ant's own step.
		const bool bSnap = G.MaxStep > 4.0 || G.MaxTurn > 15.0 || G.MaxCamJump > 8.0;
		const bool bPass = bReached && G.Stalls == 0 && G.MaxProjErr < 1.0 && G.MinCamField > 5.0 && G.MinCamMesh > 2.0 && !bSnap;
		(bPass ? G.Passed : G.Failed)++;
		UWorld* World = G.World.Get();
		const double T = World ? World->GetTimeSeconds() - G.Start : 0.0;
		UE_LOG(LogLeafline, Log, TEXT("KnotWalk knot %d %s %s %s: %s in %.1f s; %.0f cm gone (path %.0f), top speed %.0f cm/s; stalls %d (%.1f s); largest step beyond the speed %.1f cm, largest turn of the drawn ant %.1f deg per 60th of a second (raw normal %.1f; %.0f fps); projection error up to %.2f cm; up to %.1f cm deep in the dent; nearest the centre %.0f cm, %.2f s in the hollow; camera: nearest wood %.0f cm (the drawn bark %.0f cm), largest jump %.1f cm: %s"),
			G.Knot, PathName(G.Case.Path), SpeedName(G.Case.Speed), G.Case.bLaden ? TEXT("laden") : TEXT("empty"), Why, T, G.Walked, G.PathLength,
			G.TopSpeed, G.Stalls, G.StallTime, G.MaxStep, G.MaxTurn, G.MaxRawTurn, T > 0.0 ? G.Frames / T : 0.0, G.MaxProjErr, G.MaxDent, G.MinToCentre, G.InHollow,
			G.MinCamField, G.MinCamMesh, G.MaxCamJump, bPass ? TEXT("PASS") : TEXT("FAIL"));
		G.WaitUntil = World ? World->GetTimeSeconds() + 0.5 : 0.0;
	}

	bool Tick(float)
	{
		if (!G.bActive) { G.bTicker = false; return false; }
		UWorld* World = G.World.Get();
		AAntPawn* Ant = G.Ant.Get();
		ATreeActor* Tree = ATreeActor::Get(World);
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		if (!World || !Ant || !Tree || !PC || !Ant->GetAntMovement() || !Tree->GetKnots().IsValidIndex(G.Knot))
		{
			Finish(TEXT("the world, the ant or the knot is gone"));
			G.bTicker = false;
			return false;
		}
		UAntMovementComponent* M = Ant->GetAntMovement();
		const double Now = World->GetTimeSeconds();
		const double Dt = FMath::Max((double)World->GetDeltaSeconds(), 1e-4);
		if (G.WaitUntil >= 0.0)
		{
			if (Now < G.WaitUntil) return true;
			G.WaitUntil = -1.0;
			if (!BeginCase()) { Finish(TEXT("all cases run")); G.bTicker = false; return false; }
			return true;
		}
		const FVector Pos = M->GetSurfacePosition();
		const FVector N = M->GetSurfaceNormal();
		const FVector Cam = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
		if (!G.bStarted)
		{
			const bool bSprintWait = G.Case.Speed == ESpeed::Sprint && M->GetStamina() < 0.98f && Now < G.SettleUntil + 8.0;
			if (Now < G.SettleUntil || bSprintWait) return true;
			G.bStarted = true;
			G.Start = G.LastProgress = Now;
			ResetMetrics(Pos, Cam, N);
			return true;
		}
		const FTreeKnot& K = Tree->GetKnots()[G.Knot];
		const FTreeField& Field = Tree->GetField();

		// The walker.
		const double Step = FVector::Dist(Pos, G.LastPos);
		G.Walked += Step;
		G.TopSpeed = FMath::Max(G.TopSpeed, Step / Dt);
		G.MaxStep = FMath::Max(G.MaxStep, Step - SpeedBound(G.Case.Speed) * Dt);
		const FVector Up = M->GetShownUp();
		const double Per60 = (1.0 / 60.0) / Dt; // these runs go at whatever frame rate the machine gives them
		++G.Frames;
		G.MaxRawTurn = FMath::Max(G.MaxRawTurn, Per60 * FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(N, G.LastN), -1.0, 1.0))));
		G.MaxTurn = FMath::Max(G.MaxTurn, Per60 * FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Up, G.LastUp), -1.0, 1.0))));
		G.LastUp = Up;
		G.MaxProjErr = FMath::Max(G.MaxProjErr, M->GetLastProjectionError());
		G.MaxDent = FMath::Max(G.MaxDent, Field.DentOffset(Pos));
		G.MinToCentre = FMath::Min(G.MinToCentre, FVector::Dist(Pos, K.Center));
		if (K.Contains(Pos)) G.InHollow += Dt;
		// The camera: never inside wood, neither the dented field nor the drawn (undented) bark, and no jumps.
		const double CamD = Field.Distance(Cam);
		G.MinCamField = FMath::Min(G.MinCamField, CamD);
		G.MinCamMesh = FMath::Min(G.MinCamMesh, CamD - Field.DentOffset(Cam));
		G.MaxCamJump = FMath::Max(G.MaxCamJump, FVector::Dist(Cam, G.LastCam) - Step);
		G.LastPos = Pos;
		G.LastCam = Cam;
		G.LastN = N;

		// Progress along the path.
		int32 Best = G.Nearest;
		double BestD2 = TNumericLimits<double>::Max();
		for (int32 k = FMath::Max(0, G.Nearest - 2); k < FMath::Min(G.Points.Num(), G.Nearest + 40); ++k)
		{
			const double D2 = FVector::DistSquared(G.Points[k].Pos, Pos);
			if (D2 < BestD2) { BestD2 = D2; Best = k; }
		}
		if (Best > G.Nearest) G.LastProgress = Now;
		G.Nearest = FMath::Max(G.Nearest, Best);
		const bool bAtEnd = G.Nearest >= G.Points.Num() - 3;

		if (G.Case.Speed == ESpeed::Ride)
		{
			LeafDebug::HoldFollow = 0.5f;
			const bool bRiding = M->GetState() == EAntState::Riding;
			if (bRiding) G.bRode = true;
			if (G.bRode && (!bRiding || bAtEnd))
			{
				EndCase(bAtEnd ? TEXT("reached the end") : TEXT("the ride ended early"), bAtEnd);
				return true;
			}
			if (!G.bRode && Now - G.Start > 2.0)
			{
				EndCase(TEXT("never started riding"), false);
				return true;
			}
		}
		else
		{
			if (bAtEnd)
			{
				EndCase(TEXT("reached the end"), true);
				return true;
			}
			// Stalls: under 30 cm/s for 0.4 s while steering.
			if (Step / Dt < 30.0) G.SlowFor += Dt;
			else G.SlowFor = 0.0;
			if (G.SlowFor >= 0.4) G.StallTime += Dt;
			if (G.SlowFor >= 0.4 && G.SlowFor - Dt < 0.4) ++G.Stalls;
			if (Now - G.LastProgress > 3.0)
			{
				EndCase(TEXT("stuck (no progress for 3 s)"), false);
				return true;
			}
			// Steer for the path about 40 cm ahead of the nearest point, as a player keeping to it would.
			int32 T = G.Nearest;
			for (double Acc = 0.0; T < G.Points.Num() - 1 && Acc < 40.0; ++T) Acc += FVector::Dist(G.Points[T].Pos, G.Points[T + 1].Pos);
			M->SetDebugSteer((G.Points[T].Pos - Pos).GetSafeNormal(), G.Case.Speed == ESpeed::Sprint);
		}
		if (Now - G.Start > 30.0) EndCase(TEXT("timed out"), false);
		return true;
	}

	void Start(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() > 0 && Args[0].Equals(TEXT("stop"), ESearchCase::IgnoreCase))
		{
			if (G.bActive) Finish(TEXT("stopped"));
			return;
		}
		AAntPawn* Ant = ControlledAnt(World);
		ATreeActor* Tree = ATreeActor::Get(World);
		if (!Ant || !Ant->GetAntMovement() || !Tree || Tree->GetKnots().Num() == 0)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.KnotWalk: needs a running day, a controlled ant and knots"));
			return;
		}
		const int32 Knot = Args.Num() > 0 && Args[0].IsNumeric() ? FCString::Atoi(*Args[0])
			: Tree->FindNearestKnot(Ant->GetAntMovement()->GetSurfacePosition(), 1.0e9);
		if (!Tree->GetKnots().IsValidIndex(Knot))
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.KnotWalk: no knot %d"), Knot);
			return;
		}
		auto Pick = [&](int32 i, const TCHAR* All) { return Args.Num() > i ? Args[i].ToLower() : FString(All); };
		const FString PathArg = Pick(1, TEXT("all")), SpeedArg = Pick(2, TEXT("all")), LoadArg = Pick(3, TEXT("both"));
		TArray<EPath> Paths;
		if (PathArg == TEXT("across") || PathArg == TEXT("all")) Paths.Add(EPath::Across);
		if (PathArg == TEXT("rim") || PathArg == TEXT("all")) Paths.Add(EPath::Rim);
		if (PathArg == TEXT("round") || PathArg == TEXT("all")) Paths.Add(EPath::Round);
		TArray<ESpeed> Speeds;
		if (SpeedArg == TEXT("walk") || SpeedArg == TEXT("all")) Speeds.Add(ESpeed::Walk);
		if (SpeedArg == TEXT("sprint") || SpeedArg == TEXT("all")) Speeds.Add(ESpeed::Sprint);
		if (SpeedArg == TEXT("ride") || SpeedArg == TEXT("all")) Speeds.Add(ESpeed::Ride);
		TArray<bool> Loads;
		if (LoadArg == TEXT("empty") || LoadArg == TEXT("both")) Loads.Add(false);
		if (LoadArg == TEXT("laden") || LoadArg == TEXT("both")) Loads.Add(true);
		if (G.bActive) Finish(TEXT("replaced"));
		const bool bTickerRunning = G.bTicker;
		G = FState();
		G.bTicker = bTickerRunning;
		for (EPath P : Paths)
			for (ESpeed S : Speeds)
				for (bool L : Loads) G.Queue.Add({ P, S, L });
		if (G.Queue.Num() == 0)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.KnotWalk [knot] [across|rim|round|all] [walk|sprint|ride|all] [empty|laden|both] | stop"));
			return;
		}
		G.bActive = true;
		G.World = World;
		G.Ant = Ant;
		G.Knot = Knot;
		UE_LOG(LogLeafline, Log, TEXT("KnotWalk: %d cases over knot %d (%s), dents %s"), G.Queue.Num(), Knot,
			*Tree->GetKnots()[Knot].Center.ToCompactString(), Tree->AreKnotDentsActive() ? TEXT("on") : TEXT("off"));
		if (!BeginCase()) { Finish(TEXT("could not start")); return; }
		if (!G.bTicker)
		{
			G.bTicker = true;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
		}
	}

	/** Leaf.KnotOnRoute [line] [n]: n test knots (default 3) spread over the trunk and limb part of a line's route, each
	 *  lengthwise on it, so recruits walk straight through their dents. */
	void KnotOnRoute(const TArray<FString>& Args, UWorld* World)
	{
		ADayDirector* D = ADayDirector::Get(World);
		ALineSystem* Lines = D ? D->GetLineSystem() : nullptr;
		ATreeActor* Tree = ATreeActor::Get(World);
		const int32 LineIdx = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
		const int32 Count = Args.Num() > 1 ? FMath::Clamp(FCString::Atoi(*Args[1]), 1, 8) : 3;
		if (!Lines || !Tree || !Lines->GetLines().IsValidIndex(LineIdx))
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.KnotOnRoute: no line %d"), LineIdx);
			return;
		}
		const TArray<FTrailPoint>& Route = Lines->GetLines()[LineIdx].Route;
		const FTreeSkeleton& S = Tree->GetSkeleton();
		// Route points on the trunk or a limb at least 60 cm thick, 3 m above the ground.
		TArray<int32> Ok;
		for (int32 i = 1; i + 1 < Route.Num(); ++i)
		{
			int32 B = INDEX_NONE;
			Tree->GetField().Distance(Route[i].Pos, &B);
			if (!S.Branches.IsValidIndex(B) || S.Branches[B].Level < 0 || S.Branches[B].Level > 1 || Route[i].Pos.Z < 300.0) continue;
			Ok.Add(i);
		}
		if (Ok.Num() < Count)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.KnotOnRoute: line %d has only %d route points on the trunk and limbs"), LineIdx, Ok.Num());
			return;
		}
		for (int32 k = 0; k < Count; ++k)
		{
			const int32 i = Ok[FMath::Clamp((int32)((k + 0.5) * Ok.Num() / Count), 0, Ok.Num() - 1)];
			const FVector Along = (Route[i + 1].Pos - Route[i - 1].Pos).GetSafeNormal();
			const int32 Added = Tree->DebugAddKnot(Route[i].Pos, Along);
			UE_LOG(LogLeafline, Log, TEXT("Leaf.KnotOnRoute: line %d, route point %d of %d (%.1f m up): knot %d"), LineIdx, i, Route.Num(), Route[i].Pos.Z / 100.0, Added);
		}
	}

	/** Leaf.KnotWatch: every ant that is not the player's entering a knot's hollow is logged (with the deepest the dent
	 *  took it and whether it got out again), so a recruit test shows the recruits really went through the dents. */
	struct FWatch
	{
		bool bOn = false;
		bool bTicker = false;
		TWeakObjectPtr<UWorld> World;
		TMap<TWeakObjectPtr<AAntPawn>, int32> InKnot;  // ant -> knot it is in
		TMap<TWeakObjectPtr<AAntPawn>, double> Deepest;
		int32 Entries = 0;
		int32 Exits = 0;
	};
	FWatch GW;

	bool WatchTick(float)
	{
		UWorld* World = GW.World.Get();
		ATreeActor* Tree = World ? ATreeActor::Get(World) : nullptr;
		if (!GW.bOn || !World || !Tree) { GW.bTicker = false; return false; }
		APawn* Player = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
		for (TActorIterator<AAntPawn> It(World); It; ++It)
		{
			AAntPawn* Ant = *It;
			if (!Ant || Ant == Player || !Ant->GetAntMovement() || Ant->IsHidden()) continue;
			const FVector P = Ant->GetAntMovement()->GetSurfacePosition();
			const int32 K = Tree->FindKnotAt(P);
			const int32* Was = GW.InKnot.Find(Ant);
			if (K != INDEX_NONE)
			{
				double& Deep = GW.Deepest.FindOrAdd(Ant);
				Deep = FMath::Max(Deep, Tree->GetField().DentOffset(P));
				if (!Was || *Was != K)
				{
					GW.InKnot.Add(Ant, K);
					++GW.Entries;
					UE_LOG(LogLeafline, Log, TEXT("KnotWatch: %s enters knot %d (%s, %s)"), *Ant->GetName(), K,
						*UEnum::GetValueAsString(Ant->GetAntMovement()->GetState()), Ant->IsCarrying() ? TEXT("laden") : TEXT("empty"));
				}
			}
			else if (Was)
			{
				++GW.Exits;
				UE_LOG(LogLeafline, Log, TEXT("KnotWatch: %s leaves knot %d (down to %.1f cm in the dent, %s)"), *Ant->GetName(), *Was,
					GW.Deepest.FindRef(Ant), *UEnum::GetValueAsString(Ant->GetAntMovement()->GetState()));
				GW.InKnot.Remove(Ant);
				GW.Deepest.Remove(Ant);
			}
		}
		return true;
	}

	void Watch(const TArray<FString>& Args, UWorld* World)
	{
		const bool bOn = Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !GW.bOn;
		if (!bOn)
		{
			UE_LOG(LogLeafline, Log, TEXT("KnotWatch: off (%d entries, %d exits; %d ants still in a knot)"), GW.Entries, GW.Exits, GW.InKnot.Num());
			GW.bOn = false;
			return;
		}
		const bool bTicker = GW.bTicker;
		GW = FWatch();
		GW.bTicker = bTicker;
		GW.bOn = true;
		GW.World = World;
		UE_LOG(LogLeafline, Log, TEXT("KnotWatch: on"));
		if (!GW.bTicker)
		{
			GW.bTicker = true;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&WatchTick));
		}
	}

	FAutoConsoleCommandWithWorldAndArgs CmdKnotWatch(
		TEXT("Leaf.KnotWatch"),
		TEXT("Leaf.KnotWatch [0|1]: log every unattended ant (recruits, returning scouts) entering and leaving a knot's hollow, with how deep the dent took it; 0 logs the totals."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { Watch(Args, World); }));

	FAutoConsoleCommandWithWorldAndArgs CmdKnotWalk(
		TEXT("Leaf.KnotWalk"),
		TEXT("Leaf.KnotWalk [knot] [across|rim|round|all] [walk|sprint|ride|all] [empty|laden|both] | stop: scripted walks of the controlled ant over a knot (default the nearest, every combination), each logged with its stalls, steps, normal turns, projection error, dent depth and the camera's clearance and jumps, and PASS or FAIL."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { Start(Args, World); }));

	FAutoConsoleCommandWithWorldAndArgs CmdKnotOnRoute(
		TEXT("Leaf.KnotOnRoute"),
		TEXT("Leaf.KnotOnRoute [line] [n]: n test knots (default 3) on a line's route over the trunk and limbs, lengthwise, with dents if they are on, so its recruits walk through them (gone at the next placement)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { KnotOnRoute(Args, World); }));
}

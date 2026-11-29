// W1 tests ("the big one is yours to carry", FCleanCutTuning::bHandCarry): Leaf.PrizeTest gives the controlled ant a piece
// as if just cut (a prize when over the mark), or walks it home along its route as a scripted player who grips at each
// gust warning, or rides its trail home laden. Outcomes are logged ("PrizeTest: ...") for the checks. The logic is in
// named functions (CLAUDE.md: Live Coding and console command lambdas).
#include "AntTreeGame.h"
#include "Debug/LeafDebug.h"
#include "Ant/AntPawn.h"
#include "Ant/AntMovementComponent.h"
#include "Colony/TrailNetwork.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Game/LeaflinePlayerController.h"
#include "HAL/IConsoleManager.h"
#include "World/DayDirector.h"
#include "World/WindSystem.h"

namespace PrizeTest
{
	struct FRun
	{
		bool bActive = false;
		bool bTicker = false;
		bool bGrip = true;      // grip from each gust warning until the gust is over
		bool bRide = false;     // hold the ride button instead of walking (riding does not grip)
		float GustEvery = 0.f;  // > 0: a full gust after this many seconds of calm
		bool bGustNow = false;  // a full gust at the start (its warning, then the gust over the first seconds of the trip)
		double Timeout = 400.0;
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AAntPawn> Ant;
		int32 Worker = INDEX_NONE;
		TArray<FVector> Route;  // Route[0] at the nest
		int32 Index = 0;
		double Start = 0.0;
		double CalmSince = 0.0;
		double ProgressTime = 0.0;
		double LastLog = 0.0;
		int32 Grips = 0;
		int32 Gusts = 0;
		bool bGripping = false;
		bool bRode = false;
		float StartValue = 0.f;
	};
	FRun GRun;

	AAntPawn* ControlledAnt(UWorld* World)
	{
		ALeaflinePlayerController* PC = World ? Cast<ALeaflinePlayerController>(World->GetFirstPlayerController()) : nullptr;
		return PC ? PC->GetAnt() : nullptr;
	}

	void Release()
	{
		if (AAntPawn* Ant = GRun.Ant.Get())
		{
			if (UAntMovementComponent* M = Ant->GetAntMovement()) M->SetDebugSteer(FVector::ZeroVector, false);
		}
		LeafDebug::HoldFollow = 0.f;
		LeafDebug::HoldGrip = 0.f;
	}

	void Finish(const TCHAR* Outcome, const TCHAR* Detail)
	{
		Release();
		UWorld* World = GRun.World.Get();
		const double T = World ? World->GetTimeSeconds() - GRun.Start : 0.0;
		UE_LOG(LogLeafline, Log, TEXT("PrizeTest: %s after %.1f s (%s): worker %d, %d gusts, gripped through %d, %s"), Outcome, T, GRun.bRide ? TEXT("ride") : TEXT("walk"),
			GRun.Worker, GRun.Gusts, GRun.Grips, Detail);
		GRun.bActive = false;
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
		AWindSystem* Wind = World ? AWindSystem::Get(World) : nullptr;
		if (!World || !Wind)
		{
			Finish(TEXT("STOPPED"), TEXT("the world is gone"));
			GRun.bTicker = false;
			return false;
		}
		const double Now = World->GetTimeSeconds();
		// Delivered: the ant walks into the entrance and is gone.
		if (!Ant || Ant->IsVanishing())
		{
			Finish(TEXT("ARRIVED"), *FString::Printf(TEXT("the piece (value %.1f as carried) went into the nest; see the worker's \"home with\" line"), GRun.StartValue));
			return true;
		}
		UAntMovementComponent* M = Ant->GetAntMovement();
		const EAntState S = M->GetState();
		if (!Ant->IsCarrying() || S == EAntState::Falling || S == EAntState::WalkingHome)
		{
			Finish(TEXT("LOST"), *FString::Printf(TEXT("the piece is gone (state %s)"), *UEnum::GetValueAsString(S)));
			return true;
		}
		if (Now - GRun.Start > GRun.Timeout)
		{
			Finish(TEXT("TIMED OUT"), *FString::Printf(TEXT("at route point %d of %d"), GRun.Index, GRun.Route.Num()));
			return true;
		}
		// Gusts on demand.
		const EWindPhase Phase = Wind->GetPhase();
		if (Phase != EWindPhase::Calm) GRun.CalmSince = Now;
		else if (GRun.GustEvery > 0.f && Now - GRun.CalmSince > GRun.GustEvery)
		{
			Wind->TriggerGust(1.f);
			GRun.CalmSince = Now;
			++GRun.Gusts;
			UE_LOG(LogLeafline, Log, TEXT("PrizeTest: gust %d at route point %d of %d (%.1f m up)"), GRun.Gusts, GRun.Index, GRun.Route.Num(), M->GetSurfacePosition().Z / 100.0);
		}
		const FVector Pos = M->GetSurfacePosition();
		// Progress along the route toward the nest: the nearest point a little ahead of to a good way past the last one.
		{
			int32 Best = GRun.Index;
			double BestD2 = TNumericLimits<double>::Max();
			for (int32 k = FMath::Min(GRun.Index + 5, GRun.Route.Num() - 1); k >= FMath::Max(GRun.Index - 80, 0); --k)
			{
				const double D2 = FVector::DistSquared(GRun.Route[k], Pos);
				if (D2 < BestD2) { BestD2 = D2; Best = k; }
			}
			if (Best < GRun.Index) GRun.ProgressTime = Now;
			GRun.Index = FMath::Min(GRun.Index, Best);
		}
		if (Now - GRun.LastLog > 5.0)
		{
			GRun.LastLog = Now;
			UE_LOG(LogLeafline, Log, TEXT("PrizeTest: route point %d of %d, %.1f m up, state %s, way come toward the nest %.1f m%s"), GRun.Index, GRun.Route.Num(),
				Pos.Z / 100.0, *UEnum::GetValueAsString(S), Ant->GetHandCarryProgress() / 100.f, Ant->HasHandLine() ? TEXT(", its line started") : TEXT(""));
		}
		// The scripted player: grip from the warning until the gust has passed; otherwise walk (or ride) on.
		const bool bWantGrip = GRun.bGrip && Phase != EWindPhase::Calm;
		if (bWantGrip)
		{
			if (!GRun.bGripping)
			{
				GRun.bGripping = true;
				++GRun.Grips;
				UE_LOG(LogLeafline, Log, TEXT("PrizeTest: grips (%s) at route point %d, %.1f m up"), *UEnum::GetValueAsString(Phase), GRun.Index, Pos.Z / 100.0);
			}
			M->SetDebugSteer(FVector::ZeroVector, false);
			LeafDebug::HoldFollow = 0.f;
			LeafDebug::HoldGrip = 0.3f;
			GRun.ProgressTime = Now;
			return true;
		}
		if (GRun.bGripping)
		{
			GRun.bGripping = false;
			LeafDebug::HoldGrip = 0.f;
			UE_LOG(LogLeafline, Log, TEXT("PrizeTest: lets go at route point %d (the gust is over)"), GRun.Index);
		}
		if (GRun.bRide)
		{
			LeafDebug::HoldFollow = 0.3f;
			if (S == EAntState::Riding) GRun.bRode = true;
			if (!GRun.bRode && Now - GRun.Start > 3.0)
			{
				Finish(TEXT("NO RIDE"), TEXT("no trail toward the nest in reach"));
				return true;
			}
			if (GRun.bRode && S == EAntState::Walking)
			{
				// The ride ended (the trail's end, or a fork's end): walk the rest.
				GRun.bRide = false;
				LeafDebug::HoldFollow = 0.f;
				UE_LOG(LogLeafline, Log, TEXT("PrizeTest: the ride ended at route point %d, %.1f m up; walking the rest"), GRun.Index, Pos.Z / 100.0);
			}
			GRun.ProgressTime = Now;
			return true;
		}
		if (Now - GRun.ProgressTime > 8.0)
		{
			Finish(TEXT("STUCK"), *FString::Printf(TEXT("no progress along the route for 8 s at point %d of %d"), GRun.Index, GRun.Route.Num()));
			return true;
		}
		// Steer for the route about 50 cm ahead of the nearest point, as a player keeping to it would.
		int32 T = GRun.Index;
		for (double Acc = 0.0; T > 0 && Acc < 50.0; --T) Acc += FVector::Dist(GRun.Route[T], GRun.Route[T - 1]);
		M->SetDebugSteer((GRun.Route[T] - Pos).GetSafeNormal(), false);
		return true;
	}

	void Start(UWorld* World, const TArray<FString>& Args, bool bRide)
	{
		AAntPawn* Ant = ControlledAnt(World);
		ADayDirector* D = World ? ADayDirector::Get(World) : nullptr;
		if (!Ant || !D || !Ant->IsCarrying())
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.PrizeTest: needs a running day and a controlled ant carrying a piece"));
			return;
		}
		GRun = FRun();
		GRun.World = World;
		GRun.Ant = Ant;
		GRun.Worker = Ant->GetWorkerIndex();
		GRun.bRide = bRide;
		GRun.bGrip = !bRide;
		for (const FString& A : Args)
		{
			if (A.Equals(TEXT("nogrip"), ESearchCase::IgnoreCase)) GRun.bGrip = false;
			else if (A.Equals(TEXT("grip"), ESearchCase::IgnoreCase)) GRun.bGrip = true;
			else if (A.Equals(TEXT("gustnow"), ESearchCase::IgnoreCase)) GRun.bGustNow = true;
			else if (A.StartsWith(TEXT("gust"), ESearchCase::IgnoreCase)) GRun.GustEvery = FMath::Max(2.f, FCString::Atof(*A.Mid(4)));
			else if (A.IsNumeric()) GRun.Timeout = FMath::Max(10.0, FCString::Atod(*A));
		}
		// The route: the one measured for the prize, else the ant's own walk back (its path reversed: Route[0] at the nest).
		GRun.Route = Ant->GetHandRoute();
		const TCHAR* RouteKind = TEXT("the arc's route home");
		if (GRun.Route.Num() < 2 && D->GetTrails() && Ant->GetPathIndex() != INDEX_NONE)
		{
			for (const FTrailPoint& P : D->GetTrails()->GetPoints(Ant->GetPathIndex())) GRun.Route.Add(P.Pos);
			RouteKind = TEXT("its own walk");
		}
		if (GRun.Route.Num() < 2)
		{
			UE_LOG(LogLeafline, Warning, TEXT("Leaf.PrizeTest: no route home"));
			return;
		}
		GRun.Index = GRun.Route.Num() - 1;
		GRun.Start = GRun.CalmSince = GRun.ProgressTime = GRun.LastLog = World->GetTimeSeconds();
		GRun.StartValue = Ant->GetCarriedValue();
		GRun.bActive = true;
		if (GRun.bGustNow)
		{
			if (AWindSystem* Wind = AWindSystem::Get(World))
			{
				Wind->TriggerGust(1.f);
				++GRun.Gusts;
				UE_LOG(LogLeafline, Log, TEXT("PrizeTest: gust %d at the start"), GRun.Gusts);
			}
		}
		UE_LOG(LogLeafline, Log, TEXT("PrizeTest: worker %d %s home along %s (%d points), carrying %.1f worth %.1f (%s), %s%s, timeout %.0f s"), GRun.Worker,
			bRide ? TEXT("rides") : TEXT("walks"), RouteKind, GRun.Route.Num(), Ant->GetCarriedMass(), GRun.StartValue,
			Ant->IsCarryingPrize() ? TEXT("a prize") : TEXT("no prize"), GRun.bGrip ? TEXT("gripping at each gust warning") : TEXT("never gripping"),
			GRun.GustEvery > 0.f ? *FString::Printf(TEXT(", a full gust after every %.0f s of calm"), GRun.GustEvery) : TEXT(""), GRun.Timeout);
		if (!GRun.bTicker)
		{
			GRun.bTicker = true;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&PrizeTest::Tick));
		}
	}

	void Command(const TArray<FString>& Args, UWorld* World)
	{
		const FString What = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("carry"));
		TArray<FString> Rest = Args;
		if (Rest.Num() > 0) Rest.RemoveAt(0);
		if (What == TEXT("stop"))
		{
			if (GRun.bActive) Finish(TEXT("STOPPED"), TEXT("by command"));
			return;
		}
		if (What == TEXT("give"))
		{
			AAntPawn* Ant = ControlledAnt(World);
			if (!Ant) return;
			Ant->DebugGivePiece(Rest.Num() > 0 ? FMath::Clamp(FCString::Atof(*Rest[0]), 0.05f, 1.f) : 1.f);
			return;
		}
		if (What == TEXT("mark"))
		{
			if (AAntPawn* Ant = ControlledAnt(World))
			{
				UE_LOG(LogLeafline, Log, TEXT("PrizeTest: the mark today is at size %.3f (safe in any gust up to it)"), Ant->GetSafeMarkSize());
			}
			return;
		}
		if (What == TEXT("carry") || What == TEXT("ride"))
		{
			Start(World, Rest, What == TEXT("ride"));
			return;
		}
		UE_LOG(LogLeafline, Warning, TEXT("Leaf.PrizeTest carry|ride [grip|nogrip] [gust<s>] [timeout] | give [size] | mark | stop"));
	}

	FAutoConsoleCommandWithWorldAndArgs CmdPrizeTest(
		TEXT("Leaf.PrizeTest"),
		TEXT("Leaf.PrizeTest carry|ride [grip|nogrip] [gust<s>] [timeout s] | give [size] | mark | stop: W1 tests. carry: the controlled laden ant walks home along its prize's route (else its own walk back) as a scripted player who grips from each gust warning until the gust is over (nogrip: never); ride: holds the ride button toward the nest (no grip); gust<s>: a full gust after every s seconds of calm. give: hand the ant a piece of that size (1) as if just cut here, a prize when over the mark. mark: log today's mark. Outcomes are logged as PrizeTest: ARRIVED / LOST / ..."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&PrizeTest::Command));
}
